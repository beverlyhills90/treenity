module;
#include <cerrno>
#include <poll.h>
export module reply_fifo;
import std;
import fifo;


constexpr std::chrono::milliseconds poll_slice{50};
constexpr std::chrono::milliseconds no_writer_slice{1};


export class ReplyFifo {
    private:
    	std::string created_path;
    	Fifo fifo{Permissons{.read = true, .owner = true}};
    	int fd = -1;
        bool seen_bytes = false;
    	std::vector<std::byte> pending;

        std::optional<std::size_t> complete_frame_size() const {
             if (pending.size() < 5) return std::nullopt;
             std::uint32_t len = 0;
             for (std::size_t i = 0; i < 4; ++i)
                 len |= std::to_integer<std::uint32_t>(pending[1 + i]) << (8 * i);
             const std::size_t total = 5 + std::size_t{len};
             if (pending.size() < total) return std::nullopt;
             return total;
         }
    public:
    	ReplyFifo() = default;
    	ReplyFifo(const ReplyFifo&) = delete;
    	ReplyFifo& operator=(const ReplyFifo&) = delete;
    
    	std::expected<void, std::error_code> open(const std::string& path){
            if (auto  created = fifo.create_channel(path);!created) {
                return std::unexpected(created.error());
            }
            auto opened = fifo.open_channel(path,true);
            if(!opened){
                return std::unexpected(opened.error());
            }
            fd = opened.value();
            created_path = path;
            return {};
    
    	}
    
    	const std::string& path() const{
    		return created_path;
    	}
    
    	std::expected<std::vector<std::byte>, std::error_code> read_frame(std::chrono::milliseconds timeout){
    		std::array<std::byte,4096> buf{};
    		auto deadline = std::chrono::steady_clock::now() + timeout;
    
    		struct pollfd fds{
                .fd = fd,
                .events = POLLIN,
                .revents = 0,
            };
    
            while (true) {
               	if (auto n = complete_frame_size();n.has_value()){
                    const auto frame_end = pending.begin() + static_cast<std::ptrdiff_t>(n.value());
                    std::vector<std::byte> sliced(pending.begin(), frame_end);
                    pending.erase(pending.begin(), frame_end);
                    return sliced;
                }
                auto time_left = deadline - std::chrono::steady_clock::now();
                if(time_left.count() <= 0) return std::unexpected(std::make_error_code(std::errc::timed_out));
                const auto time2wait = std::min(std::chrono::ceil<std::chrono::milliseconds>(time_left), poll_slice);
                auto read = fifo.read_from_channel(buf);
                if(!read) {
                    const auto e = read.error();
                        if (e == std::errc::resource_unavailable_try_again || e == std::errc::interrupted) {
                            if (poll(&fds, 1, static_cast<int>(time2wait.count())) == -1 && errno != EINTR)
                                return std::unexpected(std::error_code(errno, std::generic_category()));
                            continue;
                        }
                        else {
                            return std::unexpected(e);
                        }
                }
                if(read.value() > 0){
                    seen_bytes = true;
                    pending.insert(pending.end(),buf.begin(), buf.begin() + static_cast<std::ptrdiff_t>(read.value()));
                }
                else{
                    if (!pending.empty() || seen_bytes)
                        return std::unexpected(std::make_error_code(std::errc::connection_reset));
                    else std::this_thread::sleep_for(std::min(time2wait, no_writer_slice));
                }
            }
    	}
        auto expect_new_writer() -> void { seen_bytes = false; }
    
    	~ReplyFifo() = default;
};
