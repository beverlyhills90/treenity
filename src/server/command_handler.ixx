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
import ipc_paths;




using ServerCommand = std::variant<CREATE,LIST,PRODUCE_OPEN,
                					PRODUCE,SUBSCRIBE,COMMIT,
                					DISCONNECT,INFO>;


export class ServerRequestHandler{
private:
    bool stopping = false;
	TopicRegistry &registry;
	HashMap<SubscriberCard>& client_map;
	IpcPaths& ipc_paths;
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

	void send_response(const std::string& reply_path, const RESPONSE& response){
		auto sender = Sender::create(reply_path, logger, SenderKind::Response);
		if (!sender) {
			logger.log(Level::Warn, "Command handler", std::format("Failed to open reply FIFO {:?}: {}",
				reply_path, sender.error().message()));
			return;
		}
		ipc_paths.add(reply_path);
		const auto queue = sender.value()->channel();
		if (!queue->send(response.serialize())) {
			logger.log(Level::Warn, "Command handler", std::format("Failed to queue response for {:?}", reply_path));
			return;
		}
		queue->close();
		if (!senders.add(std::format("reply:{}", reply_path), std::move(sender.value())))
			logger.log(Level::Warn, "Command handler", std::format("Sender owner rejected reply for {:?}", reply_path));
	}

	void handle_create(const ServerCommand &command){
		const auto& create = std::get<CREATE>(command);

		if (!validate_fifo_path(create.reply_path)){
			logger.log(Level::Warn, "Command handler", std::format("Invalid reply FIFO path {:?}", create.reply_path));
			return;
		}

		const auto res = registry.register_topic(create.topic, client_map);
		RESPONSE response;
		if (res == 2)
			response = create_response(CREATE::type, res, "Topic already exists.");
		if (res == 1)
			response = create_response(CREATE::type, res, "Forbidden topic name.");
		if (res == 0)
			response =  create_response(CREATE::type, res, "");
		send_response(create.reply_path, response);
	}

	void handle_list(const ServerCommand &command){
		const auto& list_command = std::get<LIST>(command);

		if (!validate_fifo_path(list_command.reply_path)){
			logger.log(Level::Warn, "Command handler", std::format("Invalid reply FIFO path {:?}", list_command.reply_path));
			return;
		}

		auto topics = registry.get_topics_list();
		auto text = topics
				| std::views::join_with(',')
				| std::ranges::to<std::string>();
		send_response(list_command.reply_path, create_response(LIST::type, 0, text));
	}

	void handle_info(const ServerCommand &command){
		const auto &info_command = std::get<INFO>(command);
		if (!validate_fifo_path(info_command.reply_path)){
		    logger.log(Level::Warn, "Command handler", std::format("Invalid reply FIFO path {:?}",
				info_command.reply_path));
			return;
		}
		RESPONSE response;
		if (!validate_client_id(info_command.client_id)) {
			response = create_response(INFO::type, 1, "Invalid client ID format.");
		} else {
			const auto client_info = client_map.find(info_command.client_id);
			if (!client_info.has_value()) {
				response = create_response(INFO::type, 2, "Client not found.");
			} else {
				nlohmann::json data = {
					{"client", info_command.client_id},
					{"topic", client_info->topic},
					{"offset", client_info->offset},
					{"prefix", client_info->prefix},
					{"ipc", client_info->ipc_path}
				};
				std::string text = data.dump(-1, ' ', false, nlohmann::json::error_handler_t::replace);
				response = create_response(INFO::type, 0, text);
			}
		}
		send_response(info_command.reply_path, response);
	}

	void handle_produce_o(const ServerCommand &command){
		const auto& produce_o_command = std::get<PRODUCE_OPEN>(command);
		if (!validate_fifo_path(produce_o_command.reply_path)){
            logger.log(Level::Warn, "Command handler", std::format("Invalid reply FIFO path {:?}", produce_o_command.reply_path));
			return;
		}

		RESPONSE response;
		if (!validate_topic_name(produce_o_command.topic)) {
			response = create_response(PRODUCE_OPEN::type, 1, "Invalid topic name.");
		} else {
			const auto topic = registry.find_topic(produce_o_command.topic);
			if (topic != nullptr)
				response = create_response(PRODUCE_OPEN::type, 0, "");
			else
				response = create_response(PRODUCE_OPEN::type, 2, "Topic not found.");
		}
		send_response(produce_o_command.reply_path, response);
	}

	void handle_produce(const ServerCommand &command){
		const auto& produce_command = std::get<PRODUCE>(command);
		if (!validate_fifo_path(produce_command.reply_path)){
		    logger.log(Level::Warn, "Command handler", std::format("Invalid reply FIFO path {:?}", produce_command.reply_path));
			return;
		}
		if (!validate_topic_name(produce_command.topic)) {
			send_response(produce_command.reply_path, create_response(PRODUCE::type, 1, "Invalid topic name."));
			return;
		}
		//Not sure if value + key len has to be checked on entry.
		auto* topic = registry.find_topic(produce_command.topic);
		if (topic == nullptr) {
			send_response(produce_command.reply_path, create_response(PRODUCE::type, 2, "Topic not found."));
			return;
		}
		Produce topic_produce{
			.key=produce_command.key,
			.value=produce_command.value
		};
		if (!topic->send_command(std::move(topic_produce))) {
			send_response(produce_command.reply_path, create_response(PRODUCE::type, 3, "Failed to enqueue message."));
			return;
		}
		send_response(produce_command.reply_path, create_response(PRODUCE::type, 0, ""));
	}

	void handle_subscribe(const ServerCommand &command){
		const auto& subscribe_command = std::get<SUBSCRIBE>(command);
		if (!validate_fifo_path(subscribe_command.reply_path)){
		    logger.log(Level::Warn, "Command handler", std::format("Invalid reply FIFO path {:?}", subscribe_command.reply_path));
			return;
		}
		if (!validate_topic_name(subscribe_command.topic)){
			send_response(subscribe_command.reply_path, create_response(SUBSCRIBE::type, 1, "Invalid topic name."));
			return;
		}
		else if(!validate_client_id(subscribe_command.client_id)){
			send_response(subscribe_command.reply_path, create_response(SUBSCRIBE::type, 1, "Invalid client id."));
			return;
		}

		auto const topic_res = registry.find_topic(subscribe_command.topic);
		if (topic_res == nullptr){
			send_response(subscribe_command.reply_path, create_response(SUBSCRIBE::type, 2, "Topic not found."));
			return;
		}
		const auto& id = subscribe_command.client_id;
		const auto& reply_path = subscribe_command.reply_path;
		const auto previous = client_map.find(id);
		if (previous && previous->channel && !previous->channel->is_close()){
			send_response(subscribe_command.reply_path, create_response(SUBSCRIBE::type, 2, "Client has an active subscribe."));
			return;
		}
		auto sender = Sender::create(reply_path, logger, SenderKind::Subscriber);
		if(!sender.has_value()){
            logger.log(Level::Error, "Command handler", std::format("Sender for {:?} can not be created: {}", subscribe_command.reply_path, sender.error().message()));
			return;
		}

		ipc_paths.add(reply_path);
		
		const auto chan = sender.value()->channel();

		// A closed Sender may still have an entry in the old topic's trie.
		if (previous && previous->channel) {
			if (auto* old_topic = registry.find_topic(previous->topic)) {
				old_topic->send_command(Unsubscribe{.client_id = id, .prefix = previous->prefix});
			}
		}

		Subscribe topic_command{
			.client_id = id,
			.prefix = subscribe_command.prefix,
			.finish = [&](bool inserted) {
				if (!inserted) {
					chan->send(create_response(SUBSCRIBE::type, 3, "Failed to register subscription.").serialize());
					return false;
				}
				if (!update_client_metadata(subscribe_command, previous, chan)) {
					logger.log(Level::Error, "Command handler", std::format("Can not create or update metadata for {}", id));
					chan->send(create_response(SUBSCRIBE::type, 3, std::format("Can not create or update metadata for {}({})", id, reply_path)).serialize());
					return false;
				}
				if (!senders.add(id, std::move(sender.value()))) {
					const auto error = std::format("Fail to add sender for {}({:?})", id, reply_path);
					logger.log(Level::Error, "Command handler", error);
					rollback_card(id, previous);
					send_response(reply_path, create_response(SUBSCRIBE::type, 3, error));
					return false;
				}
				if (!chan->send(create_response(SUBSCRIBE::type, 0, "").serialize())) {
					rollback_card(id, previous);
					senders.remove(id);
					return false;
				}
				auto journal = topic_res->get_journalptr();
				auto client = client_map.find(subscribe_command.client_id);
				if (!client.has_value()){
					logger.log(Level::Error, "Command handler", std::format("Can not send history for {}",subscribe_command.client_id));
					rollback_card(id, previous);
					senders.remove(id);
					return false;
				}
				auto offset = client.value().offset;
				auto history = journal->repeat_history(offset, journal->next_offset(),subscribe_command.prefix);
				for (const auto& h : history){
					auto m = MSG{.offset=h.offset,.key=h.message.key,.value=h.message.value};
					if(!chan->send(m.serialize())){
						logger.log(Level::Error, "Command handler", std::format("Can not send history for {}",subscribe_command.client_id));
						rollback_card(id, previous);
						senders.remove(id);
						return false;
					}
				}
				return true;
			},
		};
		auto done = topic_command.done.get_future();
		if (!topic_res->send_command(std::move(topic_command))) {
			logger.log(Level::Error, "Command handler", std::format("Subscribe for {:?} can not be enqueued to topic {:?}", id, subscribe_command.topic));
			chan->send(create_response(SUBSCRIBE::type, 3, "Failed to enqueue message.").serialize());
			return;
		}

		// The callback borrows this invocation's state until Topic finishes it.
		done.get();
	}

	void handle_commit(const ServerCommand &command){
		const auto commit_command = std::get<COMMIT>(command);
		if(!validate_client_id(commit_command.client_id)){
			logger.log(Level::Warn, "Command handler", std::format("Invalid client id {:?}, offset not updated", commit_command.client_id));
			return;
		}
		auto client_search = client_map.find(commit_command.client_id);
		if (!client_search.has_value()){
			logger.log(Level::Warn, "Command handler", std::format("Client {:?} does not exist, offset not updated", commit_command.client_id));
			return;
		}
		if(!client_search.value().channel){
			logger.log(Level::Warn, "Command handler", std::format("Client {:?} is not active, offset not updated", commit_command.client_id));
			return;
		}
		if (client_search->channel && !client_search->channel->is_close()){
    		client_search->offset = commit_command.next_offset;
    		client_map.update(commit_command.client_id, client_search.value());
		}
		if (client_search->channel && client_search->channel->is_close()){
		    if (stopping){
    		    client_search->offset = commit_command.next_offset;
        		client_map.update(commit_command.client_id, client_search.value());
			}
		}
	}

	void handle_disconnect(const ServerCommand &command){
		const auto& id = std::get<DISCONNECT>(command).client_id;
		if (!validate_client_id(id)) {
			logger.log(Level::Warn, "Command handler", std::format("Invalid client id {:?}", id));
			return;
		}
		auto client = client_map.find(id);
		if (!client) {
			logger.log(Level::Warn, "Command handler", std::format("Client {:?} not found", id));
			return;
		}
		if (!client->channel) {
			logger.log(Level::Warn, "Command handler", std::format("Client {:?} is not active, nothing to disconnect", id));
			return;
		}

		if (auto* topic = registry.find_topic(client->topic)) {
			Unsubscribe unsubscribe{
				.client_id = id,
				.prefix = client->prefix,
				.done = std::promise<void>{}
			};
			auto done = unsubscribe.done->get_future();
			if (topic->send_command(std::move(unsubscribe))) {
				done.get();
			} else {
				logger.log(Level::Warn, "Command handler", std::format("Unsubscribe for {:?} can not be enqueued to topic {:?}", id, client->topic));
			}
		} else {
			logger.log(Level::Warn, "Command handler", std::format("Topic {:?} not found for client {:?}", client->topic, id));
		}

		client->channel->close();
		if (!senders.remove(id)) {
			logger.log(Level::Error, "Command handler", std::format("Sender of {:?} can not be removed", id));
		}
		client->channel.reset();
		if (!client_map.update(id, *client)) {
			logger.log(Level::Error, "Command handler", std::format("Card of {:?} can not be updated after disconnect", id));
		}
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

	bool update_client_metadata(const SUBSCRIBE& subscribe_command,
	                            const std::optional<SubscriberCard>& previous,
	                            const std::shared_ptr<chan::Channel<std::vector<std::byte>>>& channel){
		if (subscribe_command.has_offset > 1) {
			return false;
		}

		std::uint32_t offset = 0;
		if (subscribe_command.has_offset == 1) {
			offset = subscribe_command.offset;
		} else if (previous && previous->topic == subscribe_command.topic) {
			offset = previous->offset;
		}

		const SubscriberCard card{
			.topic = subscribe_command.topic,
			.offset = offset,
			.prefix = subscribe_command.prefix,
			.ipc_path = subscribe_command.reply_path,
			.channel = channel
		};
		if (previous) {
			return client_map.update(subscribe_command.client_id, card);
		}
		return client_map.insert(subscribe_command.client_id, card);
	}

public:
	ServerRequestHandler(TopicRegistry &topic_registry, HashMap<SubscriberCard> &client_map, SenderOwner& senders,Logger& logger,IpcPaths& ipc_paths):
	registry(topic_registry),
	client_map(client_map),
	ipc_paths(ipc_paths),
	senders(senders),
	logger(logger)
	{}

	void handle(const ServerCommand &command){
		if (std::holds_alternative<CREATE>(command))
			handle_create(command);
		else if (std::holds_alternative<LIST>(command))
			handle_list(command);
		else if (std::holds_alternative<INFO>(command))
			handle_info(command);
		else if (std::holds_alternative<PRODUCE_OPEN>(command))
			handle_produce_o(command);
		else if (std::holds_alternative<PRODUCE>(command))
			handle_produce(command);
		else if (std::holds_alternative<SUBSCRIBE>(command))
			handle_subscribe(command);
		else if (std::holds_alternative<COMMIT>(command))
			handle_commit(command);
		else if (std::holds_alternative<DISCONNECT>(command))
			handle_disconnect(command);
	}

	auto begin_shutdown() {
	    stopping = true;
	}
};
