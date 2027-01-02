DEFAULT_GOAL := deploy
APP ?=
APP_SOURCE ?= $(APP)
BUILD_DIR ?= build
UNAME_S ?= $(shell uname -s)
BUNDLE_ID ?= com.orion.$(APP)

ifeq ($(UNAME_S),Darwin)
else
$(error mac-deploy requires macOS (UNAME_S=$(UNAME_S)))
endif
ifeq ($(strip $(APP)),)
$(error APP is required; use make mac-deploy APP=<appname>)
endif
ifeq ($(wildcard apps/$(APP_SOURCE)/main.c),)
$(error Unknown app $(APP_SOURCE): expected apps/$(APP_SOURCE)/main.c)
endif
# Apps without their own icon fall back to the Orion logo.
APP_ICON ?= $(firstword $(wildcard apps/$(APP_SOURCE)/share/icon.png) images/logo.png)

APP_BINARY := $(BUILD_DIR)/bin/$(APP)
APP_AUXILIARIES := $(if $(filter scener,$(APP)),$(BUILD_DIR)/bin/scener-pack)
SHARE_DIR := $(BUILD_DIR)/share
BUNDLE := $(abspath $(BUILD_DIR)/macos/$(APP).app)

.PHONY: deploy ledger-sandbox-smoke
ledger-sandbox-smoke:
	@if [ "$(APP)" != "ledger" ] || [ "$(APP_SOURCE)" != "ledger" ]; then echo "Use make mac-ledger-sandbox-smoke" >&2; exit 2; fi
	$(MAKE) --no-print-directory -f Makefile $(BUILD_DIR)/bin/ledger-qa share
	python3 -B packaging/macos/bundle.py \
		--app ledger --source ledger --ledger-sandbox-smoke \
		--bundle "$(abspath $(BUILD_DIR)/macos)/Ledger Sandbox Smoke.app" \
		--binary "$(BUILD_DIR)/bin/ledger-qa" --runtime-libs "$(BUILD_DIR)/lib" \
		--share "$(SHARE_DIR)" --icon "$(APP_ICON)" \
		--bundle-id com.orion.ledger.sandbox-smoke


deploy:
	$(MAKE) --no-print-directory -f Makefile $(if $(filter scener,$(APP)),scener,$(APP_BINARY)) share
	python3 packaging/macos/bundle.py \
		--app "$(APP)" \
		--source "$(APP_SOURCE)" \
		--bundle "$(BUNDLE)" \
		--binary "$(APP_BINARY)" \
		$(foreach aux,$(APP_AUXILIARIES),--auxiliary "$(aux)" --plugins "$(BUILD_DIR)/scener-plugins") \
		--runtime-libs "$(BUILD_DIR)/lib" \
		--share "$(SHARE_DIR)" \
		--icon "$(APP_ICON)" \
		--bundle-id "$(BUNDLE_ID)"
