# Makefile for winnohup (Windows nohup-like tool)

# ==========
# Общие настройки
# ==========

# Версия и параметры приложения
VERSION  ?= dev
APP_NAME ?= winnohup
OS_NAME  ?= windows
ARCH     ?= amd64

# Компилятор можно переопределить из окружения (например, x86_64-w64-mingw32-gcc)
CC      ?= gcc

# Базовые флаги компиляции (без -O*, чтобы debug/release могли их настраивать)
CFLAGS := -Wall -Wextra -std=c11

# Проброс версии в бинарник
CFLAGS += -DWINNOHUP_VERSION=\"$(VERSION)\"

# Флаги линковки (release добавит оптимизацию по размеру)
LDFLAGS :=

SRC_DIR  := src
BIN_DIR  := bin
TEST_DIR := tests
DIST_DIR := dist

TARGET   := $(BIN_DIR)/winnohup.exe

# Режим отладки: без оптимизаций, с отладочной информацией
debug: CFLAGS += -g -O0
debug: LDFLAGS :=
debug: all

# Релизный режим: оптимизация по размеру + выкидываем все символы
release: CFLAGS += -Os
release: LDFLAGS += -s -Wl,--strip-all
release: all

# Sources
SRCS     := $(SRC_DIR)/winnohup.c $(SRC_DIR)/winnohup_internal.c
OBJS     := $(SRCS:.c=.o)

# Unit
TEST_UNIT_SRC    := $(TEST_DIR)/test_unit.c
TEST_UNIT_BIN    := $(BIN_DIR)/tests_unit.exe

# Локальный-CI с использованием act

ACT ?= act
ACT_WORKFLOW ?= .github/workflows/pipeline.yml
ACT_EVENT ?= push
ACT_GITHUB_TOKEN ?= faketoken

# Проверка наличия act (рабочая для Linux/macOS/MSYS2)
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

# ==========
# Docker-настройки
# ==========

DOCKER_IMAGE ?= winnohup-builder

# PROJECT_DIR:
#   - под Linux/WSL/macOS: нормальный Unix-путь
#   - под Windows (MSYS2/MinGW): конвертим в Windows-путь C:\... для Docker Desktop
ifeq ($(IS_WINDOWS),1)
    PROJECT_DIR := $(shell cygpath -w '$(CURDIR)')
    # Полностью отключаем автоконвертацию аргументов для docker
    export MSYS2_ARG_CONV_EXCL = *
    DOCKER_RUN = docker run --rm -v "$(PROJECT_DIR):/workspace" -w /workspace
else
    PROJECT_DIR := $(CURDIR)
    DOCKER_RUN = docker run --rm -v "$(PROJECT_DIR):/workspace" -w /workspace
endif

.PHONY: all clean distclean dirs debug release \
        docker-build docker-shell docker-image \
        test test-unit test-integration

# ==========
# Локальная сборка
# ==========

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

# Компиляция .c -> .o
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

# ==========  
# Упаковка
# ==========

SAFE_VERSION := $(subst /,-,$(VERSION))
PACKAGE_NAME := $(APP_NAME)-$(SAFE_VERSION)-$(OS_NAME)-$(ARCH).zip

.PHONY: package
package: release
	@echo "Packaging $(TARGET) -> $(DIST_DIR)/$(PACKAGE_NAME)"
	@mkdir -p $(DIST_DIR)
	zip -j "$(DIST_DIR)/$(PACKAGE_NAME)" $(TARGET) LICENSE README.md

# ==========
# Docker: сборка образа и бинарника
# ==========

# Собрать образ winnohup-builder из Dockerfile
.PHONY: docker-image
docker-image:
# Build/update local image used by GitHub Actions (winnohup-builder)
	@echo Building Docker image: $(DOCKER_IMAGE)
	docker build -t $(DOCKER_IMAGE) .

# Собрать winnohup.exe внутри Docker-контейнера
docker-build: docker-image
	@echo Building using Docker image: $(DOCKER_IMAGE)
	$(DOCKER_RUN) $(DOCKER_IMAGE) $(MAKE) distclean all

# Зайти внутрь контейнера для отладки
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

# =======================
# Тесты
# =======================

# Юнит-тесты (minunit + winnohup_internal.c)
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

# =======================
# Интеграционные тесты
# =======================
#   - сначала пробуем pwsh (PowerShell Core),
#   - если нет - классический powershell,
#   - если нет обоих - просто сообщаем и пропускаем тесты.
test-integration: $(TARGET)
	@echo "Running integration tests..."
	@if command -v pwsh >/dev/null 2>&1; then \
	  echo " Using pwsh"; \
	  pwsh -NoLogo -NonInteractive -ExecutionPolicy Bypass \
	    -File $(TEST_DIR)/test_basic.ps1 \
	    -BinPath "$(PROJECT_DIR)/$(TARGET)"; \
	elif command -v powershell >/dev/null 2>&1; then \
	  echo " Using powershell"; \
	  powershell -NoLogo -NonInteractive -ExecutionPolicy Bypass \
	    -File $(TEST_DIR)/test_basic.ps1 \
	    -BinPath "$(PROJECT_DIR)/$(TARGET)"; \
	else \
	  echo " No PowerShell host found (pwsh/powershell); skipping integration tests."; \
	  exit 0; \
	fi

# Запустить все тесты
test: test-unit test-integration
