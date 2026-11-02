#include <print>
import std;
import trie;
import fifo;

int main(int argc,char *argv[]){
    if (argc <= 1){
        return 1;
    }
    Fifo read_channel{{.read=true,.owner=true}};
    auto res = read_channel.create_channel(argv[1]);
    if (res){
        std::println(std::cerr, "MSC was succesfully created");
        std::println(std::cout, "{}",  argv[1]);
    }
    else{
        std::println(std::cerr, "Creating Channel Error: {}", res.error().message());
        return 1;
    }
    res = read_channel.open_channel(argv[1]);
    if (res)
        std::println(std::cerr, "MSC to read was succesfully opened");
    else{
        std::println(std::cerr, "Opening Channel Error: {}", res.error().message());
        return 1;
    }
    while(true){
        const auto& new_res = read_channel.read_from_channel();
        if (!new_res){
            std::println(std::cerr, "Reading from Channel Error: {}", new_res.error().message());
        }
    }
}
