# C++23 is what CMakeLists.txt asks for; the subject wants the standard in CXXFLAGS.
STD        := -std=c++23
SANITIZERS := -fsanitize=address,undefined
CXXFLAGS   := $(STD) $(SANITIZERS)
# ThreadSanitizer cannot be combined with ASan, so `make tsan` uses its own build dir.
# No UBSan here: with GCC its runtime makes TSan report a false data race,
# and `make test` already runs UBSan.
TSAN_FLAGS := $(STD) -fsanitize=thread -O1
BUILD_TYPE := Debug

# The compiler is picked from the OS, so every rule uses the same one
# and the CMake cache in build/ never gets mixed:
#   macOS -> Homebrew LLVM clang (Apple clang has no `import std`)
#   Linux -> GCC
GCC_CXX ?= g++

ifeq ($(shell uname -s),Darwin)
    BREW_PREFIX := $(shell brew --prefix 2>/dev/null)
    # LLVM may live in a different Homebrew than the `brew` on PATH
    # (e.g. ~/.brew for tools, /opt/homebrew for llvm), so check them all.
    LLVM_PREFIXES := $(BREW_PREFIX) /opt/homebrew /usr/local
    LLVM ?= $(firstword $(wildcard $(foreach p,$(LLVM_PREFIXES),$(p)/opt/llvm/bin/clang++ $(p)/opt/llvm@22/bin/clang++ $(p)/opt/llvm@21/bin/clang++)))
    LLVM := $(patsubst %/bin/clang++,%,$(LLVM))
    ifeq ($(LLVM),)
        $(warning Homebrew LLVM not found: run `brew install llvm` or pass LLVM=/path/to/llvm)
    endif
    COMPILER_FLAGS = -DCMAKE_CXX_COMPILER=$(LLVM)/bin/clang++ \
        -DCMAKE_CXX_STDLIB_MODULES_JSON=$(LLVM)/lib/c++/libc++.modules.json \
        -DCMAKE_OSX_SYSROOT="$(shell xcrun --sdk macosx --show-sdk-path)" \
        -DCMAKE_EXE_LINKER_FLAGS="-L$(LLVM)/lib/c++ -Wl,-rpath,$(LLVM)/lib/c++"
else
    COMPILER_FLAGS = -DCMAKE_CXX_COMPILER=$(GCC_CXX)
endif

TESTS := testserv testhashmap testfifo test_frame test_frame_dispatcher \
    test_topic_registry test_subscriber_sender test_delivery test_logger \
    test_command_handler test_sender_owner test_topic_unsubscribe \
    test_ipc_paths test_request_sender test_lock_file test_client_args \
    test_reply_fifo


all: build/build.ninja
	cmake --build build --target server client
	cp build/server build/client .

server client: build/build.ninja
	cmake --build build --target $@
	cp build/$@ .


FLAGS_build      = $(CXXFLAGS)
FLAGS_build-tsan = $(TSAN_FLAGS)
CONFIG_OF        = $(BUILD_TYPE) $(FLAGS_$(1)) $(COMPILER_FLAGS)

build/flags build-tsan/flags: FORCE
	@mkdir -p $(@D)
	@echo '$(call CONFIG_OF,$(@D))' | cmp -s - $@ \
	    || echo '$(call CONFIG_OF,$(@D))' > $@

build/build.ninja build-tsan/build.ninja: %/build.ninja: %/flags CMakeLists.txt Makefile
	cmake -S . -B $* -G Ninja \
	    -DCMAKE_BUILD_TYPE=$(BUILD_TYPE) \
	    -DCMAKE_CXX_FLAGS="$(FLAGS_$*)" \
	    $(COMPILER_FLAGS)

# --- tests ---

test: build/build.ninja
	cmake --build build --target $(TESTS)
	ctest --test-dir build --output-on-failure --no-tests=error

tsan: build-tsan/build.ninja
	cmake --build build-tsan --target $(TESTS)
	ctest --test-dir build-tsan --output-on-failure --no-tests=error

TEST_NAME_server       := testserv
TEST_NAME_hashmap      := testhashmap
TEST_NAME_fifo         := testfifo
TEST_NAME_frame-parser := test_frame

test-%: build/build.ninja
	cmake --build build --target $(or $(TEST_NAME_$*),test_$(subst -,_,$*))
	./build/$(or $(TEST_NAME_$*),test_$(subst -,_,$*))


clean:
	rm -rf build build-tsan server client

fclean: clean

re:
	$(MAKE) clean
	$(MAKE) all

FORCE:

.PHONY: all server client test tsan clean fclean re FORCE
