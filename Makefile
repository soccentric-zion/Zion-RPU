# Zion-RPU - developer entry points. The portable library and the host simulator build anywhere;
# the Cortex-R5F image needs the AMD BSP (see doc/bringup-kv260.md).
.DEFAULT_GOAL := all
JOBS ?= $(shell nproc)
BUILD ?= build
COMPOSE := docker compose -f docker/compose.yaml
CMAKE_FLAGS ?=
GEN_DIR ?= $(BUILD)/generated
FLATCC_INC ?= $(BUILD)/_deps/flatcc-src/include

.PHONY: help build test sanitize coverage lint format format-check cppcheck schema-sync ipc-sync \
        arm-lib r5-syntax r5 sim clean docker-image docker-build docker-test docker-r5-check docker-shell \
        _host-build

help: ## show this help
	@grep -E '^[a-z0-9-]+:.*##' $(MAKEFILE_LIST) | sed -E 's/:.*## /\t/' | column -t -s "$$(printf '\t')"

# Internal: native host build used inside the container and by the host-only targets.
_host-build:
	cmake -S . -B $(BUILD) $(CMAKE_FLAGS)
	cmake --build $(BUILD) -j$(JOBS)

test: _host-build ## unit tests
	ctest --test-dir $(BUILD) --output-on-failure

sim: _host-build ## run the simulator against a zion-apud sim transport (see README)
	./$(BUILD)/app/host/zion-rpu-sim --help || true

sanitize: ## tests under AddressSanitizer + UBSan
	cmake -S . -B build-asan -DZION_RPU_SANITIZE=ON $(CMAKE_FLAGS)
	cmake --build build-asan -j$(JOBS)
	ctest --test-dir build-asan --output-on-failure

coverage: ## gcov coverage with an enforced line threshold (80 %)
	cmake -S . -B build-cov -DZION_RPU_COVERAGE=ON $(CMAKE_FLAGS)
	cmake --build build-cov -j$(JOBS)
	ctest --test-dir build-cov
	gcovr -r . --object-directory build-cov --filter 'lib/src/' --exclude-throw-branches \
	      --html-details build-cov/coverage.html --print-summary --fail-under-line 80

lint: format-check cppcheck ## static checks

format: ## apply clang-format
	find lib app test -type f \( -name '*.c' -o -name '*.h' \) -not -path '*/stubs/*' -print0 | xargs -0 clang-format -i

format-check: ## fail if clang-format would change anything
	find lib app test -type f \( -name '*.c' -o -name '*.h' \) -not -path '*/stubs/*' -print0 | xargs -0 clang-format --dry-run -Werror

cppcheck: ## cppcheck on the library, simulator and R5 port
	cppcheck --enable=warning,style,performance,portability --inline-suppr \
	  --suppress=missingIncludeSystem --suppress=unusedFunction --suppress=useStlAlgorithm \
	  --suppress=constParameterCallback --suppress=internalAstError:lib/src/zl_codec.c --error-exitcode=1 -q \
	  -I lib/include -I app/xilinx_r5/include -I app/xilinx_r5/stubs lib/src app/host app/xilinx_r5/src

schema-sync: ## verify schema/zion_link.fbs matches Zion-APU's copy
	./scripts/check-schema-sync.sh ../Zion-APU/schema/zion_link.fbs

ipc-sync: ## verify lib/include/zion/rpu/zp_proto.h matches Zion-APU's copy
	./scripts/check-ipc-sync.sh ../Zion-APU/lib/include/zion/apu/zp_proto.h

arm-lib: _host-build ## cross-compile lib/ for Cortex-R5F (-Werror) and print object sizes
	./scripts/check-arm-lib.sh $(GEN_DIR) $(FLATCC_INC)

r5-syntax: _host-build ## syntax-check the R5 port with arm-none-eabi-gcc against the stub headers
	./scripts/check-r5-syntax.sh $(GEN_DIR) $(FLATCC_INC)

r5: ## build zion-link-rpu.elf (needs BSP_DIR and GLUE_DIR, see doc/bringup-kv260.md)
	cmake -S . -B build-r5 -DCMAKE_TOOLCHAIN_FILE=cmake/toolchain-cortexr5.cmake -DZION_RPU_BUILD_HOST=OFF \
	  -DZION_RPU_BUILD_TESTS=OFF -DZION_RPU_BUILD_XILINX=ON -DZION_RPU_BSP_DIR=$(BSP_DIR) \
	  -DZION_RPU_PLATFORM_GLUE_DIR=$(GLUE_DIR) -DZION_RPU_FLATCC_RT_DIR=$(FLATCC_RT_DIR) \
	  -DFLATCC_EXECUTABLE=$(shell command -v flatcc) -DFLATCC_INCLUDE_DIR=$(FLATCC_INC) \
	  -DFLATCC_RT_LIB=$(FLATCC_RT_DIR)/libflatccrt.a
	cmake --build build-r5 -j$(JOBS)

clean: ## remove build directories
	rm -rf build build-asan build-cov build-r5

docker-image: ## build the dev container
	$(COMPOSE) build

docker-build: docker-image ## build inside the container (default)
	$(COMPOSE) run --rm host make _host-build

docker-test: docker-image ## sanitizer tests inside the container
	$(COMPOSE) run --rm host make sanitize

docker-r5-check: docker-image ## ARM cross-compile + port syntax check inside the container
	$(COMPOSE) run --rm host sh -c 'make arm-lib r5-syntax'

docker-shell: docker-image ## shell in the dev container
	$(COMPOSE) run --rm host bash

# Default target: Docker build
all: docker-build ## build the library, host simulator (zion-rpu-sim) and unit tests

build: docker-build ## alias: standard fleet build target (= docker-build)

# Host prerequisites. Never uses sudo: Docker must already be installed and
# the current user must be in the docker group. Everything else (buildx,
# emulation, toolchains) is fetched through Docker into $$HOME.
.PHONY: setup docker-install
setup: docker-install ## Prepare host: Docker access, buildx, emulation (no sudo)
	@docker buildx version >/dev/null 2>&1 || { \
		echo "Installing docker buildx plugin into $$HOME/.docker/cli-plugins..."; \
		mkdir -p "$$HOME/.docker/cli-plugins" && \
		c=$$(docker create docker/buildx-bin /buildx) && \
		docker cp "$$c:/buildx" "$$HOME/.docker/cli-plugins/docker-buildx" && \
		docker rm "$$c" >/dev/null; }
	@docker compose version >/dev/null 2>&1 || { \
		echo "Installing docker compose plugin into $$HOME/.docker/cli-plugins..."; \
		mkdir -p "$$HOME/.docker/cli-plugins" && \
		c=$$(docker create docker/compose-bin /docker-compose) && \
		docker cp "$$c:/docker-compose" "$$HOME/.docker/cli-plugins/docker-compose" && \
		docker rm "$$c" >/dev/null; }
	@echo "Host is ready."

docker-install: ## Verify Docker is installed and usable without sudo
	@command -v docker >/dev/null 2>&1 || { echo "ERROR: Docker is not installed. Ask an admin to install it and add $$(id -un) to the docker group."; exit 1; }
	@docker info >/dev/null 2>&1 || { echo "ERROR: cannot reach the Docker daemon as $$(id -un). Add this user to the docker group."; exit 1; }

docker-lint: docker-image ## static checks inside the container
	$(COMPOSE) run --rm host make lint

# Standard fleet target: run the same stages as .basecamp.yml locally.
.PHONY: ci
ci: ## Run the Basecamp pipeline stages locally (setup, build, test, lint)
	@./bootstrap.sh
