export module topic;
import std;

export import :commands;
import trie;
import msgs;
import channel;

export class Topic {
    private:
        Trie trie;
        std::string name;
        std::shared_ptr<msg::Journal> msg_journal_shared;
        chan::Channel<TopicCommand> com_ch;
        std::jthread worker_thread;
        auto run(){
            while (true) {
                auto comm = com_ch.receive();
                if (!comm){
                    return ;
                }
                if (auto *c = std::get_if<Produce>(&(*comm))){
                    auto offset = msg_journal_shared->add(c->key,c->value);
                    if(!offset){
                        std::println(std::cerr, "Topic {}: is full, all messages would be rejected",name);
                    }
                    auto subs = trie.get(c->key);
                    
                    //TODO send to subs
                }                
            }
        }
    public:
        Topic(std::string_view topic_name): name(topic_name),com_ch(){
            msg_journal_shared = std::make_shared<msg::Journal>();
            worker_thread = std::jthread([this](){
                run();
            });
        }
        Topic(const Topic&)=delete;
        Topic& operator=(const Topic&)=delete;

        Topic(Topic&&)=delete;
        Topic& operator=(Topic&&)=delete;
        
        void stop(){
            com_ch.close();
        }
        
        ~Topic(){
            stop();
        }
    public:

        auto send_command(TopicCommand command) -> bool{
            if (com_ch.send(std::move(command))){
                return true;
            }
            return false;
        }
        
        auto get_journalptr() -> std::shared_ptr<msg::Journal>{
            return msg_journal_shared;
        }
  
};