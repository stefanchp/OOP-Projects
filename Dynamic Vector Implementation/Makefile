# Build and test the dynamic vector.
#   make test   builds tests.cpp with AddressSanitizer + UBSan and runs it
#   make demo   builds the small demo in main.cpp
#   make        both
# Works with g++ and clang++: make test CXX=g++

CXX ?= c++
CXXFLAGS ?= -std=c++20 -O1 -g -fno-omit-frame-pointer \
            -Wall -Wextra -Wpedantic -Wconversion -Wsign-conversion -Wshadow -Werror
SANITIZE ?= -fsanitize=address,undefined

.PHONY: all test demo clean

all: tests demo

tests: tests.cpp vector.h
	$(CXX) $(CXXFLAGS) $(SANITIZE) tests.cpp -o tests

demo: main.cpp vector.h
	$(CXX) $(CXXFLAGS) main.cpp -o demo

test: tests
	ASAN_OPTIONS=alloc_dealloc_mismatch=1 ./tests

clean:
	rm -f tests demo
	rm -rf tests.dSYM demo.dSYM
