#include <optional>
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
import subscriber_sender;
import topic_registry;
import command_handler;
import frame_parser;
import sigint_handler;
import protocol;
import logger;

std::uint32_t u32(const std::uint32_t pos, std::span<std::byte> buffer){
    std::uint32_t v = 0;
    for (std::size_t i = 0; i < 4; ++i){
        v |= std::uint32_t(buffer[pos + i]) << (8 * i);
    }
    return v;
}

std::optional<RESPONSE> check_server_frame(const Frame &command, ServerRequestHandler &command_handler){
    auto response = std::visit([&command_handler](const auto& value) -> std::optional<RESPONSE>{
        if constexpr (requires {command_handler.handle(value);}) {
            return command_handler.handle(value);
        }
        else {
            //todo logger?
            std::println(std::cerr, "Unexpected frame type for server.");
            return std::nullopt;
        }
    },
    command
    );
    return response;
}

std::expected<void, std::error_code> server_read_loop(Fifo& server_fifo,
                            FrameParser& frame_parser, ServerRequestHandler& command_handler){
    std::array<std::byte, 4096> buffer;
    std::uint32_t pos = 0;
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
        // TODO logger
        std::println(std::cerr, "Reading error from server fifo: {}", error.message());
        return std::unexpected(error);
    }
    //get bytes from buf and construct frame
    const auto bytes = std::span{buffer}.first(read_res.value());
    const auto frames = frame_parser.read_bytes(bytes);

    if (frames.has_value()){
        //loop while frames
        while (pos < frames.value().size()){
            const auto frame_size = u32(pos+1, frames.value());
            auto frame = frames.value().subspan(pos, frame_size + 5);
            const auto command = frame_dispatcher(frame);
            if (!command.has_value()){
                // TODO loger?
                std::println(std::cerr, "Frame Dispatcher Error.");
                return std::unexpected(std::make_error_code(std::errc::invalid_argument));
            }
            auto response = check_server_frame(command.value(), command_handler);
            if (response.has_value()){
                //responce logic
            }
            pos = pos + frame_size + 5;
        }
    }
    return {};
}

int main(){

    const std::string fifo_id = std::format("./tmp/treenity.server.{}", getpid());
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
    Fifo secondary_fifo({.write=true});
    HashMap<SubscriberCard> client_map{};
    TopicRegistry registry{logger};
    HashMap<std::shared_ptr<Sender>> sender_map{};
    FrameParser frame_parser{};
    ServerRequestHandler command_handler{registry, client_map, sender_map, logger};

    auto const create_res = main_fifo.create_channel(fifo_id);
    if (!create_res.has_value()){
        //todo with logger?
        std::println(std::cerr, "Error: {}" , create_res.error().message());
        return 3;
    }
    const auto open_res = main_fifo.open_channel(fifo_id, true);
    if (!open_res.has_value()){
        //todo with logger?
        std::println(std::cerr, "Error: {}", open_res.error().message());
        return 3;
    }
    //secondary channel to avoid cpu load with no clients
    const auto sec_open_res = secondary_fifo.open_channel(fifo_id);
    if (!sec_open_res.has_value()){
        //TODO logger
        std::println(std::cerr, "Error: {}", sec_open_res.error().message());
        return 3;
    }
    if (sigint_stop_requested()){
        //todo log?
        std::println("Keyboard Interrupt...");
        return 1;
    }
    std::println("{}", fifo_id);
    std::fflush(stdout);

    struct pollfd fds{
        .fd = open_res.value(),
        .events = POLLIN,
    };
    int poll_result;
    while(true){
        poll_result = poll(&fds, 1, 200);
        if (sigint_stop_requested()){
            //todo log?
            std::println(std::cerr, "Keyboard Interrupt...");
            return 1;
        }
        if (poll_result > 0){
            if (fds.revents & POLLIN){
                const auto read_res = server_read_loop(main_fifo, frame_parser, command_handler);
                if(!read_res){
                    //fatal error on read
                    return 3;
                }
            }
            else if (fds.revents & POLLERR){
                //todo logger
                std::println(std::cerr, "Error on the channel.");
                return 3;
            }
            else if (fds.revents & POLLNVAL){
                //TODO logger
                std::println(std::cerr, "Incorrect fd.");
                return 3;
            }
        }
        if (poll_result == -1){
            const int error = errno;
            if (error == EINTR){
                if (sigint_stop_requested()){
                    //TODO log
                    std::println(std::cerr, "Keyboard Interrupt...");
                    return 1;
                }
            }
            else{
                //TODO log
                std::println(std::cerr, "Poll Error: {}", std::error_code{error, std::generic_category()}.message());
                return 3;
                }

        }

    }

    return 0;
}
