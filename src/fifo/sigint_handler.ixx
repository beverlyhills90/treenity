module;
#include <atomic>
#include <cerrno>
#include <signal.h>
import std;

export module sigint_handler;

std::atomic_bool  stop_requested{false};
static_assert(std::atomic<bool>::is_always_lock_free);

void handle_interrupt(int) noexcept {
	stop_requested.store(true);
}

export bool sigint_stop_requested() noexcept {
	return stop_requested.load();
}

export int define_sigint_behavior() {
	struct sigaction action{};
	action.sa_handler = handle_interrupt;
	sigemptyset(&action.sa_mask);
	action.sa_flags = 0;

	if (sigaction(SIGINT, &action, nullptr) == -1) {
		auto error = std::error_code{
			errno, std::generic_category()
		};
		//TODO loger
		std::println(std::cerr, "sigaction: {}", error.message());
		return 0;
	}
	return 1;
}

export auto ignore_sigpipe() -> int
{
   	struct sigaction action{};
	action.sa_handler = SIG_IGN;
	sigemptyset(&action.sa_mask);
	action.sa_flags = 0;
   
	if (sigaction(SIGPIPE, &action, nullptr) == -1) {
		auto error = std::error_code{
			errno, std::generic_category()
		};
        //TODO logger
		std::println(std::cerr, "sigaction(SIGPIPE): {}", error.message());
		return 0;
	}
	return 1;
}
