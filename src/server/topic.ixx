export module topic;
import std;

export import :commands;
import trie;
import msgs;
import channel;
import hash_map;
import protocol;
import logger;

export struct SubscriberCard {
	std::string topic;
	std::uint32_t offset = 0;
	std::string prefix;
	std::string ipc_path;
	std::shared_ptr<chan::Channel<std::vector<std::byte>>> channel;
};

export class Topic {
    private:
        Trie trie;
        std::string name;
        std::shared_ptr<msg::Journal> msg_journal_shared;
        Logger& logger;
        chan::Channel<TopicCommand> com_ch;
        HashMap<SubscriberCard>& subscribers;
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
                        logger.log(Level::Warn, std::format("Topic {}", name), "journal is full, new messages are rejected");
                        continue;
                    }
                    auto subs = trie.get(c->key);
                    auto msg = MSG{
                        .offset=*offset,
                        .key=c->key,
                        .value=c->value}.serialize();
                    for (const auto& s : subs){
                        if(auto subscriber = subscribers.find(s);subscriber){
                            if (subscriber->topic == name && subscriber->channel && subscriber->offset <= *offset){
                                if(!subscriber->channel->send(msg))
                                    trie.remove(subscriber->prefix, s);
                            }
                        }
                    }
                }
                else if (auto *c = std::get_if<Subscribe>(&(*comm))) {
                    const bool inserted = trie.insert(c->prefix, c->client_id);
                    if (c->finish) {
                        const bool subscribed = c->finish(inserted);
                        if (inserted && !subscribed) {
                            trie.remove(c->prefix, c->client_id);
                        }
                        c->done.set_value();
                    }
                }
                else if(auto *c = std::get_if<Unsubscribe>(&(*comm))){
                    trie.remove(c->prefix, c->client_id);
                    if (c->done) {
                        c->done->set_value();
                    }
                }
            }
        }
    public:
        Topic(std::string_view topic_name,HashMap<SubscriberCard>& subs_data,Logger& logger): name(topic_name), logger(logger), com_ch(), subscribers(subs_data){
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
            if (worker_thread.joinable())
                worker_thread.join();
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
