import std;
import trie;
import fifo;

int main(int argc,char *argv[]){
    if (argc <= 1){
        return 1;
    }
    Fifo read_channel{{.read=true,.owner=true}};
    const auto& res = read_channel.create_channel(argv[1]);
    std::cout << res << "\n";
    if (res == -1){
        return 1;
    }
    read_channel.open_channel(argv[1]);
    while(true){
        const auto& new_res = read_channel.read_from_channel();
        if (new_res == -1){
            return -1;
        }
    }
}
