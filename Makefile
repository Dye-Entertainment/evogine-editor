.PHONY: setup build-evogen configure-linux build-linux run-linux

CONFIGURATION ?= Debug
EVOGINE_DIR ?= $(CURDIR)/evogine
BUILD_DIR ?= build-linux
TOOLCHAIN ?= $(EVOGINE_DIR)/src/platform/linux/toolchain/clang-toolchain.cmake

setup:
	git submodule update --init --recursive
	$(MAKE) build-evogen

build-evogen:
	cmake -S $(EVOGINE_DIR)/tools/evogen -G Ninja -DCMAKE_BUILD_TYPE=$(CONFIGURATION) --toolchain=$(TOOLCHAIN) -B build-evogen
	cmake --build build-evogen

configure-linux:
	cmake -S . -G Ninja -DCMAKE_BUILD_TYPE=$(CONFIGURATION) -DEVOGINE_DIR=$(EVOGINE_DIR) --toolchain=$(TOOLCHAIN) -B $(BUILD_DIR)

build-linux:
	cmake --build $(BUILD_DIR) --config $(CONFIGURATION)

run-linux:
	./$(BUILD_DIR)/$(CONFIGURATION)/evogine-editor $(ARGS)
