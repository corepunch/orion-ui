# Build Lua for the selected Apple target. Only the source archive is shared.
LUA_VERSION := 5.5.1
LUA_SHA256 := 1c4b4068d67061f2a2231ad2b5422e77acea1487ea9890f6320af614f4373dce
LUA_ARCHIVE := $(abspath $(BUILD_DIR))/vendor/lua-$(LUA_VERSION).tar.gz
LUA_SRC := $(BUILD_ROOT)/deps/lua-$(LUA_VERSION)/src
LUA_FLAGS := -I$(LUA_SRC) -DLUA_USE_IOS -DHAVE_LUA
APP_FLAGS += $(LUA_FLAGS)
OBJECTS += $(BUILD_ROOT)/script.o
LIBS += $(LUA_SRC)/liblua.a
$(APP_ROOT)/$(APP): $(LUA_SRC)/liblua.a

$(LUA_ARCHIVE):
	@mkdir -p "$(@D)"
	curl -fsSL --retry 1 --max-time 60 https://www.lua.org/ftp/$(@F) -o "$@"

$(LUA_SRC)/Makefile: $(LUA_ARCHIVE)
	@echo "$(LUA_SHA256)  $<" | shasum -a 256 -c -
	@mkdir -p "$(BUILD_ROOT)/deps"
	@tar -xf "$<" -C "$(BUILD_ROOT)/deps"
	@touch "$@"

$(LUA_SRC)/liblua.a: $(LUA_SRC)/Makefile $(BUILD_ROOT)/settings packaging/ipad/ledger.mk
	$(Q)$(MAKE) -B -s -C "$(LUA_SRC)" liblua.a CC="$(COMPILER)" \
	    CFLAGS='-isysroot "$(SDK_PATH)" -arch $(ARCH) $(MIN_FLAG) -Os -DLUA_USE_IOS' \
	    AR="xcrun --sdk $(SDK) ar rcs" RANLIB="xcrun --sdk $(SDK) ranlib"

CGEN := $(dir $(HOST_TOOL))cgen
BINDINGS := $(patsubst %.cgen,build/generated/%_lua.h,$(wildcard orion/script/*.cgen apps/ledger/*.cgen))
build/generated/%_lua.h: %.cgen $(CGEN)
	@mkdir -p "$(@D)"
	$(Q)"$(CGEN)" --input "$<" --output "$@"

# Delegate the registry and Ledger's generated contracts to their owning rules.
LEDGER_HEADERS := build/generated/orion/script/modules.h \
    $(addprefix build/generated/apps/ledger/,ledger_api.h executor_contract.h business_bundle.h config_data.h)
.PHONY: ledger-headers
ledger-headers:
	$(Q)$(MAKE) -s BUILD_DIR=build $(LEDGER_HEADERS)
$(LEDGER_HEADERS): ledger-headers

$(eval $(call unity_core,script,$(wildcard orion/script/*.c),$(LUA_FLAGS)))
$(BUILD_ROOT)/script.o $(APP_ROOT)/app.o: $(LUA_SRC)/Makefile $(BINDINGS) $(LEDGER_HEADERS) packaging/ipad/ledger.mk
