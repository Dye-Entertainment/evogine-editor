.PHONY: setup setup-web build-evogen configure-linux build-linux run-linux configure-web build-web serve-web deploy-web

CONFIGURATION ?= Debug
EVOGINE_DIR ?= $(CURDIR)/evogine
BUILD_DIR ?= build-linux
TOOLCHAIN ?= $(EVOGINE_DIR)/src/platform/linux/toolchain/clang-toolchain.cmake
WEB_BUILD_DIR ?= build-web
WEB_CONFIGURATION ?= Release
WEB_TOOLCHAIN ?= $(EVOGINE_DIR)/src/platform/emscripten/toolchain/emscripten.cmake
# The engine submodules the web build (and evogen) need; avoids cloning every engine dependency
WEB_ENGINE_SUBMODULES ?= thirdparty/imgui thirdparty/sdl thirdparty/nlohmannjson thirdparty/stb thirdparty/fastgltf thirdparty/simdjson thirdparty/basis_universal

setup:
	git submodule update --init --recursive
	$(MAKE) build-evogen

setup-web:
	git submodule update --init evogine
	cd $(EVOGINE_DIR) && git submodule update --init --depth 1 $(WEB_ENGINE_SUBMODULES)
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

# Browser build (Emscripten); the output in $(WEB_BUILD_DIR)/index.* is a static site
configure-web:
	cmake -S . -G Ninja -DCMAKE_BUILD_TYPE=$(WEB_CONFIGURATION) -DEVOGINE_DIR=$(EVOGINE_DIR) --toolchain=$(WEB_TOOLCHAIN) -B $(WEB_BUILD_DIR)

build-web:
	cmake --build $(WEB_BUILD_DIR)

serve-web:
	python3 -m http.server 8000 --directory $(WEB_BUILD_DIR)

# Builds and publishes $(WEB_BUILD_DIR) to the gh-pages branch
deploy-web: build-web
	web/deploy.sh $(WEB_BUILD_DIR)
