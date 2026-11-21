#include <unistd.h>

import std;
import fifo;
import sigint_handler;
import validation;
import client_handler;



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
    const auto res = client_command_handler(argc, argv, reply_path);
    if(!res.has_value())
        return 1;

}
