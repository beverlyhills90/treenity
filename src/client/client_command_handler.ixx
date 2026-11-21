export module client_handler;
import std;
import validation;
import protocol;


std::optional<std::vector<std::byte>> handle_create(const int& argc,char *argv[], const std::string& reply_path){
	if (argc != 4){
		//TODO logger
		std::println(std::cerr, "Incorrect amount of arguments.");
		return std::nullopt;
	}
	if (!validate_topic_name(argv[3])){
		//TODO logger
		std::println(std::cerr, "Invalid topic name.");
		return std::nullopt;
	}
	CREATE create_bytes{
		.reply_path = reply_path,
		.topic = argv[3]
	};
	return create_bytes.serialize();
}

using Handler = std::function<std::optional<std::vector<std::byte>>(const int& argc, char *argv[], const std::string& reply_path)>;


std::unordered_map<std::string, Handler> commands = {
	{"create", handle_create}
};


export std::optional<std::vector<std::byte>> client_command_handler(const int& argc, char *argv[], const std::string& reply_path){
	if (argc <= 3){
		std::println(std::cerr, "Incorrect number of arguments.");
        return std::nullopt;
	}
	if (!validate_fifo_path(argv[1])){
		//TODO logger
		std::println(std::cerr, "Incorrect reply path.");
		return std::nullopt;
	}
	if(!commands.contains(argv[2])){
		//TODO logger
		std::println(std::cerr, "Invalid command.");
		return std::nullopt;
	}
	auto command = commands[argv[2]];
	auto result = command(argc, argv, reply_path);
	return result;
}
