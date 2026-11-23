#include <unistd.h>

import std;
import fifo;
import sigint_handler;
import validation;
import client_args;


int main(int argc,char *argv[]){
    const std::string reply_path = std::format("/tmp/reply.{}", getpid());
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
    
    

}
