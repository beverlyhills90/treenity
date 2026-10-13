import std;
import trie;

int main(int argc,char *argv[]){
    auto t = Trie{};
    t.insert("user","client0");
    std::println("{}",t.empty());
}
