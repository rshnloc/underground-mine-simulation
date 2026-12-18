CXX ?= clang++
CXXFLAGS := -std=c++20 -O2 -Wall -Wextra -Wpedantic -pthread -Iinclude
TARGET := mine_engine

SRCS := src/geology.cpp src/ventilation.cpp src/mining.cpp src/scheduler.cpp src/processing.cpp src/simulation.cpp src/server.cpp src/main.cpp
OBJS := $(SRCS:src/%.cpp=build/%.o)

.PHONY: all clean

all: $(TARGET)

$(TARGET): $(OBJS)
	$(CXX) $(CXXFLAGS) -o $@ $^

build/%.o: src/%.cpp
	@mkdir -p build
	$(CXX) $(CXXFLAGS) -c $< -o $@

clean:
	rm -rf build $(TARGET)
