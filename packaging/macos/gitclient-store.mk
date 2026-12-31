# Run from the Orion root. Keep the distributable build and its dependencies isolated.
OUT := build/gitclient-store
OBJ := $(OUT)/objects
VENDOR := $(OUT)/vendor
GIT := git-2.56.1
LUA := lua-5.5.1
GIT_SHA := f0b0bf89264b9bd2e1c640363e7529643989da76281600473c50745cd34a607f
LUA_SHA := 1c4b4068d67061f2a2231ad2b5422e77acea1487ea9890f6320af614f4373dce
PROFILE ?= $(OUT)/signing/gitclient.provisionprofile
VERSION ?= 1.0
export MACOSX_DEPLOYMENT_TARGET := 13.0
export SDKROOT := $(shell xcrun --sdk macosx --show-sdk-path)
.PHONY: app package dependencies

app: dependencies
	$(MAKE) build/generated/apps/gitclient/gitclient.h
	$(MAKE) BUILD_DIR=$(OBJ) GITCLIENT_APP_STORE=1 OPT=-Os \
	  LUA_CFLAGS="-I$(abspath $(VENDOR)/$(LUA)/src)" \
	  LUA_LIBS="-L$(abspath $(VENDOR)/$(LUA)/src) -llua" $(OBJ)/bin/gitclient

package: app
	python3 -B packaging/macos/gitclient_store.py --objects $(OBJ) --git $(VENDOR)/$(GIT) \
	  --lua $(VENDOR)/$(LUA) --profile "$(PROFILE)" --version "$(VERSION)" --build "$(BUILD_NUMBER)" \
	  --application-identity "$(APP_SIGN)" --installer-identity "$(INSTALLER_SIGN)" --output $(OUT)

dependencies: $(VENDOR)/$(GIT)/Makefile $(VENDOR)/$(LUA)/src/Makefile
	$(MAKE) -C $(VENDOR)/$(GIT) CC=clang CFLAGS=-Os NO_RUST=1 NO_GETTEXT=1 NO_PERL=1 \
	  NO_PYTHON=1 NO_TCLTK=1 NO_OPENSSL=1 USE_HOMEBREW_LIBICONV= RUNTIME_PREFIX=1 \
	  CURL_LDFLAGS=-lcurl NO_EXPAT=1 NO_FINK=1 NO_DARWIN_PORTS=1 \
	  git git-remote-http contrib/credential/osxkeychain/git-credential-osxkeychain
	$(MAKE) -C $(VENDOR)/$(LUA)/src CC=clang MYCFLAGS="-Os -DLUA_USE_MACOSX" liblua.a

$(VENDOR)/$(GIT)/Makefile: $(VENDOR)/$(GIT).tar.xz
	@echo "$(GIT_SHA)  $<" | shasum -a 256 -c -
	tar -xf $< -C $(VENDOR)
	@touch $@

$(VENDOR)/$(LUA)/src/Makefile: $(VENDOR)/$(LUA).tar.gz
	@echo "$(LUA_SHA)  $<" | shasum -a 256 -c -
	tar -xf $< -C $(VENDOR)
	@touch $@

$(VENDOR)/$(GIT).tar.xz:
	@mkdir -p $(@D)
	curl -fsSL --retry 1 --max-time 120 https://www.kernel.org/pub/software/scm/git/$(@F) -o $@.part
	@echo "$(GIT_SHA)  $@.part" | shasum -a 256 -c - && mv $@.part $@

$(VENDOR)/$(LUA).tar.gz:
	@mkdir -p $(@D)
	curl -fsSL --retry 1 --max-time 60 https://www.lua.org/ftp/$(@F) -o $@.part
	@echo "$(LUA_SHA)  $@.part" | shasum -a 256 -c - && mv $@.part $@
