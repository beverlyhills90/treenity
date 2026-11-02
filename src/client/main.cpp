import std;
import fifo;

int main(int argc,char *argv[]){
    if (argc <= 1){
        return 1;
    }
    Fifo write_channel{{.write=true }};
    auto const& res = write_channel.open_channel(argv[1]);
    if (res == -1){
        return 1;
    }
    return write_channel.write_to_channel("Hello World");
}
