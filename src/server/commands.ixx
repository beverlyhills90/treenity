export module topic:commands;
import std;


export struct Produce{
    std::string key;
    std::string value;
};

export struct Commit{};
export struct Unsubscribe {
    std::string client_id;
    std::string prefix;
    std::optional<std::promise<void>> done{};
};
export struct Subscribe{
    std::string client_id; 
    std::string prefix; 
    std::function<bool(bool)> finish{};
    std::promise<void> done{};
};

export using TopicCommand = std::variant<Produce,Subscribe,Unsubscribe>;

