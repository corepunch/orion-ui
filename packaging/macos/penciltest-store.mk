# Native Mac App Store PencilTest build, from a clean Orion checkout.
# Apple's universal purchase uses the same bundle ID as the existing iPad app.
.DEFAULT_GOAL := package
OUT ?= build/penciltest-mac-store
OBJ := $(OUT)/objects
VENDOR := $(OUT)/vendor
LUA := lua-5.5.1
LUA_SHA := 1c4b4068d67061f2a2231ad2b5422e77acea1487ea9890f6320af614f4373dce
LUA_TARBALL ?= $(VENDOR)/$(LUA).tar.gz
PROFILE ?= $(OUT)/signing/penciltest-mac.provisionprofile
VERSION ?= 1.0.2
BUILD_NUMBER ?= 12
ARCH ?= $(shell uname -m)
export MACOSX_DEPLOYMENT_TARGET := 13.0
export SDKROOT := $(shell xcrun --sdk macosx --show-sdk-path)
export PENCILTEST_EXAMPLE_DIR

.PHONY: app package dependencies preflight
preflight:
	@test "$(ARCH)" = "$(shell uname -m)" || { echo 'Build the native Mac architecture; code generators are host executables.' >&2; exit 1; }
	@test -n "$(PENCILTEST_EXAMPLE_DIR)" || { echo 'PENCILTEST_EXAMPLE_DIR is required for the App Store release.' >&2; exit 1; }
	@python3 -B -c 'import os, sys; from pathlib import Path; sys.path.insert(0,"tools"); from penciltest_examples import EXAMPLES; root=Path(os.environ["PENCILTEST_EXAMPLE_DIR"]); missing=[name for name in EXAMPLES if not (root/name).is_file() or (root/name).is_symlink()]; sys.exit("Missing canonical PencilTest examples: "+", ".join(missing) if missing else 0)'

app: preflight dependencies
	$(MAKE) BUILD_DIR=$(OBJ) ARCH=$(ARCH) CC=clang OPT=-Os \
	  LUA_CFLAGS="-I$(abspath $(VENDOR)/$(LUA)/src)" \
	  LUA_LIBS="-L$(abspath $(VENDOR)/$(LUA)/src) -llua" \
	  LIBXML_CFLAGS="-I$(SDKROOT)/usr/include/libxml2" LIBXML_LIBS=-lxml2 \
	  $(OBJ)/bin/penciltest $(OBJ)/lib/imageeditor_components.dylib

package: app
	python3 -B packaging/macos/penciltest_store.py --objects "$(OBJ)" \
	  --profile "$(PROFILE)" --version "$(VERSION)" --build "$(BUILD_NUMBER)" \
	  --application-identity "$(APP_SIGN)" --installer-identity "$(INSTALLER_SIGN)" \
	  --examples "$(PENCILTEST_EXAMPLE_DIR)" --arch "$(ARCH)" --output "$(OUT)"

dependencies: $(VENDOR)/$(LUA)/src/Makefile
	$(MAKE) -C $(VENDOR)/$(LUA)/src CC="clang -arch $(ARCH)" MYCFLAGS="-Os -DLUA_USE_MACOSX" liblua.a

$(VENDOR)/$(LUA)/src/Makefile: $(LUA_TARBALL)
	@echo "$(LUA_SHA)  $<" | shasum -a 256 -c -
	@mkdir -p "$(VENDOR)"
	tar -xf "$<" -C "$(VENDOR)"
	@touch "$@"

$(LUA_TARBALL):
	@mkdir -p "$(@D)"
	curl -fsSL --retry 1 --max-time 60 https://www.lua.org/ftp/$(LUA).tar.gz -o "$@.part"
	@echo "$(LUA_SHA)  $@.part" | shasum -a 256 -c - && mv "$@.part" "$@"
