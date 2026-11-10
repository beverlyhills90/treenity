module;
#include <stdexcept>
#include <variant>
export module command_handler;

import std;
import topic_registry;
import topic;
import protocol;

using ServerCommand = std::variant<CREATE,LIST,PRODUCE_OPEN,
                					PRODUCE,SUBSCRIBE,COMMIT,
                					DISCONNECT,INFO>;


export class ServerRequestHandler{
private:
	TopicRegistry &registry;

	RESPONSE create_responce(std::uint8_t request_type, std::uint8_t status, std::string text){
		const RESPONSE response{
			.request_type = request_type,
			.status = status,
			.text = text
		};
		return response;
	}

	RESPONSE handle_create(const ServerCommand &command){
		const auto& create = std::get<CREATE>(command);
		const auto res = registry.register_topic(create.topic);
		return create_responce(CREATE::type, res, "");
	}

	RESPONSE handle_list(){
		auto topics = registry.get_topics_list();
		auto text = topics
				| std::views::join_with(',')
				| std::ranges::to<std::string>();
		return create_responce(LIST::type, 0, text);
	}
public:
	ServerRequestHandler(TopicRegistry &topic_registry):
	registry(topic_registry)
	{}

	std::optional<RESPONSE> handle(const ServerCommand &command){
		if (std::holds_alternative<CREATE>(command))
			return handle_create(command);
		if (std::holds_alternative<LIST>(command))
			return handle_list();
		return std::nullopt;
	}
};
