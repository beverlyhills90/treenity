CXXFLAGS   := -fsanitize=address,undefined
BUILD_TYPE := Debug

# make     -> GCC
# make mac -> Homebrew LLVM clang
GCC_CXX ?= g++
LLVM    ?= /opt/homebrew/opt/llvm

ifneq ($(filter mac,$(MAKECMDGOALS)),)
    COMPILER_FLAGS = -DCMAKE_CXX_COMPILER=$(LLVM)/bin/clang++ \
        -DCMAKE_CXX_STDLIB_MODULES_JSON=$(LLVM)/lib/c++/libc++.modules.json
else
    COMPILER_FLAGS = -DCMAKE_CXX_COMPILER=$(GCC_CXX)
endif

all mac: build/build.ninja
	cmake --build build
	mv build/server .
	mv build/client .
	

build/build.ninja: CMakeLists.txt Makefile
	cmake -S . -B build -G Ninja \
    -DCMAKE_BUILD_TYPE=$(BUILD_TYPE) \
    -DCMAKE_CXX_FLAGS="$(CXXFLAGS)" \
    $(COMPILER_FLAGS)

clean:
	rm -rf build

re:
	$(MAKE) fclean
	$(MAKE) all

re-mac:
	$(MAKE) fclean
	$(MAKE) mac

fclean:
	rm -rf build
	rm -rf server
	rm -rf client

test: build/build.ninja
	cmake --build build --target tests
	ctest --test-dir build --output-on-failure --no-tests=error

.PHONY: all mac clean fclean re re-mac test
