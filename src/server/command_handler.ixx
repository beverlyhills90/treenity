module;
#include <nlohmann/json.hpp>
export module command_handler;

import std;
import topic_registry;
import topic;
import protocol;
import hash_map;
import validation;
import subscriber_sender;


using ServerCommand = std::variant<CREATE,LIST,PRODUCE_OPEN,
                					PRODUCE,SUBSCRIBE,COMMIT,
                					DISCONNECT,INFO>;


export class ServerRequestHandler{
private:
	TopicRegistry &registry;
	HashMap<SubscriberCard>& client_map;
	HashMap<std::shared_ptr<Sender>>& sender_map;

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

		const auto res = registry.register_topic(create.topic, client_map);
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
		if (!client_info.has_value()){
			return create_response(INFO::type, 2, "Client not found.");
		}
		nlohmann::json data = {
			{"client", info_command.client_id},
			{"topic", client_info->topic},
			{"offset", client_info->offset},
			{"prefix", client_info->prefix},
			{"ipc", client_info->ipc_path}
		};
		std::string text = data.dump();
		return create_response(INFO::type, 0, text);
	}

	std::optional<RESPONSE> handle_produce_o(const ServerCommand &command){
		const auto& produce_o_command = std::get<PRODUCE_OPEN>(command);
		if (!validate_fifo_path(produce_o_command.reply_path)){
			std::println(std::cerr, "Invalid reply FIFO path.");
			return std::nullopt;
		}
		if (!validate_topic_name(produce_o_command.topic))
			return create_response(PRODUCE_OPEN::type, 1, "Invalid topic name.");
		const auto topic = registry.find_topic(produce_o_command.topic);
		if (topic != nullptr){
			return create_response(PRODUCE_OPEN::type, 0 , "");
		}
		return create_response(PRODUCE_OPEN::type, 2, "Topic not found.");
	}

	std::optional<RESPONSE> handle_produce(const ServerCommand &command){
		const auto& produce_command = std::get<PRODUCE>(command);
		if (!validate_fifo_path(produce_command.reply_path)){
			std::println(std::cerr, "Invalid reply FIFO path.");
			return std::nullopt;
		}
		if (!validate_topic_name(produce_command.topic))
			return create_response(PRODUCE::type, 1, "Invalid topic name.");
		//Not sure if value + key len has to be checked on entry.
		auto const res =  registry.find_topic(produce_command.topic);
		if (res == nullptr)
			return create_response(PRODUCE::type, 2, "Topic not found.");
		Produce topic_produce{
			.key=produce_command.key,
			.value=produce_command.value
		};
		if(!res->send_command(topic_produce))
			return create_response(PRODUCE::type, 3, "Failed to enqueue message.");
		return create_response(PRODUCE::type, 0, "");
	}

public:
	ServerRequestHandler(TopicRegistry &topic_registry, HashMap<SubscriberCard> &client_map, HashMap<std::shared_ptr<Sender>> &sender_map):
	registry(topic_registry),
	client_map(client_map),
	sender_map(sender_map)
	{}

	std::optional<RESPONSE> handle(const ServerCommand &command){
		if (std::holds_alternative<CREATE>(command))
			return handle_create(command);
		if (std::holds_alternative<LIST>(command))
			return handle_list(command);
		if (std::holds_alternative<INFO>(command))
			return handle_info(command);
		if (std::holds_alternative<PRODUCE_OPEN>(command))
			return handle_produce_o(command);
		if (std::holds_alternative<PRODUCE>(command))
			return handle_produce(command);

		return std::nullopt;
	}
};
