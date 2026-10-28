export module protocol;

import std;

export enum class TYPE {
    MESSAGE=1,SHUTDOWN=8,
};


export struct MSG{
    static constexpr std::uint8_t type = static_cast<std::uint8_t>(TYPE::MESSAGE);
    std::string payload;
    std::uint32_t len = static_cast<std::uint32_t>(payload.length());
};


export struct SHUTDOWN{
    static constexpr std::uint8_t type = static_cast<std::uint8_t>(TYPE::SHUTDOWN);
    std::uint32_t len = 0;
};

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
        if (data.size() - pos != len) return std::nullopt;
        auto subs =  data.subspan(pos,data.size() - pos);
        pos += len;
        return subs;
    }
    
};


export auto serialize() -> std::vector<std::uint8_t>{
    //auto payload ;

    return std::vector<std::uint8_t>{};
}
