#include <unistd.h>

import std;
import frame_parser;
import sigint_handler;
import protocol;
import client_args;
import reply_fifo;
import request_sender;
import raw_mode;

constexpr std::chrono::milliseconds send_timeout{5000};
constexpr std::chrono::milliseconds reply_timeout{5000};

// how often Ctrl+C is checked.
constexpr std::chrono::milliseconds idle_slice{200};

std::optional<std::vector<std::byte>> request_frame(const ClientCommand& command, const std::string& reply_path){
    if (const auto* create = std::get_if<CreateArgs>(&command))
        return CREATE{.reply_path = reply_path, .topic = create->topic}.serialize();
    if (std::holds_alternative<ListArgs>(command))
        return LIST{.reply_path = reply_path}.serialize();
    if (const auto* info = std::get_if<InfoArgs>(&command))
        return INFO{.reply_path = reply_path, .client_id = info->client_id}.serialize();
    if(const auto* info = std::get_if<SubscribeArgs>(&command)){
        return SUBSCRIBE{
            .reply_path = reply_path,
            .client_id = info->client_id,
            .topic = info->topic,
            .prefix = info->prefix,
            .has_offset = static_cast<std::uint8_t>(info->offset ? 1 : 0),
            .offset = info->offset.value_or(0),
        }.serialize();
    }
    if(const auto* info = std::get_if<ProduceArgs>(&command)){
        return PRODUCE_OPEN{.reply_path=reply_path,.topic=info->topic}.serialize();
    }
    return std::nullopt;
}

std::vector<std::byte> commit_reqest(std::uint32_t offset,std::string client_id){
    return COMMIT{.reply_path = "", .client_id = client_id, .next_offset = offset + 1}.serialize();
}


std::optional<std::vector<std::byte>> produce_frame(const std::string& reply_path,const std::string& topic,const std::string& input){

    const auto pos = input.find(':');
    if(pos == std::string_view::npos) return std::nullopt;
    std::string key = input.substr(0, pos);
    std::string value = input.substr(pos + 1);
    if (key.size() + value.size() > 1024) return std::nullopt;
    return PRODUCE{.reply_path=reply_path,.topic=topic,.key=key,.value=value}.serialize();
}

std::string success_output(const ClientCommand& command, const RESPONSE& response){
    if (std::holds_alternative<CreateArgs>(command))
        return "topic created";
    if (const auto* sub = std::get_if<SubscribeArgs>(&command))
        return std::format("subscribed to {}", sub->topic);
    return response.text;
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
        std::println(std::cerr, "{}", usage_for(args.size() > 1 ? args[1] : ""));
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
    if (frame->size() > max_request_frame_size) {
        std::println(std::cerr, "Request exceeds the {} byte frame limit.", max_request_frame_size);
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
            if (!std::holds_alternative<ProduceArgs>(command))
                std::println("{}", success_output(command, *response));
            if (!(std::holds_alternative<SubscribeArgs>(command) || std::holds_alternative<ProduceArgs>(command)))
                return 0;
            break;
        case 1:
        case 2:
        case 3:
            std::println(std::cerr, "{}", response->text);
            return response->status;
        default:
            std::println(std::cerr, "Unknown response status {}", response->status);
            return 3;
    }
    if(auto subscribe = std::get_if<SubscribeArgs>(&command)){
        while (true) {
            const auto answer = reply.read_frame(idle_slice);
            if (!answer){

                if(answer.error() == std::errc::timed_out){
                    if (sigint_stop_requested()) {
                        auto disc = DISCONNECT{.reply_path="",.client_id=subscribe->client_id}.serialize();
                        if (const auto sent = send_request(server_fifo, disc, send_timeout); !sent){
                            std::println(std::cerr, "Can not send DISCONNECT to {:?}: {}", server_fifo, sent.error().message());
                            return 3;
                        }
                        return 0;
                    }
                    continue;
                }
                std::println(std::cerr, "No response from the server: {}", answer.error().message());
                return 3;
            }
            if (static_cast<std::uint8_t>(answer.value()[0]) == SHUTDOWN::type) {
                if(SHUTDOWN::deserialize(answer.value()))
                    return 0;
                std::println(std::cerr, "Invalid SHUTDOWN frame from the server");
                return 3;
            }
            else if (static_cast<std::uint8_t>(answer.value()[0]) == MSG::type) {
                auto msg = MSG::deserialize(answer.value());
                if(!msg){
                    std::println(std::cerr, "Invalid MSG frame from the server");
                    return 3;
                }
                if(subscribe->raw){
                    write_raw_msg(std::cout,msg->offset,msg->key,msg->value);
                }
                else{
                    std::println("{}:{}",msg->key,msg->value);
                }
                auto commit = commit_reqest(msg->offset, subscribe->client_id);
                if (const auto sent = send_request(server_fifo, commit, send_timeout); !sent){
                    std::println(std::cerr, "Can not send the request to {:?}: {}", server_fifo, sent.error().message());
                    return 3;
                }
            }
            else {
                std::println(std::cerr, "Unknown frame type {}", static_cast<std::uint8_t>(answer.value()[0]));
                return 3;
            }   
        }
    }
    else if (auto produce = std::get_if<ProduceArgs>(&command)) {
        
        std::string line;
        if (!produce->raw){
            while (std::getline(std::cin, line)) {
                auto frame = produce_frame(reply.path(),produce->topic,line);
                if(!frame){
                    std::println(std::cerr, "Data is wrong");
                    continue;
                }
                if (const auto sent = send_request(server_fifo, *frame, send_timeout); !sent){
                    std::println(std::cerr, "Can not send the request to {:?}: {}", server_fifo, sent.error().message());
                    return 3;
                }
                reply.expect_new_writer();
                const auto answer = reply.read_frame(reply_timeout);
                if (!answer){
                    std::println(std::cerr, "No response from the server: {}", answer.error().message());
                    return 3;
                }
                const auto response_produce = RESPONSE::deserialize(*answer);
                if (!response_produce){
                    std::println(std::cerr, "Invalid response from the server");
                    return 3;
                }
                const auto request_type = std::to_integer<std::uint8_t>(frame->front());
                if (response_produce->request_type != request_type){
                    std::println(std::cerr, "The server answered request type {} instead of {}", response_produce->request_type, request_type);
                    return 3;
                }
    
                switch (response_produce->status){
                    case 0:
                        break;
                    case 1:
                    case 2:
                    case 3:
                        std::println(std::cerr, "{}", response_produce->text);
                        return response_produce->status;
                    default:
                        std::println(std::cerr, "Unknown response status {}", response_produce->status);
                        return 3;
                }
            }
        }
        else {
            while (true) {
                auto raw_rec = read_raw_record(std::cin);
                if(!raw_rec){
                    std::println(std::cerr, "{}", raw_rec.error());
                    return 1;
                }
                if (!raw_rec.value()) {
                    return 0;
                }
                auto frame = PRODUCE{.reply_path=reply_path,.topic=produce->topic,.key=raw_rec.value()->key,.value=raw_rec.value()->value}.serialize();
                if (const auto sent = send_request(server_fifo, frame, send_timeout); !sent){
                    std::println(std::cerr, "Can not send the request to {:?}: {}", server_fifo, sent.error().message());
                    return 3;
                }
                reply.expect_new_writer();
                const auto answer = reply.read_frame(reply_timeout);
                if (!answer){
                    std::println(std::cerr, "No response from the server: {}", answer.error().message());
                    return 3;
                }
                const auto response_produce = RESPONSE::deserialize(*answer);
                if (!response_produce){
                    std::println(std::cerr, "Invalid response from the server");
                    return 3;
                }
                const auto request_type = std::to_integer<std::uint8_t>(frame.front());
                if (response_produce->request_type != request_type){
                    std::println(std::cerr, "The server answered request type {} instead of {}", response_produce->request_type, request_type);
                    return 3;
                }
    
                switch (response_produce->status){
                    case 0:
                        break;
                    case 1:
                    case 2:
                    case 3:
                        std::println(std::cerr, "{}", response_produce->text);
                        return response_produce->status;
                    default:
                        std::println(std::cerr, "Unknown response status {}", response_produce->status);
                        return 3;
                }
            }
        }
    
    }
}
