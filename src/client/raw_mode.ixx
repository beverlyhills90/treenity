export module raw_mode;

import std;
import readwrite;

export struct RawRecord { std::string key; std::string value; };

export std::optional<std::uint32_t> read_u32(std::istream& in, std::streamsize& got){
    std::array<char, 4> b{};
    in.read(b.data(), static_cast<std::streamsize>(b.size()));
    got = in.gcount();
    if (got != 4) return std::nullopt;
    return Reader{std::as_bytes(std::span{b})}.u32();
}

export std::optional<std::string> read_exact(std::istream& in,std::uint32_t size){
    std::string out;
    out.resize(size);
    in.read(out.data(), size);
    if (size != in.gcount()) return std::nullopt;
    return out;
}

export std::expected<std::optional<RawRecord>, std::string> read_raw_record(std::istream& in){
    std::streamsize got = 0;
    const auto keysize = read_u32(in, got);
    if(!keysize){
        if (got == 0) return std::nullopt;
        return std::unexpected("stdin ended inside keysize");
    }
    if (*keysize > 1024) return std::unexpected("keysize is bigger than 1024");
    auto key = read_exact(in, *keysize);
    if(!key) return std::unexpected("stdin ended inside key");
    const auto valuesize = read_u32(in, got);
    if(!valuesize) return std::unexpected("stdin ended inside valuesize");
    if (std::uint64_t{*keysize} + *valuesize > 1024) return std::unexpected("keysize + valuesize is bigger than 1024");
    auto value = read_exact(in, *valuesize);
    if(!value) return std::unexpected("stdin ended inside value");
    return RawRecord{.key=*key,.value=*value};
}


export void write_raw_msg(std::ostream& out, std::uint32_t offset,std::string_view key, std::string_view value){
    Writer w;
    w.u32(offset);
    w.str(key);
    w.str(value);
    out.write(reinterpret_cast<const char*>(w.buf.data()),
              static_cast<std::streamsize>(w.buf.size()));
    out.flush();
}