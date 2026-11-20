module;
#include <atomic>
#include <cerrno>
#include <signal.h>

export module sigint_handler;
import std;

std::atomic_bool  stop_requested{false};
static_assert(std::atomic<bool>::is_always_lock_free);

void handle_interrupt(int) noexcept {
	stop_requested.store(true);
}

export bool sigint_stop_requested() noexcept {
	return stop_requested.load();
}

export auto define_sigint_behavior() -> std::expected<void, std::error_code>{
	struct sigaction action{};
	action.sa_handler = handle_interrupt;
	sigemptyset(&action.sa_mask);
	action.sa_flags = 0;

	for (int signal : {SIGINT, SIGTERM}) {
		if (sigaction(signal, &action, nullptr) == -1) {
			return std::unexpected(std::error_code{errno, std::generic_category()});
		}
	}
	return {};
}

export auto ignore_sigpipe() -> std::expected<void, std::error_code>
{
   	struct sigaction action{};
	action.sa_handler = SIG_IGN;
	sigemptyset(&action.sa_mask);
	action.sa_flags = 0;

	if (sigaction(SIGPIPE, &action, nullptr) == -1) {
		auto error = std::error_code{
			errno, std::generic_category()
		};
		return std::unexpected(error);
	}
	return {};
}
