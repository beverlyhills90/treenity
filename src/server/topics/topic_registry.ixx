module;
export module topic_registry;

import std;
import topic;
import protocol;
import validation;
import hash_map;

export class TopicRegistry{
private:
	std::unordered_map<std::string, Topic> topics;
public:
	TopicRegistry() = default;
	TopicRegistry(const TopicRegistry&) = delete;
	TopicRegistry &operator=(const TopicRegistry&)= delete;

	std::uint8_t register_topic(std::string_view topic_name,HashMap<SubscriberCard>& subs){
		if (!validate_topic_name(std::string{topic_name}))
			return 1;
		if (topics.contains(std::string{topic_name}))
			return 2;
		topics.try_emplace(std::string{topic_name}, std::string{topic_name}, subs);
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
