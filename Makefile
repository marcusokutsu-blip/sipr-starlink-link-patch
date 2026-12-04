CXX ?= g++
CXXFLAGS ?= -std=c++17 -Wall -Wextra -O2 -Iinclude
LDFLAGS ?= -lm
BIN := build/sipr_link_demo

.PHONY: test demo clean

test demo: $(BIN)
	$(BIN)

$(BIN): src/sipr_link_patch.cpp src/demo_main.cpp include/sipr_link_patch.h
	mkdir -p build
	$(CXX) $(CXXFLAGS) -o $(BIN) src/sipr_link_patch.cpp src/demo_main.cpp $(LDFLAGS)

clean:
	rm -rf build
