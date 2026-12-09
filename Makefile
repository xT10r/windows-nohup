# Compatibility entry points; CMake owns compilation and dependency tracking.
VERSION ?= dev
BUILD_DIR ?= build
CMAKE ?= cmake
CTEST ?= ctest
DOCKER_IMAGE ?= winnohup-builder
.PHONY: all debug release test test-unit test-integration package clean distclean docker-image docker-build docker-shell ci-local
all: release
release:
	$(CMAKE) -S . -B $(BUILD_DIR) -DCMAKE_BUILD_TYPE=Release -DWINNOHUP_VERSION=$(VERSION)
	$(CMAKE) --build $(BUILD_DIR) --config Release --parallel
debug:
	$(CMAKE) -S . -B $(BUILD_DIR)-debug -DCMAKE_BUILD_TYPE=Debug -DWINNOHUP_VERSION=$(VERSION)
	$(CMAKE) --build $(BUILD_DIR)-debug --config Debug --parallel
test: release
	$(CTEST) --test-dir $(BUILD_DIR) -C Release --output-on-failure
test-unit: release
	$(CTEST) --test-dir $(BUILD_DIR) -C Release --output-on-failure -R '^unit$$'
test-integration: release
	$(CTEST) --test-dir $(BUILD_DIR) -C Release --output-on-failure -R '^process[.]'
package: release
	cd $(BUILD_DIR) && cpack -C Release -B ../dist
clean:
	$(CMAKE) --build $(BUILD_DIR) --target clean
distclean: clean
docker-image:
	docker build --pull -t $(DOCKER_IMAGE) .
docker-build: docker-image
	docker run --rm -v "$(CURDIR):/workspace" -w /workspace $(DOCKER_IMAGE) sh -c 'cmake -S . -B build-cross -G Ninja -DCMAKE_TOOLCHAIN_FILE=cmake/mingw-x86_64.cmake -DCMAKE_BUILD_TYPE=Release -DWINNOHUP_VERSION=$(VERSION) && cmake --build build-cross && cd build-cross && cpack -B ../dist'
docker-shell: docker-image
	docker run --rm -it -v "$(CURDIR):/workspace" -w /workspace $(DOCKER_IMAGE) /bin/bash
ci-local: test
