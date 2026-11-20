module;
export module protocol;

import std;
export import :type;


export using Frame = std::variant<MSG,SHUTDOWN,
                CREATE,LIST,PRODUCE_OPEN,
                PRODUCE,SUBSCRIBE,COMMIT,
                DISCONNECT,INFO,RESPONSE>;

using Decoder = std::function<std::optional<Frame>(std::span<std::byte>)>;

std::unordered_map<std::uint8_t, Decoder> decoders = {
    {MSG::type, MSG::deserialize},
    {SHUTDOWN::type, SHUTDOWN::deserialize},
    {CREATE::type, CREATE::deserialize},
    {LIST::type, LIST::deserialize},
    {PRODUCE_OPEN::type, PRODUCE_OPEN::deserialize},
    {PRODUCE::type, PRODUCE::deserialize},
    {SUBSCRIBE::type, SUBSCRIBE::deserialize},
    {COMMIT::type, COMMIT::deserialize},
    {DISCONNECT::type, DISCONNECT::deserialize},
    {INFO::type, INFO::deserialize},
    {RESPONSE::type, RESPONSE::deserialize},
};

std::optional<std::uint8_t> get_type(const std::span<std::byte> data){
    if (data.size() < 1) return std::nullopt;
    std::uint8_t type = 0;
    type |= std::uint8_t(data[0]);
    return type;
}

export std::optional<Frame> frame_dispatcher(const std::span<std::byte> raw_command){
    auto type = get_type(raw_command);
    if (!type.has_value())
        return std::nullopt;
    if (!decoders.contains(type.value()))
        return std::nullopt;
    auto decoder = decoders[type.value()];
    auto result = decoder(raw_command);
    return result;
}


