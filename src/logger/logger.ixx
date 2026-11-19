export module logger;
import std;
import channel;


export enum class Level{Info,Warn,Error};
auto to_string(Level l) -> std::string_view {
    switch (l) {
        case Level::Info:   return "INFO";
        case Level::Warn: return "WARN";
        case Level::Error:  return "ERROR";
    }
    return "UNKNOWN";
}


export struct LogRecord { Level level; std::string source; std::string text;
    auto str() const -> std::string{
        return std::format("[{}] {}: {}\n",to_string(level),source,text);
    }
};

export class Logger{
    private:
        chan::Channel<LogRecord> ch;
        std::ostream& output;
        std::jthread working_thread;
        auto run(){
            for (;;) {
                if (auto rcv=ch.receive();rcv){
                    output << rcv->str();
                    output.flush();
                }
                else {
                    return ;
                }
            }
        }


    public:
        explicit Logger (std::ostream& out): output(out){
            working_thread = std::jthread([this](){
                run();
            });
        }
        Logger(const Logger&)=delete;
        Logger& operator=(const Logger&) = delete;
        Logger(Logger&&)=delete;
        Logger& operator=(Logger&&) = delete;
        
        auto stop(){
            ch.close();
            if(working_thread.joinable())
                working_thread.join();
        }
        ~Logger(){
            stop();
        }
        auto log(Level lvl, std::string source, std::string text) -> bool{
            auto record = LogRecord{.level=lvl,.source=std::move(source),.text=std::move(text)};
            return ch.send(std::move(record));
        }
        
};