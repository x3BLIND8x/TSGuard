BUILD_DIR ?= build
CMAKE ?= cmake

.PHONY: all sdk configure build test

all: build

sdk:
	./scripts/bootstrap-sdk.sh

configure:
	$(CMAKE) -S . -B "$(BUILD_DIR)" -DCMAKE_BUILD_TYPE=Release

build: configure
	$(CMAKE) --build "$(BUILD_DIR)" --config Release

test:
	$(CMAKE) -E make_directory "$(BUILD_DIR)/tests"
	$(CC) -std=c11 -Wall -Wextra -Wpedantic -I third_party/ts3client-pluginsdk/include tests/tsguard.c -pthread -o "$(BUILD_DIR)/tests/tsguard"
	"$(BUILD_DIR)/tests/tsguard"
