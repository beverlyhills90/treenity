export module subscriber_sender;

import std;
import fifo;
import channel;
import protocol;
import logger;

export enum class SenderKind { Subscriber, Response, PendingSubscriber };

export class Sender{
    private:
        Fifo writer{{.write = true}};
        std::string ipc_path;
        std::shared_ptr<chan::Channel<std::vector<std::byte>>> ch;
        Logger& logger;
        std::atomic<SenderKind> kind;
        std::jthread worker_thread;
        auto run(){
            for(;;){
                auto rcv = ch->receive();
                if(rcv.has_value()){
                    std::string_view sv{reinterpret_cast<const char*>(rcv->data()), rcv->size()};
                    if (auto writed=writer.write_with_timeout(sv,write_timeout); !writed){
                        logger.log(Level::Error, std::format("Sender {}",ipc_path), writed.error().code.message());
                        ch->close();
                        break;
                    }
                }
                else if (kind.load() != SenderKind::Subscriber) {
                    break;
                }
                else {
                    auto shd = SHUTDOWN{}.serialize();
                    std::string_view sv{reinterpret_cast<const char*>(shd.data()), shd.size()};
                    writer.write_with_timeout(sv,write_timeout);
                    break;
                }
            }
        }

        Sender(std::string ipc_path,Logger& log):ipc_path(std::move(ipc_path)),logger(log){};
    public:
        static constexpr std::chrono::milliseconds write_timeout{600};
        Sender(const Sender&) = delete;
        Sender& operator=(const Sender&) = delete;

        void activate_subscription() noexcept {
            if (kind.load() == SenderKind::PendingSubscriber)
                kind.store(SenderKind::Subscriber);
        }

        static std::expected<std::unique_ptr<Sender>, std::error_code> create(const std::string& ipc_path,Logger& log, SenderKind kind = SenderKind::Subscriber){
            std::unique_ptr<Sender> self{new Sender(ipc_path,log)};
            self->kind.store(kind);
            self->ch = std::make_shared<chan::Channel<std::vector<std::byte>>>();
            if (auto opened = self->writer.open_channel(ipc_path,true);!opened)
                return std::unexpected(opened.error());
            self->worker_thread = std::jthread([p = self.get()]{p->run();});
            return self;
        }
        ~Sender(){
            ch->close();
        }
        std::shared_ptr<chan::Channel<std::vector<std::byte>>> channel() const { return ch; }
};
