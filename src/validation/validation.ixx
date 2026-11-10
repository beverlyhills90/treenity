import std;
export module validation;

const std::regex topic_name_pattern(R"([a-zA-Z0-9_.-]{1,32}$)");


export bool validate_topic_name(const std::string& topic_name){
	return std::regex_match(topic_name, topic_name_pattern);
}
