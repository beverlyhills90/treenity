export module sender_owner;

import std;
import channel;
import subscriber_sender;


struct Add{std::string id;std::unique_ptr<Sender> sender;};
struct Remove{std::string id;};

using Commands = std::variant<Add,Remove>;



export class SenderOwner{
    private:
        chan::Channel<Commands> ch;
        std::unordered_map<std::string,std::unique_ptr<Sender>> smap;
        std::jthread worker_thread;

        auto run(){
            for(;;){
                if (auto rcv = ch.receive();!rcv){
                    for(const auto& s : smap){
                        s.second->channel()->close();
                    }
                    smap.clear();
                    return ;
                }
                else {
                    switch (rcv->index()) {
                        case 0:{
                            auto add = std::move(std::get<0>(*rcv));
                            add.sender->activate_subscription();
                            if (auto s = smap.find(add.id);s == smap.end())
                                smap.insert(smap.end(), std::pair<std::string, std::unique_ptr<Sender>>(std::move(add.id),std::move(add.sender)));
                            else
                                s->second = std::move(add.sender);
                            break;
                        }
                        case 1:{
                                auto rm = std::move(std::get<1>(*rcv));
                                smap.erase(rm.id);
                                break;
                        }
                    }
                    std::erase_if(smap, [](const auto& kv) {
                        return kv.second->channel()->is_close();
                    });
                }

            }
        }
    public:

        SenderOwner(){
            worker_thread = std::jthread([this](){
                run();
            });
        };
        SenderOwner(const SenderOwner&) = delete;
        SenderOwner &operator=(const SenderOwner&)= delete;
        SenderOwner(SenderOwner&&) = delete;
        SenderOwner &operator=(SenderOwner&&)= delete;


        auto add(std::string id, std::unique_ptr<Sender> sender) -> bool{
            return ch.send(Add{.id=std::move(id),.sender=std::move(sender)});
        }

        auto remove(std::string id) -> bool{
            return ch.send(Remove{.id=std::move(id)});
        }


        // Returns only after the owner thread has destroyed every Sender.
        auto stop(){
            ch.close();
            if (worker_thread.joinable())
                worker_thread.join();
        }
        ~SenderOwner(){
            stop();
        }
};
