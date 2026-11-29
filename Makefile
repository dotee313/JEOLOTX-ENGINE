CXX ?= g++
CXXFLAGS ?= -std=c++17 -O2 -Wall -Wextra -Wno-unused-parameter
INCLUDES := -Isrc -Isrc/core -Isrc/game -Isrc/world -Isrc/render -Isrc/ui
BUILD := build

.PHONY: all worldgen game smoke test run demo clean help

all: worldgen game smoke

$(BUILD):
	mkdir -p $(BUILD)

$(BUILD)/worldgen: apps/worldgen.cpp $(BUILD) $(wildcard src/*/*.hpp src/*.hpp)
	$(CXX) $(CXXFLAGS) $(INCLUDES) $< -o $@

$(BUILD)/game: apps/game.cpp $(BUILD) $(wildcard src/*/*.hpp src/*.hpp)
	$(CXX) $(CXXFLAGS) $(INCLUDES) $< -o $@

$(BUILD)/smoke: tests/smoke.cpp $(BUILD) $(wildcard src/*/*.hpp src/*.hpp)
	$(CXX) $(CXXFLAGS) $(INCLUDES) $< -o $@

worldgen: $(BUILD)/worldgen
game: $(BUILD)/game
smoke: $(BUILD)/smoke

run: $(BUILD)/worldgen
	./$(BUILD)/worldgen --out build/world.png

play: $(BUILD)/game
	./$(BUILD)/game

demo: $(BUILD)/worldgen
	./$(BUILD)/worldgen --seed 1836 --width 640 --height 320 --provinces 260 --sea 90 \
		--countries 14 --years 5 --out build/demo.png --json build/demo.json

test: $(BUILD)/smoke
	./$(BUILD)/smoke

help:
	@echo "make all | run | demo | play | test | clean"

clean:
	rm -rf $(BUILD)
