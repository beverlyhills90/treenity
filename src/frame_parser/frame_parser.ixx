export module frame_parser;

import std;

export inline constexpr std::size_t max_request_frame_size = 8 * 1024;

export class FrameParser {
    using Clock = std::chrono::steady_clock;

    static constexpr std::size_t header_size = 5;
    static constexpr std::chrono::seconds assembly_timeout{5};

    std::vector<std::byte> pending;
    std::size_t consumed = 0;
    Clock::time_point last_read;
    std::optional<Clock::time_point> deadline;

public:
    void append(std::span<const std::byte> bytes, Clock::time_point received_at = Clock::now()){
        if (bytes.empty())
            return;
        if (consumed == pending.size())
            deadline = received_at + assembly_timeout;
        last_read = received_at;
        pending.erase(pending.begin(), pending.begin() + static_cast<std::ptrdiff_t>(consumed));
        consumed = 0;
        pending.insert(pending.end(), bytes.begin(), bytes.end());
    }

    auto pending_deadline() const -> std::optional<Clock::time_point>{
        return deadline;
    }

    // A returned frame is valid until the next append.
    auto next_frame() -> std::expected<std::optional<std::span<std::byte>>, std::errc>{
        const auto remaining = std::span{pending}.subspan(consumed);
        if (remaining.size() < header_size)
            return std::nullopt;

        std::uint32_t payload_size = 0;
        for (std::size_t i = 0; i < sizeof(payload_size); ++i)
            payload_size |= std::to_integer<std::uint32_t>(remaining[1 + i]) << (8 * i);

        if (payload_size > max_request_frame_size - header_size)
            return std::unexpected(std::errc::message_size);
        if (payload_size > remaining.size() - header_size)
            return std::nullopt;

        const auto frame = remaining.first(header_size + static_cast<std::size_t>(payload_size));
        consumed += frame.size();
        if (consumed == pending.size())
            deadline.reset();
        else
            deadline = last_read + assembly_timeout;
        return frame;
    }
};
