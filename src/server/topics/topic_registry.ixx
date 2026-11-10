module;
#include <string>
export module topic_registry;

import std;
import topic;
import protocol;

const std::regex pattern(R"([a-zA-Z0-9_.-]{1,32}$)");

export class TopicRegistry{
private:
	std::unordered_map<std::string, Topic> topics;
public:
	TopicRegistry() = default;
	TopicRegistry(const TopicRegistry&) = delete;
	TopicRegistry &operator=(const TopicRegistry&)= delete;

	std::uint8_t register_topic(std::string_view topic_name){
		if (!std::regex_match(std::string{topic_name}, pattern))
			return 1;
		if (topics.contains(std::string{topic_name}))
			return 2;
		topics.try_emplace(std::string{topic_name}, std::string{topic_name});
		return 0;
	}

	Topic* find_topic(std::string_view topic_name){
		auto topic = topics.find(std::string{topic_name});
		if (topic == topics.end())
			return nullptr;
		return &topic->second;
	}

	const std::vector<std::string> get_topics_list(){
		std::vector<std::string> topic_list;
		for (const auto& [key, topic] : topics){
			topic_list.push_back(key);
		}
		return topic_list;
	}

};
