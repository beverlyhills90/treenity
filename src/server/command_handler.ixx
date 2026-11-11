module;
#include <nlohmann/json.hpp>
export module command_handler;

import std;
import topic_registry;
import topic;
import protocol;
import hash_map;
import validation;


using ServerCommand = std::variant<CREATE,LIST,PRODUCE_OPEN,
                					PRODUCE,SUBSCRIBE,COMMIT,
                					DISCONNECT,INFO>;


export class ServerRequestHandler{
private:
	TopicRegistry &registry;
	HashMap& client_map;

	RESPONSE create_response(std::uint8_t request_type, std::uint8_t status, std::string text){
		const RESPONSE response{
			.request_type = request_type,
			.status = status,
			.text = text
		};

		return response;
	}

	std::optional<RESPONSE> handle_create(const ServerCommand &command){
		const auto& create = std::get<CREATE>(command);

		if (!validate_fifo_path(create.reply_path)){
			std::println(std::cerr, "Invalid reply FIFO path.");
			return std::nullopt;
		}

		const auto res = registry.register_topic(create.topic);
		if (res == 2)
			return create_response(CREATE::type, res, "Topic already exists.");
		if (res == 1)
			return create_response(CREATE::type, res, "Forbidden topic name.");
		if (res == 0)
			return create_response(CREATE::type, res, "");

		return std::nullopt;
	}

	std::optional<RESPONSE> handle_list(const ServerCommand &command){
		const auto& list_command = std::get<LIST>(command);

		if (!validate_fifo_path(list_command.reply_path)){
			std::println(std::cerr, "Invalid reply FIFO path.");
			return std::nullopt;
		}

		auto topics = registry.get_topics_list();
		auto text = topics
				| std::views::join_with(',')
				| std::ranges::to<std::string>();

		return create_response(LIST::type, 0, text);
	}

	std::optional<RESPONSE> handle_info(const ServerCommand &command){
		const auto &info_command = std::get<INFO>(command);
		if (!validate_fifo_path(info_command.reply_path)){
			std::println(std::cerr, "Invalid reply FIFO path.");
			return std::nullopt;
		}
		if (!validate_client_id(info_command.client_id)){
			return create_response(INFO::type, 1, "Invalid client ID format.");
		}
		const auto client_info = client_map.find(info_command.client_id);
		if (client_info == nullptr){
			return create_response(INFO::type, 2, "Client not found.");
		}
		nlohmann::json data = {
			{"client", info_command.client_id},
			{"topic", client_info->value.topic},
			{"offset", client_info->value.offset},
			{"prefix", client_info->value.prefix},
			{"ipc", client_info->value.ipc_path}
		};
		std::string text = data.dump();
		return create_response(INFO::type, 0, text);
	}

public:
	ServerRequestHandler(TopicRegistry &topic_registry, HashMap &client_map):
	registry(topic_registry),
	client_map(client_map)
	{}

	std::optional<RESPONSE> handle(const ServerCommand &command){
		if (std::holds_alternative<CREATE>(command))
			return handle_create(command);
		if (std::holds_alternative<LIST>(command))
			return handle_list(command);

		return std::nullopt;
	}
};
