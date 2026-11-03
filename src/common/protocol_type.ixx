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

