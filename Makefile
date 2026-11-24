BUILD ?= build
BIN := $(BUILD)/ontograph

.PHONY: all build test fixtures conform crash concurrency bench bars web clean

all: build

build:
	cmake -S . -B $(BUILD) -DCMAKE_BUILD_TYPE=Release
	cmake --build $(BUILD) -j4

test: build
	$(BUILD)/ontograph_tests

fixtures: build
	$(BIN) fixtures

conform: build
	$(BIN) conform

crash: build
	$(BIN) crash

concurrency: build
	$(BIN) concurrency

bench: build
	$(BIN) bench

# Runs every bar. Failing bars do not stop the run; read the summary lines.
bars: build
	-$(BIN) fixtures
	-$(BIN) conform
	-$(BIN) crash
	-$(BIN) concurrency
	-$(BIN) bench

web:
	cd web && npx tsc -p .

clean:
	rm -rf $(BUILD) web/dist
