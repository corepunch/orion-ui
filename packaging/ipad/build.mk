export PENCILTEST_EXAMPLE_DIR
export COMICS_BOOK_DIR
.DEFAULT_GOAL := app
.DELETE_ON_ERROR:
# make V=1 prints the full commands.
V ?= 0
Q := $(if $(filter 1,$(V)),,@)
MAKEFLAGS += --no-print-directory
include tools/app_sources.mk
SDK ?= iphoneos
TV_SDK := $(filter appletvos appletvsimulator,$(SDK))
BUILD_DIR ?= build/$(if $(TV_SDK),tvos,ipad)
APP ?= $(if $(TV_SDK),groove,imageeditor)
ARCH ?= $(if $(filter iphoneos appletvos,$(SDK)),arm64,$(shell uname -m))
IOS_MIN ?= $(if $(TV_SDK),16.0,15.0)
IOS_VERSION ?= 1.0
IOS_BUILD_NUMBER ?= 1
BUNDLE_ID ?= com.orion.$(APP)
TEAM ?=
PROFILE ?=
DEVICE ?=
ifeq ($(filter $(APP),imageeditor penciltest groove winamp ledger comics),)
$(error APP must be imageeditor, penciltest, groove, winamp, ledger or comics)
endif
ifneq ($(TV_SDK),)
ifneq ($(APP),groove)
$(error Only APP=groove supports Apple TV)
endif
FAMILY := tv
else
FAMILY := $(if $(filter winamp,$(APP)),iphone,ipad)
FAMILY_NAME := $(if $(filter iphone,$(FAMILY)),iPhone,iPad)
endif
MIN_iphoneos := -miphoneos-version-min
MIN_iphonesimulator := -mios-simulator-version-min
MIN_appletvos := -mtvos-version-min
MIN_appletvsimulator := -mtvos-simulator-version-min
ifeq ($(MIN_$(SDK)),)
$(error SDK must be iphoneos, iphonesimulator, appletvos or appletvsimulator)
endif
SDK_PATH := $(shell xcrun --sdk $(SDK) --show-sdk-path)
SDK_VERSION := $(shell xcrun --sdk $(SDK) --show-sdk-version)
BUILD_ROOT := $(abspath $(BUILD_DIR))/$(SDK)-$(ARCH)
APP_ROOT := $(BUILD_ROOT)/$(APP)
BUNDLE := $(APP_ROOT)/$(APP).app
COMPILER := xcrun --sdk $(SDK) clang
MIN_FLAG := $(MIN_$(SDK))=$(IOS_MIN)
FLAGS := -isysroot "$(SDK_PATH)" -arch $(ARCH) $(MIN_FLAG) -std=c11 -O2 -g -Wall -Wextra -Wno-missing-field-initializers -Wno-unused-parameter -Wno-unused-function -Wno-deprecated-declarations -MMD -MP -I. -I"$(SDK_PATH)/usr/include/libxml2" -Ivendor/freetype/include -Iorion/user/image_deps_config -Ivendor/libpng -Ivendor/libjpeg -Ivendor/libnsbmp/include -Ivendor/zlib -Ivendor/bmplib -Iorion/user/bmplib_config -I$(BUILD_ROOT)/bmplib-generated -DORION_ALLOW_HIGHDPI=1
ifeq ($(THEME_$(APP)),)
else ifeq ($(filter classic modern light navy amber porcelain porcelain_dark metro silver,$(THEME_$(APP))),)
$(error unknown THEME_$(APP)=$(THEME_$(APP)))
endif
APP_THEME_FLAGS := $(if $(filter-out modern,$(THEME_$(APP))),-DORION_THEME=$(THEME_$(APP)))
GROOVE_USE_SHINE ?= 0
APP_SOURCE := $(if $(filter penciltest,$(APP)),imageeditor,$(APP))
APP_DIR := apps/$(APP_SOURCE)
APP_FLAGS := $(if $(filter penciltest,$(APP)),-DIMAGEEDITOR_BW=1 -DIMAGEEDITOR_BW_RETINA) $(APP_THEME_FLAGS) -I$(APP_DIR) -I$(APP_DIR)/components -DSHAREDIR='"../share/$(APP_SOURCE)"'
APP_FLAGS += $(if $(filter 1,$(GROOVE_USE_SHINE)),-DGROOVE_USE_SHINE)
APP_LINK_FLAGS := $(if $(filter penciltest,$(APP)),-Xlinker -dead_strip)
USER_SRCS := $(filter-out orion/user/dialog.c orion/user/component_registry.c,$(wildcard orion/user/*.c))
KERNEL_SRCS := $(wildcard orion/kernel/*.c)
COMMCTL_SRCS := $(filter-out orion/commctl/tray.c,$(wildcard orion/commctl/*.c))
COMMDLG_SRCS := $(wildcard orion/commdlg/*.c)
COMPONENT_SRCS := $(wildcard $(APP_DIR)/components/*.c)
OBJECTS := $(addprefix $(BUILD_ROOT)/,user.o kernel.o commctl.o) $(addprefix $(BUILD_ROOT)/,$(COMMDLG_SRCS:.c=.o) $(COMPONENT_SRCS:.c=.o))
APP_SRCS := $(shell $(call app_unity_sources,$(APP_DIR))) $(APP_DIR)/main.c
APP_HEADERS := $(shell $(call find_app_sources,$(APP_DIR),-name '*.h' ! -path '*/tests/*'))
PLATFORM_LIB := $(BUILD_ROOT)/platform/libplatform.a
FREETYPE_SRCS := base/ftbase base/ftinit base/ftsystem base/ftglyph base/ftbitmap base/ftdebug base/ftmm gzip/ftgzip autofit/autofit truetype/truetype cff/cff psaux/psaux psnames/psnames pshinter/pshinter sfnt/sfnt smooth/smooth sdf/sdf raster/raster
PNG_SRCS := png pngerror pngget pngmem pngpread pngread pngrio pngrtran pngrutil pngset pngtrans pngwio pngwrite pngwtran pngwutil
JPEG_SRCS := jaricom jcomapi jutils jerror jmemmgr jmemnobs jcapimin jcapistd jcarith jctrans jcparam jdatadst jcinit jcmaster jcmarker jcmainct jcprepct jccoefct jccolor jcsample jchuff jcdctmgr jfdctfst jfdctflt jfdctint jdapimin jdapistd jdarith jdtrans jdatasrc jdmaster jdinput jdmarker jdhuff jdmainct jdcoefct jdpostct jddctmgr jidctfst jidctflt jidctint jdsample jdcolor jquant1 jquant2 jdmerge
ZLIB_SRCS := adler32 compress crc32 deflate infback inffast inflate inftrees trees uncompr zutil
BMPLIB_SRCS := bmp-read bmp-write bmp-read-loadimage bmp-read-loadindexed bmp-read-icons bmp-common huffman logging
DEP_OBJECTS := $(addprefix $(BUILD_ROOT)/deps/freetype/,$(addsuffix .o,$(FREETYPE_SRCS))) $(addprefix $(BUILD_ROOT)/deps/png/,$(addsuffix .o,$(PNG_SRCS))) $(addprefix $(BUILD_ROOT)/deps/jpeg/,$(addsuffix .o,$(JPEG_SRCS))) $(addprefix $(BUILD_ROOT)/deps/zlib/,$(addsuffix .o,$(ZLIB_SRCS))) $(addprefix $(BUILD_ROOT)/deps/bmplib/,$(addsuffix .o,$(BMPLIB_SRCS))) $(BUILD_ROOT)/deps/bmp/libnsbmp.o
HOST_TOOL := $(abspath $(BUILD_DIR))/host/orionc
GENERATED := build/generated/$(APP_DIR)/$(APP_SOURCE).h
LIBS := -lxml2 -lm -lobjc -framework UIKit -framework CoreGraphics -framework Foundation -framework CoreFoundation -framework OpenGLES -framework QuartzCore -framework Security -framework AudioToolbox -framework AVFoundation -framework CoreMedia -framework CoreVideo -framework ImageIO
ifneq ($(TV_SDK),)
OBJECTS += $(APP_ROOT)/tv_storage.o
else
LIBS += -framework UniformTypeIdentifiers -framework PhotosUI
OBJECTS += $(BUILD_ROOT)/media_export_apple.o $(BUILD_ROOT)/audio_input_apple.o
ifeq ($(APP)-$(GROOVE_USE_SHINE),groove-1)
APP_FLAGS += -DGROOVE_SHARE_LINKS=1
OBJECTS += $(APP_ROOT)/share_song_apple.o
endif
endif

.PHONY: app run deploy mac settings platform
settings:
	@mkdir -p "$(APP_ROOT)"
	@printf '%s\n' '$(COMPILER) $(FLAGS) $(SDK_VERSION)' > "$(BUILD_ROOT)/settings.tmp"
	@cmp -s "$(BUILD_ROOT)/settings.tmp" "$(BUILD_ROOT)/settings" || cp "$(BUILD_ROOT)/settings.tmp" "$(BUILD_ROOT)/settings"
	@printf '%s\n' '$(COMPILER) $(FLAGS) $(APP_FLAGS) $(SDK_VERSION)' > "$(APP_ROOT)/settings.tmp"
	@cmp -s "$(APP_ROOT)/settings.tmp" "$(APP_ROOT)/settings" || cp "$(APP_ROOT)/settings.tmp" "$(APP_ROOT)/settings"
$(BUILD_ROOT)/settings $(APP_ROOT)/settings: settings
platform:
	@echo "PLATFORM"
	$(Q)$(MAKE) $(if $(Q),-s) -C platform SDK=$(SDK) ARCH=$(ARCH) IOS_MIN=$(IOS_MIN) OUTDIR="$(BUILD_ROOT)/platform"
$(PLATFORM_LIB): platform
$(BUILD_ROOT)/deps/freetype/%.o: vendor/freetype/src/%.c orion/user/freetype_modules.h $(BUILD_ROOT)/settings
	@mkdir -p "$(@D)"
	@echo "CC      $<"
	$(Q)$(COMPILER) $(FLAGS) -DFT2_BUILD_LIBRARY -DFT_CONFIG_MODULES_H='"orion/user/freetype_modules.h"' -c "$<" -o "$@"
$(BUILD_ROOT)/deps/png/%.o: vendor/libpng/%.c orion/user/image_deps_config/pnglibconf.h $(BUILD_ROOT)/settings
	@mkdir -p "$(@D)"
	@echo "CC      $<"
	$(Q)$(COMPILER) $(FLAGS) -DPNG_ARM_NEON_OPT=0 -c "$<" -o "$@"
$(BUILD_ROOT)/deps/jpeg/%.o: vendor/libjpeg/%.c orion/user/image_deps_config/jconfig.h $(BUILD_ROOT)/settings
	@mkdir -p "$(@D)"
	@echo "CC      $<"
	$(Q)$(COMPILER) $(FLAGS) -c "$<" -o "$@"
$(BUILD_ROOT)/deps/zlib/%.o: vendor/zlib/%.c $(BUILD_ROOT)/settings
	@mkdir -p "$(@D)"
	@echo "CC      $<"
	$(Q)$(COMPILER) $(FLAGS) -c "$<" -o "$@"
$(BUILD_ROOT)/deps/bmp/%.o: vendor/libnsbmp/src/%.c $(BUILD_ROOT)/settings
	@mkdir -p "$(@D)"
	@echo "CC      $<"
	$(Q)$(COMPILER) $(FLAGS) -DNDEBUG -c "$<" -o "$@"
$(BUILD_ROOT)/bmplib-generated/huffman-codes.h: vendor/bmplib/gen-huffman.c vendor/bmplib/gen-huffman-codes.h
	@mkdir -p "$(@D)"
	@echo "GEN     huffman-codes.h"
	$(Q)xcrun --sdk macosx clang -std=c11 vendor/bmplib/gen-huffman.c -o "$(@D)/gen-huffman"
	$(Q)"$(@D)/gen-huffman" "$@"
$(BUILD_ROOT)/deps/bmplib/%.o: vendor/bmplib/%.c orion/user/bmplib_config/config.h $(BUILD_ROOT)/bmplib-generated/huffman-codes.h $(BUILD_ROOT)/settings
	@mkdir -p "$(@D)"
	@echo "CC      $<"
	$(Q)$(COMPILER) $(FLAGS) -DNDEBUG -c "$<" -o "$@"
$(HOST_TOOL): $(wildcard orion/user/*.h)
$(HOST_TOOL) $(dir $(HOST_TOOL))cgen: $(dir $(HOST_TOOL))%: tools/%.c
	@mkdir -p "$(@D)"
	@echo "TOOL    $(@F)"
	$(Q)xcrun --sdk macosx clang -std=c11 -O2 -I. -I"$(shell xcrun --sdk macosx --show-sdk-path)/usr/include/libxml2" $< -lxml2 -o "$@"
$(GENERATED): $(APP_DIR)/$(APP_SOURCE).orion $(wildcard $(APP_DIR)/$(APP_SOURCE).css) $(HOST_TOOL)
	@mkdir -p "$(@D)"
	@echo "GEN     $@"
	$(Q)"$(HOST_TOOL)" --input $< --output $@ --prefix $(APP_SOURCE)
define unity_core
$(BUILD_ROOT)/$(1).o: $(2) $(BUILD_ROOT)/settings $(GENERATED) packaging/ipad/build.mk
	@printf '%s\n' $(2) | sed 's/.*/\#include "&"/' > "$(BUILD_ROOT)/$(1).c"
	@echo "CC      orion/$(1)"
	$(Q)$(COMPILER) $(FLAGS) $(3) -Icomponents -c "$(BUILD_ROOT)/$(1).c" -o "$$@"
endef
$(eval $(call unity_core,user,$(USER_SRCS)))
$(eval $(call unity_core,kernel,$(KERNEL_SRCS)))
$(eval $(call unity_core,commctl,$(COMMCTL_SRCS)))
ifeq ($(APP),ledger)
include packaging/ipad/ledger.mk
endif
$(BUILD_ROOT)/%.o: %.c $(BUILD_ROOT)/settings $(GENERATED) packaging/ipad/build.mk
	@mkdir -p "$(@D)"
	@echo "CC      $<"
	$(Q)$(COMPILER) $(FLAGS) -I$(APP_DIR) -I$(APP_DIR)/components -c "$<" -o "$@"
$(BUILD_ROOT)/%_apple.o: orion/kernel/%_apple.m $(wildcard orion/kernel/*.h) $(BUILD_ROOT)/settings
	@echo "CC      $<"
	$(Q)$(COMPILER) $(FLAGS) -fblocks -c "$<" -o "$@"
$(APP_ROOT)/%.o: $(APP_DIR)/%.m $(GENERATED) $(APP_ROOT)/settings packaging/ipad/build.mk
	@echo "CC      $<"
	$(Q)$(COMPILER) $(FLAGS) $(APP_FLAGS) -fblocks -c "$<" -o "$@"
$(APP_ROOT)/app.o: $(APP_SRCS) $(APP_HEADERS) $(GENERATED) $(APP_ROOT)/settings packaging/ipad/build.mk tools/app_sources.mk
	@printf '%s\n' $(APP_SRCS) | sed 's/.*/\#include "&"/' > "$(APP_ROOT)/app.c"
	@echo "CC      $(APP_DIR)"
	$(Q)$(COMPILER) $(FLAGS) $(APP_FLAGS) -c "$(APP_ROOT)/app.c" -o "$@"
$(APP_ROOT)/$(APP): $(OBJECTS) $(APP_ROOT)/app.o $(PLATFORM_LIB) $(DEP_OBJECTS)
	@echo "LD      $(APP)"
	$(Q)$(COMPILER) -isysroot "$(SDK_PATH)" -arch $(ARCH) $(MIN_FLAG) $(APP_LINK_FLAGS) $(OBJECTS) "$(APP_ROOT)/app.o" $(PLATFORM_LIB) $(DEP_OBJECTS) $(LIBS) -o "$@"
app: $(APP_ROOT)/$(APP)
	@echo "BUNDLE  $(APP).app"
	$(Q)python3 tools/ipad/bundle.py --root "$(CURDIR)" --target "$(BUNDLE)" --binary "$<" --app $(APP) --bundle-id "$(BUNDLE_ID)" --sdk $(SDK) --sdk-version $(SDK_VERSION) --minimum $(IOS_MIN) --family $(FAMILY) --version "$(IOS_VERSION)" --build-number $(IOS_BUILD_NUMBER)
ifeq ($(APP),ledger)
	$(Q)sed -n '/^\* Copyright (C)/,/^\*\*\*/p' "$(LUA_SRC)/lua.h" > "$(BUNDLE)/share/orion/licenses/Lua.txt"
endif
ifneq ($(filter iphonesimulator appletvsimulator,$(SDK)),)
	$(Q)codesign --force --sign - "$(BUNDLE)"
endif
run: app
	@test -n "$(filter iphonesimulator appletvsimulator,$(SDK))" || { echo 'Select a simulator SDK'; exit 1; }
	$(Q)python3 tools/ipad/run_simulator.py "$(BUNDLE)" --family $(FAMILY) $(if $(DEVICE),--device "$(DEVICE)")
deploy: app
	@test "$(SDK)" = iphoneos -a "$(ARCH)" = arm64 || { echo 'Deploy requires SDK=iphoneos ARCH=arm64'; exit 1; }
	@device="$(DEVICE)"; \
	if [ -z "$$device" ]; then \
		devices="$$(xcrun devicectl list devices)" || exit $$?; \
		device="$$(printf '%s\n' "$$devices" | awk '/$(FAMILY_NAME)/ && !/simulated/ { \
			for (i = 1; i <= NF; i++) { \
				if ($$i !~ /^([[:xdigit:]]{8}-[[:xdigit:]]{16}|[[:xdigit:]]{8}-[[:xdigit:]]{4}-[[:xdigit:]]{4}-[[:xdigit:]]{4}-[[:xdigit:]]{12})$$/) continue; \
				state = i + 1; if ($$state == "(UDID)") state++; \
				if ($$state == "available" || $$state == "connected") print $$i; \
			} \
		}')"; \
		count="$$(printf '%s\n' "$$device" | sed '/^$$/d' | wc -l | tr -d ' ')"; \
		if [ "$$count" -ne 1 ]; then \
			echo "Expected exactly one available physical $(FAMILY_NAME); found $$count. Use make list-devices and set DEVICE=..." >&2; \
			exit 1; \
		fi; \
		echo "Auto-selected $(FAMILY_NAME) $$device"; \
	fi; \
	python3 tools/ipad/sign.py "$(BUNDLE)" $(if $(TEAM),--team "$(TEAM)") $(if $(PROFILE),--profile "$(PROFILE)"); \
	xcrun devicectl device install app --device "$$device" "$(BUNDLE)"; \
	xcrun devicectl device process launch --device "$$device" --terminate-existing "$(BUNDLE_ID)"
mac: app
	@test "$(SDK)" = iphoneos -a "$(ARCH)" = arm64 || { echo 'Mac launch requires SDK=iphoneos ARCH=arm64'; exit 1; }
	$(Q)python3 tools/ipad/sign.py "$(BUNDLE)" $(if $(TEAM),--team "$(TEAM)") $(if $(PROFILE),--profile "$(PROFILE)")
	$(Q)python3 tools/ipad/wrap_mac.py "$(BUNDLE)" "$(abspath $(BUILD_DIR))/$(APP).app"
	$(Q)open "$(abspath $(BUILD_DIR))/$(APP).app"
-include $(OBJECTS:.o=.d) $(DEP_OBJECTS:.o=.d) $(APP_ROOT)/app.d
