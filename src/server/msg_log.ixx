export module msgs;
import std;



export namespace msg{
    struct Message{
        std::string key;
        std::string value;
        bool operator==(const Message& other) const = default;

    };

    struct Entry {
      std::uint32_t offset;
      Message message;
      bool operator==(const Entry& other) const = default;
    };
    
    class Journal{
        private:
            std::vector<Message> msg_vec;
            std::shared_mutex mx;
        public:
            auto add (std::string_view key,std::string_view value) -> std::optional<std::uint32_t>{
                std::unique_lock lock(mx);
                msg_vec.push_back(Message{
                    std::string(key),
                    std::string(value)
                });
                return msg_vec.size() - 1;
            }
            auto next_offset() -> std::uint32_t{}
            auto read_msg(std::uint32_t offset) -> std::optional<Message>{
                std::shared_lock lock(mx);
                return std::nullopt;
            }
            auto repeat_history(std::uint32_t start_offset,std::uint32_t end_offset,std::string_view prefix) -> std::vector<Entry>{
                auto history = std::vector<Entry>{};
                return history;
            }
            
    };
}