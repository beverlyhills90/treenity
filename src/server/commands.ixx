export module topic:commands;
import std;


export struct Produce{
    std::string key;
    std::string value;
};

export struct Commit{};
export struct Unsubscribe { std::string client_id; std::string prefix; };
export struct Subscribe{
    std::string client_id; 
    std::string prefix; 
};

export using TopicCommand = std::variant<Produce,Subscribe,Unsubscribe>;

