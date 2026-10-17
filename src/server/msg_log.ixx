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
            mutable std::shared_mutex mx;
        public:
            //return nullopt if offset bigger than std::uint32_t limit
            auto add (std::string_view key,std::string_view value) -> std::optional<std::uint32_t>{
                std::unique_lock lock(mx);
                if (msg_vec.size()  > std::numeric_limits<std::uint32_t>::max())
                    return std::nullopt;
                msg_vec.push_back(Message{
                    std::string(key),
                    std::string(value)
                });
                return static_cast<std::uint32_t>(msg_vec.size() - 1);
            }
            auto next_offset() const -> std::uint32_t{
                std::shared_lock lock(mx);
                return static_cast<std::uint32_t>(msg_vec.size());
            }
            auto read_msg(const std::uint32_t offset) const -> std::optional<Message>{
                std::shared_lock lock(mx);
                if  (offset >= msg_vec.size())
                    return std::nullopt;
                return msg_vec[offset];
            }
            auto repeat_history(const std::uint32_t start_offset,const std::uint32_t end_offset,std::string_view prefix) const -> std::vector<Entry>{
                std::shared_lock lock(mx);
                auto history = std::vector<Entry>{};
                //[start_offset, end_offset) ) - not included
                for (std::uint32_t i = start_offset;i < end_offset;++i ){
                    if(i >= msg_vec.size())
                        break;
                    if (msg_vec[i].key.starts_with(prefix))
                        history.push_back(Entry{i,msg_vec[i]});
                }
                return history;
            }
            
    };
}