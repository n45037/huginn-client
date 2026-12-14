# Huginn Client — the native, TeamSpeak-style desktop client for the Huginn network.
# Copyright (C) 2026 Artemii Fedotov (n45037)
#
# This program is free software: you can redistribute it and/or modify
# it under the terms of the GNU Affero General Public License as published
# by the Free Software Foundation, either version 3 of the License, or
# (at your option) any later version.
#
# This program is distributed in the hope that it will be useful,
# but WITHOUT ANY WARRANTY; without even the implied warranty of
# MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
# GNU Affero General Public License for more details.
#
# You should have received a copy of the GNU Affero General Public License
# along with this program.  If not, see <https://www.gnu.org/licenses/>.

SHELL := /bin/sh

UNAME_S := $(shell uname -s)
ifeq ($(UNAME_S),Darwin)
QT_ARCH ?= macos
else
QT_ARCH ?= gcc_64
endif

QTDIR ?= $(HOME)/.huginn/qt/6.12.1/$(QT_ARCH)
VCPKG_ROOT ?= $(CURDIR)/external/vcpkg
BUILD_DIR ?= build/dev
VOICE_BUILD_DIR ?= build/voice
RELEASE_BUILD_DIR ?= build/release
PACKAGE_VOICE ?= ON
CMAKE ?= cmake
CTEST ?= ctest
SPEC_SOURCE ?= ../protocol/dist/spec-snapshot

CMAKE_FLAGS := -S . -G Ninja \
	-DCMAKE_PREFIX_PATH="$(QTDIR)" \
	-DCMAKE_TOOLCHAIN_FILE="$(VCPKG_ROOT)/scripts/buildsystems/vcpkg.cmake" \
	-DCMAKE_BUILD_TYPE=Debug \
	-DCMAKE_EXPORT_COMPILE_COMMANDS=ON

.PHONY: all configure build dev test ui-test lint tidy check voice-check \
	live-test perf docs-check headers-check package sync-spec spec-check clean

all: build

configure:
	$(CMAKE) $(CMAKE_FLAGS) -DHUGINN_VOICE=OFF -B "$(BUILD_DIR)"

build: configure
	$(CMAKE) --build "$(BUILD_DIR)"

dev: build
	"$(BUILD_DIR)/huginn-client"

test: build
	$(CTEST) --test-dir "$(BUILD_DIR)" --output-on-failure

ui-test: test

lint:
	python3 scripts/check_headers.py
	python3 scripts/check_layers.py
	@if command -v clang-format >/dev/null 2>&1; then \
		clang-format --dry-run --Werror $$(find src tests -type f \( -name '*.cpp' -o -name '*.h' \)); \
	else \
		echo "lint: clang-format is not installed; formatting check skipped"; \
	fi

tidy: configure
	@if command -v clang-tidy >/dev/null 2>&1; then \
		clang-tidy -p "$(BUILD_DIR)" --quiet $$(find src tests -type f -name '*.cpp'); \
	else \
		echo "tidy: clang-tidy is not installed; static analysis skipped"; \
	fi

check: lint test build

voice-check:
	$(CMAKE) $(CMAKE_FLAGS) -DHUGINN_VOICE=ON -B "$(VOICE_BUILD_DIR)"
	$(CMAKE) --build "$(VOICE_BUILD_DIR)"
	$(CTEST) --test-dir "$(VOICE_BUILD_DIR)" --output-on-failure

live-test:
	$(CMAKE) $(CMAKE_FLAGS) -DHUGINN_VOICE=ON -B "$(VOICE_BUILD_DIR)"
	$(CMAKE) --build "$(VOICE_BUILD_DIR)" --target test_live_nest
	./scripts/live_test.sh "$(VOICE_BUILD_DIR)/test_live_nest"

perf: build
	./scripts/perf.sh "$(BUILD_DIR)/huginn-client"

docs-check:
	python3 scripts/check_docs.py

headers-check:
	python3 scripts/check_headers.py

package:
	$(CMAKE) -S . -G Ninja \
		-DCMAKE_PREFIX_PATH="$(QTDIR)" \
		-DCMAKE_TOOLCHAIN_FILE="$(VCPKG_ROOT)/scripts/buildsystems/vcpkg.cmake" \
		-DCMAKE_BUILD_TYPE=Release \
		-DCMAKE_EXPORT_COMPILE_COMMANDS=ON \
		-DHUGINN_VOICE=$(PACKAGE_VOICE) \
		-B "$(RELEASE_BUILD_DIR)"
	$(CMAKE) --build "$(RELEASE_BUILD_DIR)"
	./scripts/package.sh "$(RELEASE_BUILD_DIR)"

sync-spec:
	./scripts/sync-spec.sh "$(SPEC_SOURCE)"

spec-check:
	npm ci --prefix tools/contract --ignore-scripts --no-audit --no-fund
	node tools/contract/scripts/contract-check.mjs --spec spec

clean:
	rm -rf build dist
