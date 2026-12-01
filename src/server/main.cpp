#include <poll.h>
#include <sys/poll.h>
#include <unistd.h>
#include <cerrno>
#include <cstdio>
import std;
import trie;
import fifo;
import hash_map;
import topic;
import topic_registry;
import command_handler;
import frame_parser;
import sigint_handler;
import protocol;
import logger;
import sender_owner;
import ipc_paths;
import lock_file;


void dispatch_server_frame(const Frame &command, ServerRequestHandler &command_handler, Logger& logger){
    std::visit([&command_handler,&logger](const auto& value){
        if constexpr (requires {command_handler.handle(value);}) {
            command_handler.handle(value);
        }
        else {
            logger.log(Level::Warn, "Check server frame", "Unexpected frame type for server.");
        }
    }, command);
}

std::expected<void, std::error_code> server_read_loop(Fifo& server_fifo,
                            FrameParser& frame_parser, ServerRequestHandler& command_handler,Logger& logger,bool stopping){
    std::array<std::byte, 4096> buffer;
    const auto read_res = server_fifo.read_from_channel(buffer);
    if (!read_res.has_value()){
        const auto error = read_res.error();
        if (error == std::errc::resource_unavailable_try_again ||
            error == std::errc::operation_would_block){
                //Nothing to read
                return {};
            }
        if (error == std::errc::interrupted){
            // Signal interupt
            return {};
        }
        // Unexpected error
        logger.log(Level::Error, "server read loop", std::format("Reading error from server fifo: {}", error.message()));
        return std::unexpected(error);
    }
    frame_parser.append(std::span{buffer}.first(*read_res));
    for (;;) {
        const auto next = frame_parser.next_frame();
        if (!next) {
            logger.log(Level::Error, "server read loop", "Request exceeds the maximum frame size.");
            return std::unexpected(std::make_error_code(next.error()));
        }
        if (!*next)
            return {};

        const auto frame = **next;
        const auto command = frame_dispatcher(frame);
        if (!command) {
            logger.log(Level::Warn, "server read loop", "Discarding an invalid request frame.");
            continue;
        }
        if (stopping && !std::holds_alternative<COMMIT>(*command)) {
            logger.log(Level::Info, "server read loop", std::format("Request type {} ignored: server is stopping", std::to_integer<int>(frame.front())));
            continue;
        }
        dispatch_server_frame(*command, command_handler, logger);
    }
}

int main(){

    const std::string fifo_id = std::format("/tmp/treenity.server.{}", getpid());
    if (const auto signals = ignore_sigpipe(); !signals){
        std::println(std::cerr, "sigaction(SIGPIPE): {}", signals.error().message());
        return 3;
    }
    if (const auto signals = define_sigint_behavior(); !signals){
        std::println(std::cerr, "sigaction: {}", signals.error().message());
        return 3;
    }

    Logger logger{std::cerr};
    Fifo main_fifo{{.read=true, .owner=true}};
    LockFile lock_file{};
    Fifo secondary_fifo({.write=true});
    HashMap<SubscriberCard> client_map{};
    TopicRegistry registry{logger};
    FrameParser frame_parser{};
    IpcPaths ipc_reg;
    SenderOwner senders{};
    ServerRequestHandler command_handler{registry, client_map, senders, logger,ipc_reg};

    auto const create_res = main_fifo.create_channel(fifo_id);
    if (!create_res.has_value()){
        logger.log(Level::Error, "Main thread", std::format("Can not create main FIFO {:?}: {}", fifo_id, create_res.error().message()));
        return 3;
    }
    if (const auto lock_res = lock_file.create(fifo_id); !lock_res){
        logger.log(Level::Error, "Main thread", std::format("Can not create lock file {:?}: {}", lock_path_for(fifo_id), lock_res.error().message()));
        return 3;
    }
    const auto open_res = main_fifo.open_channel(fifo_id, true);
    if (!open_res.has_value()){
        logger.log(Level::Error, "Main thread", std::format("Can not open main FIFO {:?} for reading: {}", fifo_id, open_res.error().message()));
        return 3;
    }
    //secondary channel to avoid cpu load with no clients
    const auto sec_open_res = secondary_fifo.open_channel(fifo_id);
    if (!sec_open_res.has_value()){
        logger.log(Level::Error, "Main thread", std::format("Can not open main FIFO {:?} for writing (keeps it open between clients): {}", fifo_id, sec_open_res.error().message()));
        return 3;
    }
    if (sigint_stop_requested()){
        logger.log(Level::Info, "Main thread", "Keyboard Interrupt...");
        return 1;
    }
    std::println("{}", fifo_id);
    std::fflush(stdout);

    struct pollfd fds{
        .fd = open_res.value(),
        .events = POLLIN,
        .revents = 0
    };
    int poll_result;
    bool stopping = false;
    std::chrono::steady_clock::time_point deadline;
    std::atomic<bool> done{false};
    std::jthread stop_thread;
    int poll_wait = 200;
    while(true){
        poll_result = poll(&fds, 1, poll_wait);
        if (stopping && done.load()){
            break;
        }
        if (stopping && std::chrono::steady_clock::now() >= deadline){
            logger.log(Level::Warn, "Main thread", "Shutdown did not finish within the 5 s deadline");
            break;
        }
        if (sigint_stop_requested() && !stopping){
            stopping = true;
            command_handler.begin_shutdown();
            deadline = std::chrono::steady_clock::now() + std::chrono::seconds(5);
            logger.log(Level::Info, "Main thread", "Keyboard Interrupt... Clean up started");
            registry.stop_all();
            poll_wait = 50;
            stop_thread = std::jthread([&senders,&done](){
                senders.stop();
                done.store(true);
            });
        }
        if (poll_result > 0){
            if (fds.revents & POLLIN){
                const auto read_res = server_read_loop(main_fifo, frame_parser, command_handler,logger,stopping);
                if(!read_res){
                    logger.log(Level::Error, "Main thread(server endpoint reader)", "fatal error on read");
                    return 3;
                }
            }
            if (fds.revents & POLLERR){
                logger.log(Level::Error, "Main thread(server endpoint reader)", "Error on the channel");
                return 3;
            }
            if (fds.revents & POLLNVAL){
                logger.log(Level::Error, "Main thread(server endpoint reader)", "Incorrect fd");
                return 3;
            }
        }
        if (poll_result == -1){
            const int error = errno;
            if (error != EINTR){
                logger.log(Level::Error, "Main thread(server endpoint reader)", std::format("Poll Error: {}", std::error_code{error, std::generic_category()}.message()));
                return 3;
            }
        }

    }

    return 0;
}
