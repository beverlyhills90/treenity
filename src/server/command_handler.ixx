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
import logger;
import sender_owner;
import channel;



using ServerCommand = std::variant<CREATE,LIST,PRODUCE_OPEN,
                					PRODUCE,SUBSCRIBE,COMMIT,
                					DISCONNECT,INFO>;


export class ServerRequestHandler{
private:
	TopicRegistry &registry;
	HashMap<SubscriberCard>& client_map;
	SenderOwner& senders;
	Logger& logger;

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
			logger.log(Level::Warn, "Command handler", std::format("Invalid reply FIFO path {:?}", create.reply_path));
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
			logger.log(Level::Warn, "Command handler", std::format("Invalid reply FIFO path {:?}", list_command.reply_path));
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
		    logger.log(Level::Warn, "Command handler", std::format("Invalid reply FIFO path {:?}", info_command.reply_path));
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
            logger.log(Level::Warn, "Command handler", std::format("Invalid reply FIFO path {:?}", produce_o_command.reply_path));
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
		    logger.log(Level::Warn, "Command handler", std::format("Invalid reply FIFO path {:?}", produce_command.reply_path));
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

	std::optional<RESPONSE> handle_subscribe(const ServerCommand &command){
		const auto& subscribe_command = std::get<SUBSCRIBE>(command);
		if (!validate_fifo_path(subscribe_command.reply_path)){
		    logger.log(Level::Warn, "Command handler", std::format("Invalid reply FIFO path {:?}", subscribe_command.reply_path));
			return std::nullopt;
		}
		if (!validate_topic_name(subscribe_command.topic))
			return create_response(SUBSCRIBE::type, 1, "Invalid topic name.");
		if(!validate_client_id(subscribe_command.client_id))
			return create_response(SUBSCRIBE::type, 1, "Invalid client id.");

		auto const topic_res = registry.find_topic(subscribe_command.topic);
		if (topic_res == nullptr)
			return create_response(SUBSCRIBE::type, 2, "Topic not found.");
		auto const is_active = client_map.find(subscribe_command.client_id);
		if(is_active.has_value() && is_active->channel && !is_active->channel->is_close())
			return create_response(SUBSCRIBE::type, 2, "Client has an active subscribe.");
		
		auto sender = Sender::create(subscribe_command.reply_path,logger);
		if(!sender.has_value()){
            logger.log(Level::Error, "Command handler", std::format("Sender for {:?} can not be created: {}", subscribe_command.reply_path, sender.error().message()));
			return std::nullopt;
		}
		auto chan = sender.value()->channel();

		if (!update_client_metadate(subscribe_command,chan)){
		    logger.log(Level::Error, "Command handler", std::format("Can not create or update metadata for {}", subscribe_command.client_id));
		    return create_response(SUBSCRIBE::type , 3, std::format("Can not create or update metadata for {}({})",subscribe_command.client_id,subscribe_command.reply_path));
		}

		Subscribe topic_command{
			.client_id = subscribe_command.client_id,
			.prefix = subscribe_command.prefix
		};
		if (!topic_res->send_command(topic_command)){
			logger.log(Level::Error, "Command handler", std::format("Subscribe for {:?} can not be enqueued to topic {:?}", subscribe_command.client_id, subscribe_command.topic));
			rollback_card(subscribe_command.client_id, is_active);
			return create_response(SUBSCRIBE::type , 3, "Failed to enqueue message.");
		}

		if(!senders.add(subscribe_command.client_id, std::move(sender.value()))){
		    logger.log(Level::Error, "Command handler", std::format("Fail to add sender for {}({:?})",subscribe_command.client_id,subscribe_command.reply_path));
			rollback_card(subscribe_command.client_id, is_active);
			topic_res->send_command(Unsubscribe{.client_id=subscribe_command.client_id,.prefix=subscribe_command.prefix});
			return create_response(SUBSCRIBE::type , 3, std::format("Fail to add sender for {}({:?})",subscribe_command.client_id,subscribe_command.reply_path));
		}
		
		return create_response(SUBSCRIBE::type, 0, "");
	}

	std::optional<RESPONSE> handle_commit(const ServerCommand &command){
		const auto commit_command = std::get<COMMIT>(command);
		if(!validate_client_id(commit_command.client_id)){
			logger.log(Level::Warn, "Command handler", std::format("Invalid client id {:?}, offset not updated", commit_command.client_id));
			return std::nullopt;
		}
		auto client_search = client_map.find(commit_command.client_id);
		if (!client_search.has_value()){
			logger.log(Level::Warn, "Command handler", std::format("Client {:?} does not exist, offset not updated", commit_command.client_id));
			return std::nullopt;
		}
		if(!(client_search->channel && !client_search->channel->is_close())){
			logger.log(Level::Warn, "Command handler", std::format("Client {:?} is not active, offset not updated", commit_command.client_id));
			return std::nullopt;
		}
		client_search->offset = commit_command.next_offset;
		client_map.update(commit_command.client_id, client_search.value());

		return std::nullopt;
	}

	std::optional<RESPONSE> handle_disconnect(const ServerCommand &command){
		const auto dis_command = std::get<DISCONNECT>(command);
		if(!validate_client_id(dis_command.client_id)){
			logger.log(Level::Warn, "Command handler", std::format("Invalid client id {:?}", dis_command.client_id));
			return std::nullopt;
		}
		auto client = client_map.find(dis_command.client_id);
		if (!client.has_value()){
			logger.log(Level::Warn, "Command handler", std::format("Client {:?} not found", dis_command.client_id));
			return std::nullopt;
		}
		if (!(client->channel && !client->channel->is_close())){
			logger.log(Level::Warn, "Command handler", std::format("Client {:?} is not active, nothing to disconnect", dis_command.client_id));
			return std::nullopt;
		}
		const auto topic = registry.find_topic(client->topic);
		if (!topic){
		    logger.log(Level::Warn, "Command handler", std::format("Topic is not found for client:{}", dis_command.client_id));
			if (!senders.remove(dis_command.client_id))
				logger.log(Level::Error, "Command handler", std::format("Sender of {:?} can not be removed", dis_command.client_id));
			client.value().channel = std::nullptr_t();
			if (!client_map.update(dis_command.client_id, *client))
				logger.log(Level::Error, "Command handler", std::format("Card of {:?} can not be updated after disconnect", dis_command.client_id));
			return std::nullopt;
		}
		if(!topic->send_command(Unsubscribe{.client_id=dis_command.client_id,.prefix=client->prefix})){
		    logger.log(Level::Warn, "Command handler", std::format("Client {:?} can not be disconnected", dis_command.client_id));
		}
		if (!senders.remove(dis_command.client_id))
			logger.log(Level::Error, "Command handler", std::format("Sender of {:?} can not be removed", dis_command.client_id));
		client.value().channel = std::nullptr_t();
		if (!client_map.update(dis_command.client_id, *client))
			logger.log(Level::Error, "Command handler", std::format("Card of {:?} can not be updated after disconnect", dis_command.client_id));
		return std::nullopt;
	}

	void rollback_card(const std::string& client_id, const std::optional<SubscriberCard>& previous){
		bool restored = false;
		if (previous.has_value())
			restored = client_map.update(client_id, *previous);
		else
			restored = client_map.remove(client_id);
		if (!restored)
			logger.log(Level::Error, "Command handler", std::format("Card of {:?} can not be rolled back", client_id));
	}

	bool update_client_metadate(const SUBSCRIBE& subscribe_command,std::shared_ptr<chan::Channel<std::vector<std::byte>>> chan){
		auto const client_res = client_map.find(subscribe_command.client_id);
		if (!client_res.has_value()){
			SubscriberCard new_card{
					.topic = subscribe_command.topic,
					.offset = subscribe_command.offset,
					.prefix = subscribe_command.prefix,
					.ipc_path = subscribe_command.reply_path,
					.channel = chan,
				};
			auto const res = client_map.insert(subscribe_command.client_id, new_card);
			return res;
		}
		else{
			if(subscribe_command.has_offset == 1){
				SubscriberCard new_card{
					.topic = subscribe_command.topic,
					.offset = subscribe_command.offset,
					.prefix = subscribe_command.prefix,
					.ipc_path = subscribe_command.reply_path,
					.channel = chan,
				};
				auto const res = client_map.update(subscribe_command.client_id, new_card);
				return res;
			}
			if(subscribe_command.has_offset == 0){
				SubscriberCard new_card{
					.topic = subscribe_command.topic,
					.offset = client_res.value().offset,
					.prefix = subscribe_command.prefix,
					.ipc_path = subscribe_command.reply_path,
					.channel = chan,
				};
				auto const res = client_map.update(subscribe_command.client_id, new_card);
				return res;
			}
		}
		return false;
	}

public:
	ServerRequestHandler(TopicRegistry &topic_registry, HashMap<SubscriberCard> &client_map, SenderOwner& senders,Logger& logger):
	registry(topic_registry),
	client_map(client_map),
	senders(senders),
	logger(logger)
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
		if (std::holds_alternative<SUBSCRIBE>(command))
			return handle_subscribe(command);
		if (std::holds_alternative<COMMIT>(command))
			return handle_commit(command);
		if (std::holds_alternative<DISCONNECT>(command))
			return handle_disconnect(command);
		return std::nullopt;
	}
};
