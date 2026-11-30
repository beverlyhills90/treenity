export module client_args;
import std;
import validation;

export struct CreateArgs {
	std::string topic;
};

export struct ListArgs {};

export struct SubscribeArgs {
	std::string topic;
	std::string client_id;
	std::string prefix;      // empty: no --prefix
	std::optional<std::uint32_t> offset;   
	bool raw = false;        // --raw
};

export struct ProduceArgs {
	std::string topic;
	bool raw = false;        // --raw
};

export struct InfoArgs {
	std::string client_id;
};

export using ClientCommand = std::variant<CreateArgs, ListArgs, SubscribeArgs, ProduceArgs, InfoArgs>;

export struct ClientArgs {
	std::string server_fifo;
	ClientCommand command;
};

// How each command is written (subject, chapter VII, Client).
constexpr std::array<std::pair<std::string_view, std::string_view>, 5> command_usage{{
	{"create",    "./client <ipc_identifier> create <topic_name>"},
	{"list",      "./client <ipc_identifier> list"},
	{"produce",   "./client <ipc_identifier> produce <topic_name> [--raw]"},
	{"subscribe", "./client <ipc_identifier> subscribe <topic_name> <subscriber_name> [--prefix <prefix>] [--offset <offset>] [--raw]"},
	{"info",      "./client <ipc_identifier> info <subscriber_name>"},
}};

// The correct form of `command`; every form when the command is missing or unknown.
export std::string usage_for(std::string_view command){
	for (const auto& [name, usage] : command_usage)
		if (name == command)
			return std::format("usage: {}", usage);
	std::string all = "usage:";
	for (const auto& [name, usage] : command_usage)
		all += std::format("\n  {}", usage);
	return all;
}

export std::expected<ClientArgs, std::string> parse_args(std::span<const std::string_view> args){
    auto it = args.begin();
    
    auto next = [&]() -> std::optional<std::string_view> {
            if (it == args.end()) return std::nullopt;
            return *it++;
    };

    auto main_fifo = next();
    
    if (!main_fifo) return std::unexpected(std::string{"No path for server endpoint"});
    if (main_fifo.value().empty()) return std::unexpected{std::string{"Server endpoint path is empty"}};
    if (!validate_fifo_path(std::string{*main_fifo})) return std::unexpected{std::string{"Server endpoint path is invalid"}};
    auto cmd = next();
    if (!cmd) return std::unexpected(std::string{"missing command"});
    if (*cmd == "create"){
        auto topic_name = next();
        if (!topic_name) 
            return std::unexpected(std::string{"Need topic name"});
        if (!validate_topic_name(std::string(*topic_name)))
            return std::unexpected(std::format("Invalid topic name {:?}: expected 1-32 characters from a-z A-Z 0-9 _ . -", *topic_name));
        if (!next())
            return ClientArgs{.server_fifo=std::string{*main_fifo},.command=CreateArgs{.topic=std::string{*topic_name}}};
        else
            return std::unexpected{std::string{"Too many arguments for create command"}};
    }
    else if (*cmd == "list") {
        if (!next())
            return ClientArgs{.server_fifo=std::string{*main_fifo},.command=ListArgs{}};
        else
            return std::unexpected(std::string{"Too many arguments for list command"});
    }
    else if (*cmd == "subscribe") {
        auto topic_name = next();
        if (!topic_name) return std::unexpected(std::string{"Need topic name"});
        if (!validate_topic_name(std::string(*topic_name)))
            return std::unexpected(std::format("Invalid topic name {:?}: expected 1-32 characters from a-z A-Z 0-9 _ . -", *topic_name));
        auto client_id = next();
        if(!client_id)
            return std::unexpected(std::string{"No client_id"});
        if(!validate_client_id(std::string{client_id.value()})) return std::unexpected(std::string{"Client id is invalid"});
        SubscribeArgs sub{};
        sub.topic = std::string{*topic_name};
        sub.client_id = std::string{*client_id};
        bool has_prefix = false;
        while (auto flag = next()) {
            if (*flag == "--prefix") {
                if (has_prefix) return std::unexpected(std::string{"--prefix given twice"});
                auto value = next();
                if (!value) return std::unexpected(std::string{"No value for --prefix flag"});
                sub.prefix = std::string{*value};
                has_prefix = true;
            }
            else if (*flag == "--offset") {
                if (sub.offset) return std::unexpected(std::string{"--offset given twice"});
                auto value = next();
                if (!value) return std::unexpected(std::string{"No value for --offset flag"});
                std::uint32_t offset{};
                const char* first = value->data();
                const char* last = first + value->size();
                const auto [end, ec] = std::from_chars(first, last, offset);
                if (ec != std::errc{} || end != last)
                    return std::unexpected(std::format("Invalid offset {:?}: expected a number from 0 to {}", *value, std::numeric_limits<std::uint32_t>::max()));
                sub.offset = offset;
            }
            else if (*flag == "--raw") {
                sub.raw = true;
            }
            else {
                return std::unexpected(std::format("Unknown argument {:?} for subscribe command", *flag));
            }
        }
        return ClientArgs{.server_fifo = std::string{*main_fifo}, .command = std::move(sub)};
    }
    else if (*cmd == "info") {
        auto client_id = next();
        if(!client_id) return std::unexpected(std::string{"need client id for info"});
        auto c_id = std::string{*client_id};
        if(!validate_client_id(c_id)) return std::unexpected(std::string{"client id is invalid"});
        if(!next())
            return ClientArgs{.server_fifo = std::string{*main_fifo}, .command = InfoArgs{.client_id=c_id}};
        else
            return std::unexpected(std::string{"Invalid arg qty"});
    }
    else if (*cmd == "produce") {
        auto topic_name = next();
        if (!topic_name) return std::unexpected(std::string{"Need topic name"});
        if (!validate_topic_name(std::string(*topic_name)))
            return std::unexpected(std::format("Invalid topic name {:?}: expected 1-32 characters from a-z A-Z 0-9 _ . -", *topic_name));
        auto flag = next();
        auto raw = false;
       if (flag.has_value()) {
           if (*flag == "--raw")
               raw = true;
           else
               return std::unexpected(std::format("Unknown flag {:?}", *flag));
       }
        if(!next())
            return ClientArgs{.server_fifo = std::string{*main_fifo}, .command = ProduceArgs{.topic=std::string(*topic_name),.raw=raw}};
        else
            return std::unexpected(std::string{"Invalid arg qty"});
    }
    else {
        return std::unexpected(std::format("Unknown command {:?}", *cmd));
    }
}
