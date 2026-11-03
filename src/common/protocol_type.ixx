export module protocol:type;
import readwrite;

import std;


export enum class TYPE {
    MESSAGE=1,SHUTDOWN=8,CREATE=16,LIST=17,PRODUCE_OPEN=18,PRODUCE=19,SUBSCRIBE=20,COMMIT=21,DISCONNECT=22,INFO=23,RESPONSE=32
};

export struct MSG{
    static constexpr std::uint8_t type = static_cast<std::uint8_t>(TYPE::MESSAGE);
    std::uint32_t offset;
    std::string key;
    std::string value;

    bool operator==(const MSG&) const = default;

    auto serialize() const -> std::vector<std::byte>{
        auto w = Writer{};
        auto payload_len = static_cast<std::uint32_t>(key.length() + value.length() + 3 * 4);
        w.u8(type);
        w.u32(payload_len);
        w.u32(offset);
        w.str(key);
        w.str(value);
        return w.buf;
    }

    static auto deserialize(std::span<const std::byte> frame) -> std::optional<MSG> {
        auto r = Reader{frame};
        // buf is a whole frame. The resolver has already read `type`
        auto type = r.u8();
        if (!type) return std::nullopt;
        auto payload_len = r.u32();
        if (!payload_len) return std::nullopt;
        if (*payload_len > 1036) return std::nullopt;
        if (*payload_len + 5 != frame.size()) return std::nullopt;
        auto offset = r.u32();
        if (!offset) return std::nullopt;
        auto key_len = r.u32();
        if(!key_len) return std::nullopt;
        auto key_raw = r.n(*key_len);
        if (!key_raw) return std::nullopt;
        auto key = span2str(*key_raw);
        auto value_len = r.u32();
        if (!value_len) return std::nullopt;
        auto value_raw = r.n(*value_len);
        if (!value_raw) return std::nullopt;
        auto value = span2str(*value_raw);
        if (value.length() + key.length() + 4*3 != *payload_len) return std::nullopt;
        return MSG{.offset = *offset, .key = key, .value = value};
    }    
};

export struct SHUTDOWN{
    static constexpr std::uint8_t type = static_cast<std::uint8_t>(TYPE::SHUTDOWN);

    bool operator==(const SHUTDOWN&) const = default;

    auto serialize() const -> std::vector<std::byte>{
        auto w = Writer{};
        w.u8(type);
        w.u32(0);
        return w.buf;
    }

    static auto deserialize(std::span<const std::byte> frame) -> std::optional<SHUTDOWN>{
        auto r = Reader{frame};
        auto type = r.u8();
        if (!type) return std::nullopt;
        auto payload_len = r.u32();
        if (!payload_len) return std::nullopt;
        if (*payload_len != 0) return std::nullopt;
        if (*payload_len + 5 != frame.size()) return std::nullopt;
        return SHUTDOWN{};
    }
};

export struct CREATE{
    static constexpr std::uint8_t type = static_cast<std::uint8_t>(TYPE::CREATE);
    std::string reply_path;
    std::string topic;

    bool operator==(const CREATE&) const = default;

    auto serialize() const -> std::vector<std::byte>{
        auto w = Writer{};
        auto payload_len = static_cast<std::uint32_t>(reply_path.length() + topic.length() + 2 * 4);
        w.u8(type);
        w.u32(payload_len);
        w.str(reply_path);
        w.str(topic);
        return w.buf;
    }
    static auto deserialize(std::span<const std::byte> frame) -> std::optional<CREATE>{
        auto r = Reader{frame};
        auto type = r.u8();
        if (!type) return std::nullopt;
        auto payload_len = r.u32();
        if (!payload_len) return std::nullopt;
        if (*payload_len + 5 != frame.size()) return std::nullopt;
        auto reply_path_len = r.u32();
        if (!reply_path_len) return std::nullopt;
        auto reply_path_row = r.n(*reply_path_len);
        if (!reply_path_row) return std::nullopt;
        auto topic_len = r.u32();
        if (!topic_len) return std::nullopt;
        auto topic_raw = r.n(*topic_len);
        if(!topic_raw) return std::nullopt;
        auto replay_path = span2str(*reply_path_row);
        auto topic = span2str(*topic_raw);
        if (replay_path.length() + topic.length() + 2 * 4 != *payload_len) return std::nullopt; 
        return CREATE{.reply_path = replay_path,.topic = topic};   
    }
};

export struct LIST{
    static constexpr std::uint8_t type = static_cast<std::uint8_t>(TYPE::LIST);
    std::string reply_path;

    bool operator==(const LIST&) const = default;

    auto serialize() const -> std::vector<std::byte>{
        auto w = Writer{};
        auto payload_len = static_cast<std::uint32_t>(reply_path.length() + 4);
        w.u8(type);
        w.u32(payload_len);
        w.str(reply_path);
        return w.buf;
    }
    static auto deserialize(std::span<const std::byte> frame) -> std::optional<LIST>{
        auto r = Reader{frame};
        auto type = r.u8();
        if (!type) return std::nullopt;
        auto payload_len = r.u32();
        if (!payload_len) return std::nullopt;
        if (*payload_len + 5 != frame.size()) return std::nullopt;
        auto reply_path_len = r.u32();
        if (!reply_path_len) return std::nullopt;
        auto reply_path_raw = r.n(*reply_path_len);
        if (!reply_path_raw) return std::nullopt;
        auto reply_path = span2str(*reply_path_raw);
        if (reply_path.length() + 4 != *payload_len) return std::nullopt;
        return LIST{.reply_path=reply_path};
    }
    
};

export struct PRODUCE_OPEN{
    static constexpr std::uint8_t type = static_cast<std::uint8_t>(TYPE::PRODUCE_OPEN);
    std::string reply_path;
    std::string topic;

    bool operator==(const PRODUCE_OPEN&) const = default;

    auto serialize() const -> std::vector<std::byte>{
        auto w = Writer{};
        auto payload_len = static_cast<std::uint32_t>(reply_path.length() + topic.length() + 2 * 4);
        w.u8(type);
        w.u32(payload_len);
        w.str(reply_path);
        w.str(topic);
        return w.buf;
    }

    static auto deserialize(std::span<const std::byte> frame) -> std::optional<PRODUCE_OPEN>{
        auto r = Reader{frame};
        auto type = r.u8();
        if (!type) return std::nullopt;
        auto payload_len = r.u32();
        if (!payload_len) return std::nullopt;
        if (*payload_len + 5 != frame.size()) return std::nullopt; 
        auto reply_path_len = r.u32();
        if (!reply_path_len) return std::nullopt;
        auto reply_path_raw = r.n(*reply_path_len);
        if (!reply_path_raw) return std::nullopt;
        auto reply_path=span2str(*reply_path_raw);
        auto topic_len = r.u32();
        if (!topic_len) return std::nullopt;
        auto topic_raw = r.n(*topic_len);
        if (!topic_raw) return std::nullopt;
        auto topic = span2str(*topic_raw);
        if(topic.length() + reply_path.length() + 8 != *payload_len) return std::nullopt;
        return PRODUCE_OPEN{.reply_path=reply_path,.topic=topic};
    }
};

export struct PRODUCE{
    static constexpr std::uint8_t type = static_cast<std::uint8_t>(TYPE::PRODUCE);
    std::string reply_path;
    std::string topic;
    std::string key;
    std::string value;

    bool operator==(const PRODUCE&) const = default;

    auto serialize() const -> std::vector<std::byte>{
        auto w = Writer{};
        auto payload_len = static_cast<std::uint32_t>(reply_path.length() + topic.length() + key.length() + value.length() + 4 * 4);
        w.u8(type);
        w.u32(payload_len);
        w.str(reply_path);
        w.str(topic);
        w.str(key);
        w.str(value);
        return w.buf;
    }

    static auto deserialize(std::span<const std::byte> frame) -> std::optional<PRODUCE>{
        auto r = Reader{frame};
        auto type = r.u8();
        if (!type) return std::nullopt;
        auto payload_len = r.u32();
        if (!payload_len) return std::nullopt;
        if (*payload_len + 5 != frame.size()) return std::nullopt; 
        auto reply_path_len = r.u32();
        if (!reply_path_len) return std::nullopt;
        auto reply_path_raw = r.n(*reply_path_len);
        if (!reply_path_raw) return std::nullopt;
        auto replay_path = span2str(*reply_path_raw);
        auto topic_len = r.u32();
        if (!topic_len) return std::nullopt;
        auto topic_raw = r.n(*topic_len);
        if (!topic_raw) return std::nullopt;
        auto topic = span2str(*topic_raw);
        auto key_len = r.u32();
        if(!key_len) return std::nullopt;
        auto key_raw = r.n(*key_len);
        if (!key_raw) return std::nullopt;
        auto key = span2str(*key_raw);
        auto value_len = r.u32();
        if (!value_len) return std::nullopt;
        auto value_raw = r.n(*value_len);
        if (!value_raw) return std::nullopt;
        auto value = span2str(*value_raw);
        if (replay_path.length() + 16 + topic.length() + key.length() + value.length() != *payload_len) return std::nullopt;
        return PRODUCE
        {
            .reply_path=replay_path,
            .topic=topic,
            .key=key,
            .value=value
        };
    }
};

export struct SUBSCRIBE{
    static constexpr std::uint8_t type = static_cast<std::uint8_t>(TYPE::SUBSCRIBE);
    std::string reply_path;
    std::string client_id;
    std::string topic;
    std::string prefix;
    std::uint8_t has_offset;
    std::uint32_t offset; // only on the wire when has_offset == 1

    bool operator==(const SUBSCRIBE&) const = default;

    auto serialize() const -> std::vector<std::byte>{
        auto w = Writer{};
        auto payload_len = static_cast<std::uint32_t>(reply_path.length() + topic.length() + client_id.length() + prefix.length() + 4 * 4 + 1);
        if (has_offset == 1) payload_len += 4;
        w.u8(type);     
        w.u32(payload_len);
        w.str(reply_path);
        w.str(client_id);
        w.str(topic);
        w.str(prefix);
        w.u8(has_offset);
        if (has_offset == 1) w.u32(offset);
        return w.buf;
    }

    static auto deserialize(std::span<const std::byte> frame) -> std::optional<SUBSCRIBE>{
        auto r = Reader{frame};
        auto type = r.u8();
        if (!type) return std::nullopt;
        auto payload_len = r.u32();
        if (!payload_len) return std::nullopt;
        if (*payload_len + 5 != frame.size()) return std::nullopt;
        auto reply_path_len = r.u32();
        if (!reply_path_len) return std::nullopt;
        auto reply_path_raw = r.n(*reply_path_len);
        if (!reply_path_raw) return std::nullopt;
        auto replay_path_str = span2str(*reply_path_raw);
        auto client_id_len = r.u32();
        if (!client_id_len) return std::nullopt;
        auto client_id_raw = r.n(*client_id_len);
        if (!client_id_raw) return std::nullopt;
        auto client_id = span2str(*client_id_raw);
        auto topic_len = r.u32();
        if (!topic_len) return std::nullopt;
        auto topic_raw = r.n(*topic_len);
        if (!topic_raw) return std::nullopt;
        auto topic = span2str(*topic_raw);
        auto prefix_len = r.u32();
        if(!prefix_len) return std::nullopt;
        auto prefix_raw = r.n(*prefix_len);
        if (!prefix_raw) return std::nullopt;
        auto prefix = span2str(*prefix_raw);
        auto has_offset = r.u8();
        if (!has_offset) return std::nullopt;
        if (*has_offset != 1 && *has_offset != 0) return std::nullopt;
        std::uint32_t offset = 0;
        if (*has_offset == 1){
            auto offset_raw = r.u32();
            if (!offset_raw) return std::nullopt;
            offset = *offset_raw;
            if (replay_path_str.length() + client_id.length() + topic.length() + prefix.length() + 21 != *payload_len) return std::nullopt;
        }
        else {
            if (replay_path_str.length() + client_id.length() + topic.length() + prefix.length() + 17 != *payload_len) return std::nullopt;
        }
        return SUBSCRIBE{.reply_path = replay_path_str,
            .client_id=client_id,
            .topic=topic,.prefix=prefix,
            .has_offset=*has_offset,
            .offset=offset
        };
    }
};

export struct COMMIT{
    static constexpr std::uint8_t type = static_cast<std::uint8_t>(TYPE::COMMIT);
    std::string reply_path; // always empty
    std::string client_id;
    std::uint32_t next_offset;

    bool operator==(const COMMIT&) const = default;

    auto serialize() const -> std::vector<std::byte>{
        auto w = Writer{};
        auto payload_len = static_cast<std::uint32_t>(reply_path.length() + client_id.length() + 3 * 4);

        w.u8(type);
        w.u32(payload_len);
        w.str(reply_path);
        w.str(client_id);
        w.u32(next_offset);        
        return w.buf;
    }

    static auto deserialize(std::span<const std::byte> frame) -> std::optional<COMMIT>{
        auto r = Reader{frame};
        auto type = r.u8();
        if (!type) return std::nullopt;
        auto payload_len = r.u32();
        if (!payload_len) return std::nullopt;
        if (*payload_len + 5 != frame.size()) return std::nullopt;
        auto reply_path_len = r.u32();
        if (!reply_path_len) return std::nullopt;
        if (*reply_path_len != 0) return std::nullopt;
        auto client_id_len = r.u32();
        if (!client_id_len) return std::nullopt;
        auto client_id_raw = r.n(*client_id_len);
        if (!client_id_raw) return std::nullopt;
        auto client_id = span2str(*client_id_raw);
        auto next_offset_raw = r.u32();
        if (!next_offset_raw) return std::nullopt;
        if(client_id.length() + 12  != *payload_len) return std::nullopt;
        return COMMIT{.reply_path="",.client_id=client_id,.next_offset=*next_offset_raw};
    }
};

export struct DISCONNECT{
    static constexpr std::uint8_t type = static_cast<std::uint8_t>(TYPE::DISCONNECT);
    std::string reply_path; // always empty
    std::string client_id;

    bool operator==(const DISCONNECT&) const = default;

    auto serialize() const -> std::vector<std::byte>{
        auto w = Writer{};
        auto payload_len = static_cast<std::uint32_t>(reply_path.length() + client_id.length() + 2 * 4);
        w.u8(type);
        w.u32(payload_len);
        w.str(reply_path);
        w.str(client_id);
        return w.buf;
    }
    
    static auto deserialize(std::span<const std::byte> frame) -> std::optional<DISCONNECT>{
        auto r = Reader{frame};
        auto type = r.u8();
        if (!type) return std::nullopt;
        auto payload_len = r.u32();
        if (!payload_len) return std::nullopt;
        if (*payload_len + 5 != frame.size()) return std::nullopt;
        auto reply_path_len = r.u32();
        if (!reply_path_len) return std::nullopt;
        if (*reply_path_len != 0) return std::nullopt;
        auto client_id_len = r.u32();
        if (!client_id_len) return std::nullopt;
        auto client_id = r.n(*client_id_len);
        if (!client_id) return std::nullopt;
        auto cid = span2str(*client_id);
        if (cid.length() + 8 != *payload_len) return std::nullopt;
        return DISCONNECT{.reply_path = "",.client_id = cid};
    }
};

export struct INFO{
    static constexpr std::uint8_t type = static_cast<std::uint8_t>(TYPE::INFO);
    std::string reply_path;
    std::string client_id;

    bool operator==(const INFO&) const = default;

    auto serialize() const -> std::vector<std::byte>{
        auto w = Writer{};
        auto payload_len = static_cast<std::uint32_t>(reply_path.length() + client_id.length() + 2 * 4);
        w.u8(type);
        w.u32(payload_len);
        w.str(reply_path);
        w.str(client_id);
        return w.buf;
    }

    static auto deserialize(std::span<const std::byte> frame) -> std::optional<INFO>{
        auto r = Reader{frame};
        auto type = r.u8();
        if (!type) return std::nullopt;
        auto payload_len = r.u32();
        if (!payload_len) return std::nullopt;
        if (*payload_len + 5 != frame.size()) return std::nullopt;
        auto reply_path_len = r.u32();
        if (!reply_path_len) return std::nullopt;
        auto reply_path = r.n(*reply_path_len);
        if (!reply_path) return std::nullopt;
        auto client_id_len = r.u32();
        if(!client_id_len) return std::nullopt;
        auto str = r.n(*client_id_len);
        if (!str) return  std::nullopt;
        auto rp = span2str(*reply_path);
        auto cid = span2str(*str);
        if (cid.length() + rp.length() + 8 != payload_len) return std::nullopt;
        return INFO{.reply_path = rp, .client_id = cid};
    }
};

export struct RESPONSE{
    static constexpr std::uint8_t type = static_cast<std::uint8_t>(TYPE::RESPONSE);
    std::uint8_t request_type;
    std::uint8_t status;
    std::string text;

    bool operator==(const RESPONSE&) const = default;

    auto serialize() const -> std::vector<std::byte>{
        auto w = Writer{};
        auto payload_len = static_cast<std::uint32_t>(text.length() +  4 + 2);
        w.u8(type);
        w.u32(payload_len);
        w.u8(request_type);
        w.u8(status);
        w.str(text);
        return w.buf;
    }

    static auto deserialize(std::span<const std::byte> frame) -> std::optional<RESPONSE>{
        auto r = Reader{frame};
        auto type = r.u8();
        if (!type) return std::nullopt;
        auto payload_len = r.u32();
        if (!payload_len) return std::nullopt;
        if (*payload_len + 5 != frame.size()) return std::nullopt;
        auto reques_t = r.u8();
        if (!reques_t) return std::nullopt;
        auto status = r.u8();
        if (!status) return  std::nullopt;
        auto text_len = r.u32();
        if(!text_len) return std::nullopt;
        auto str = r.n(*text_len);
        if (!str) return  std::nullopt;
        auto text = span2str(*str);
        if (text.length() + 6 != *payload_len) return std::nullopt;
        return RESPONSE{.request_type = *reques_t, .status = *status ,.text = text};
    }
    
};

