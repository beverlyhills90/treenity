export module validation;
import std;

static const std::regex topic_name_pattern(R"([a-zA-Z0-9_.-]{1,32}$)");
static const std::regex fifo_path_pattern(R"([^\x00]+)");
static const std::regex client_id_pattern(R"([a-zA-Z0-9_.-]{1,32})");



export bool validate_topic_name(const std::string& topic_name){
	return std::regex_match(topic_name, topic_name_pattern);
}

export bool validate_fifo_path(const std::string& fifo_path){
	return std::regex_match(fifo_path, fifo_path_pattern);
}

export bool validate_client_id(const std::string& client_id){
	return std::regex_match(client_id, client_id_pattern);
}
