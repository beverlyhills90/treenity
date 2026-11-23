#include <unistd.h>

import std;
import sigint_handler;
import protocol;
import client_args;
import reply_fifo;
import request_sender;

constexpr std::chrono::milliseconds send_timeout{5000};
constexpr std::chrono::milliseconds reply_timeout{5000};

// Request frame for a command that gets one RESPONSE; nullopt: not supported yet.
std::optional<std::vector<std::byte>> request_frame(const ClientCommand& command, const std::string& reply_path){
    if (const auto* create = std::get_if<CreateArgs>(&command))
        return CREATE{.reply_path = reply_path, .topic = create->topic}.serialize();
    if (std::holds_alternative<ListArgs>(command))
        return LIST{.reply_path = reply_path}.serialize();
    if (const auto* info = std::get_if<InfoArgs>(&command))
        return INFO{.reply_path = reply_path, .client_id = info->client_id}.serialize();
    return std::nullopt;
}

// What a successful RESPONSE prints to stdout (PROTOCOL.md:263-272).
std::string success_output(const ClientCommand& command, const RESPONSE& response){
    if (std::holds_alternative<CreateArgs>(command))
        return "topic created";
    return response.text;   // LIST: comma-separated topics, INFO: JSON
}

int main(int argc,char *argv[]){
    if (const auto signals = ignore_sigpipe(); !signals){
        std::println(std::cerr, "sigaction(SIGPIPE): {}", signals.error().message());
        return 3;
    }
    if (const auto signals = define_sigint_behavior(); !signals){
        std::println(std::cerr, "sigaction: {}", signals.error().message());
        return 3;
    }
    std::vector<std::string_view> args(argv + 1, argv + argc);
    const auto res = parse_args(args);
    if(!res){
        std::println(std::cerr, "{}",res.error());
        return 1;
    }
    const auto& server_fifo = res->server_fifo;
    const auto& command = res->command;

    const std::string reply_path = std::format("{}.{}", server_fifo, getpid());
    const auto frame = request_frame(command, reply_path);
    if (!frame){
        std::println(std::cerr, "Wrong command");
        return 1;
    }

    ReplyFifo reply;
    if (const auto opened = reply.open(reply_path); !opened){
        std::println(std::cerr, "Can not create reply FIFO {:?}: {}", reply_path, opened.error().message());
        return 1;
    }

    if (const auto sent = send_request(server_fifo, *frame, send_timeout); !sent){
        std::println(std::cerr, "Can not send the request to {:?}: {}", server_fifo, sent.error().message());
        return 1;
    }

    // Delivered, but the exchange broke -> exit 3.
    const auto answer = reply.read_frame(reply_timeout);
    if (!answer){
        std::println(std::cerr, "No response from the server: {}", answer.error().message());
        return 3;
    }
    const auto response = RESPONSE::deserialize(*answer);
    if (!response){
        std::println(std::cerr, "Invalid response from the server");
        return 3;
    }
    const auto request_type = std::to_integer<std::uint8_t>(frame->front());
    if (response->request_type != request_type){
        std::println(std::cerr, "The server answered request type {} instead of {}", response->request_type, request_type);
        return 3;
    }

    switch (response->status){
        case 0:
            std::println("{}", success_output(command, *response));
            return 0;
        case 1:
        case 2:
        case 3:
            std::println(std::cerr, "{}", response->text);
            return response->status;
        default:
            std::println(std::cerr, "Unknown response status {}", response->status);
            return 3;
    }
}
