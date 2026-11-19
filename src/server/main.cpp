#include <print>
import std;
import trie;
import fifo;
import sigint_handler;
import logger;

int main(int argc,char *argv[]){
    if(auto is = ignore_sigpipe();!is){
        std::print("Error:{}",is.error().message());
        return 1; // TODO change code
    }
    Logger logger{std::cerr};
    
}
