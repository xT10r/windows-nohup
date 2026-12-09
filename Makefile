# Makefile for winnohup (Windows nohup-like tool)

# =================================================
# General Settings
# =================================================

# Version and application parameters
VERSION  ?= dev
APP_NAME ?= winnohup
OS_NAME  ?= windows
ARCH     ?= amd64

# Compiler can be overridden from the environment (e.g., x86_64-w64-mingw32-gcc)
CC      ?= gcc

# Basic compilation flags (without -O*, so debug/release can configure them)
CFLAGS := -Wall -Wextra -std=c11

# Passing version to the binary
CFLAGS += -DWINNOHUP_VERSION=\"$(VERSION)\"

# Linking flags (release will add size optimization)
LDFLAGS :=

SRC_DIR  := src
BIN_DIR  := bin
TEST_DIR := tests
DIST_DIR := dist

TARGET   := $(BIN_DIR)/winnohup.exe

# Debug mode: no optimizations, with debug information
debug: CFLAGS += -g -O0
debug: LDFLAGS :=
debug: all

# Release mode: size optimization + strip all symbols
release: CFLAGS += -Os
release: LDFLAGS += -s -Wl,--strip-all
release: all

# Sources
SRCS     := $(SRC_DIR)/winnohup.c $(SRC_DIR)/winnohup_internal.c $(SRC_DIR)/winnohup_process.c
OBJS     := $(SRCS:.c=.o)

# Unit
TEST_UNIT_SRC    := $(TEST_DIR)/test_unit.c
TEST_UNIT_BIN    := $(BIN_DIR)/tests_unit.exe

# Local-CI using act

ACT ?= act
ACT_WORKFLOW ?= .github/workflows/pipeline.yml
ACT_EVENT ?= push
ACT_GITHUB_TOKEN ?= faketoken

# Checking for act availability (works for Linux/macOS/MSYS2)
define check_act
	@if ! command -v $(ACT) >/dev/null 2>&1 ; then \
	    echo "Skipping local CI: '$(ACT)' is not installed."; \
	    echo "Install it from https://github.com/nektos/act"; \
	    exit 0; \
	fi
endef

ifeq ($(OS),Windows_NT)
    IS_WINDOWS := 1
else
    IS_WINDOWS := 0
endif

ifeq ($(IS_WINDOWS),1)
    DEVNULL := NUL
else
    DEVNULL := /dev/null
endif

ifeq ($(ARCH),amd64)
    CC ?= x86_64-w64-mingw32-gcc
else ifeq ($(ARCH),arm64)
    CC ?= aarch64-w64-mingw32-gcc
else
    $(error ARCH=$(ARCH) not supported)
endif

# =================================================
# Docker settings
# =================================================

DOCKER_IMAGE ?= winnohup-builder

# PROJECT_DIR:
#   - under Linux/WSL/macOS: normal Unix path
#   - under Windows (MSYS2/MinGW): convert to a Windows path for Docker Desktop
ifeq ($(IS_WINDOWS),1)
    PROJECT_DIR := $(shell cygpath -w '$(CURDIR)')
    # Completely disable argument auto-conversion for docker
    export MSYS2_ARG_CONV_EXCL = *
    DOCKER_RUN = docker run --rm -v "$(PROJECT_DIR):/workspace" -w /workspace
else
    PROJECT_DIR := $(CURDIR)
    DOCKER_RUN = docker run --rm -v "$(PROJECT_DIR):/workspace" -w /workspace
endif

.PHONY: all clean distclean dirs debug release \
        docker-build docker-shell docker-image \
        test test-unit test-integration

# =================================================
# Local Build
# =================================================

all: clean-objects dirs $(TARGET)

.PHONY: clean-objects
clean-objects:
	@echo "Cleaning object files (*.o)..."
	@rm -f $(SRC_DIR)/*.o 2> $(DEVNULL) || true
	@rm -f $(TEST_DIR)/*.o 2> $(DEVNULL) || true
	@rm -f $(BIN_DIR)/*.o 2> $(DEVNULL) || true

dirs:
	@mkdir -p $(BIN_DIR)

$(TARGET): $(OBJS)
	$(CC) $(CFLAGS) $(OBJS) -o $(TARGET) $(LDFLAGS)

# Compilation .c -> .o
$(SRC_DIR)/%.o: $(SRC_DIR)/%.c
	$(CC) $(CFLAGS) -I$(SRC_DIR) -c $< -o $@

clean:
	@echo Cleaning object files...
	@find $(SRC_DIR) $(TEST_DIR) -name "*.o" -delete 2> $(DEVNULL) || true
	@echo Removing unit-test binary...
	@rm -f $(TEST_UNIT_BIN) 2> $(DEVNULL) || true

distclean: clean
	@echo Removing binary...
	@rm -f $(TARGET) 2> $(DEVNULL) || true

debug: CFLAGS += -g -O0
debug: all

release: CFLAGS += -O2
release: all

# =================================================
# Packaging
# =================================================

SAFE_VERSION := $(subst /,-,$(VERSION))
PACKAGE_NAME := $(APP_NAME)-$(SAFE_VERSION)-$(OS_NAME)-$(ARCH).zip

.PHONY: package
package: release
	@echo "Packaging $(TARGET) -> $(DIST_DIR)/$(PACKAGE_NAME)"
	@mkdir -p $(DIST_DIR)
	zip -j "$(DIST_DIR)/$(PACKAGE_NAME)" $(TARGET) LICENSE README.md

# =================================================
# Docker: building image and binary
# =================================================

# Build winnohup-builder image from Dockerfile
.PHONY: docker-image
docker-image:
# Build/update local image used by GitHub Actions (winnohup-builder)
	@echo Building Docker image: $(DOCKER_IMAGE)
	docker build -t $(DOCKER_IMAGE) .

# Build winnohup.exe inside Docker container
docker-build: docker-image
	@echo Building using Docker image: $(DOCKER_IMAGE)
	$(DOCKER_RUN) $(DOCKER_IMAGE) $(MAKE) distclean all

# Enter container for debugging
docker-shell:
	$(call check_act)
	$(MAKE) docker-image
	@echo Opening interactive shell in Docker image: $(DOCKER_IMAGE)
	$(DOCKER_RUN) -it $(DOCKER_IMAGE) /bin/bash

.PHONY: ci-local
ci-local:
	@if ! command -v $(ACT) >/dev/null 2>&1; then \
		echo "Skipping local CI: '$(ACT)' is not installed."; \
		echo "Install it from https://github.com/nektos/act"; \
	else \
		$(MAKE) docker-image; \
		ACT_PULL=false $(ACT) --pull=false $(ACT_EVENT) \
			-W $(ACT_WORKFLOW) \
			-s GITHUB_TOKEN=$(ACT_GITHUB_TOKEN); \
	fi

# =================================================
# Tests
# =================================================

# Unit tests (minunit + winnohup_internal.c)
$(TEST_UNIT_BIN): $(TEST_UNIT_SRC) $(TEST_DIR)/minunit.h $(SRC_DIR)/winnohup_internal.c $(SRC_DIR)/winnohup_internal.h | dirs
	$(CC) $(CFLAGS) -I$(SRC_DIR) -I$(TEST_DIR) \
		$(SRC_DIR)/winnohup_internal.c $(TEST_UNIT_SRC) \
		-o $(TEST_UNIT_BIN)

test-unit: $(TEST_UNIT_BIN)
ifeq ($(OS),Windows_NT)
	@echo "Running unit tests..."
	./$(TEST_UNIT_BIN)
else
	@echo "Skipping unit test run on non-Windows host (binary is PE/Win32)"
endif

# =================================================
# Integration tests
# =================================================
#   - first try pwsh (PowerShell Core),
#   - if not available - classic powershell,
#   - if neither is available - just report and skip tests.
test-integration: $(TARGET)
	@echo "Running integration tests..."
	@if command -v pwsh >/dev/null 2>&1; then \
		echo " Using pwsh"; \
		pwsh -NoProfile -NoLogo -NonInteractive -ExecutionPolicy Bypass \
			-File $(TEST_DIR)/test_basic.ps1 \
			-BinPath "$(PROJECT_DIR)/$(TARGET)"; \
	elif command -v powershell >/dev/null 2>&1; then \
		echo " Using powershell"; \
		powershell -NoProfile -NoLogo -NonInteractive -ExecutionPolicy Bypass \
			-File $(TEST_DIR)/test_basic.ps1 \
			-BinPath "$(PROJECT_DIR)/$(TARGET)"; \
	else \
	  echo " No PowerShell host found (pwsh/powershell); skipping integration tests."; \
	  exit 0; \
	fi

# Run all tests
test: test-unit test-integration
