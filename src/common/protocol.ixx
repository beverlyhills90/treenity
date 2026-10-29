export module protocol;

import std;

export enum class TYPE {
    MESSAGE=1,SHUTDOWN=8,
};

auto span2str(std::span<const std::byte> buf){
    return std::string(reinterpret_cast<const char*>(buf.data()),buf.size());
}

export struct Writer{
    std::vector<std::byte> buf;

    void u8(std::uint8_t type){
        buf.push_back(std::byte(type));
    }
    
    void u32(std::uint32_t len){
        for (int i = 0;i < 4;++i){
            buf.push_back(std::byte(len >> (i*8)));
        }
    }
    
    void str(std::string_view msg){
        auto s = static_cast<std::uint32_t>(msg.length());
        u32(s);
        for (std::size_t i = 0;i < msg.length();++i){
            buf.push_back(std::byte(msg[i]));
        }
    }
};

export struct Reader{
    std::span<const std::byte> data;
    std::size_t pos = 0;
    std::optional<std::uint8_t> u8(){
        if (data.size() - pos < 1) return std::nullopt;
        std::uint8_t v = 0;
        v |= std::uint8_t(data[pos++]);
        return v;
    }
    std::optional<std::uint32_t> u32(){
        if(data.size() - pos < 4) return std::nullopt;
        std::uint32_t v = 0;
        for (int i = 0; i < 4; ++i){
            v |= std::uint32_t(data[pos + i]) << (8 * i);
        }
        pos += 4;
        return v;
    }

    std::optional<std::span<const std::byte>> n(std::uint32_t len){
        if (data.size() - pos < len) return std::nullopt;
        auto subs =  data.subspan(pos,len);
        pos += len;
        return subs;
    }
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

    static auto deserialize(std::span<const std::byte> buf) -> std::optional<MSG> {
        auto r = Reader{buf};
        // buf is a whole frame. The resolver has already read `type` and picked
        auto type = r.u8();
        if (!type) return std::nullopt;
        auto payload_len = r.u32();
        if (!payload_len) return std::nullopt;
        if (*payload_len > 1036) return std::nullopt;
        if (*payload_len + 5 != buf.size()) return std::nullopt;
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

    static auto deserialize(std::span<const std::byte> buf) -> std::optional<SHUTDOWN>{
        auto r = Reader{buf};
        auto type = r.u8();
        if (!type) return std::nullopt;
        auto payload_len = r.u32();
        if (!payload_len) return std::nullopt;
        if (*payload_len != 0) return std::nullopt;
        return SHUTDOWN{};
    }
};