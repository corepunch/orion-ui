# Orion Framework Makefile
# Builds Orion library, apps, and tests for Linux, macOS, and Windows

# Keep plain `make` anchored to the complete build even if generated rules
# appear before the all target below.
.DEFAULT_GOAL := all

CC       = gcc
CFLAGS   = -Wall -Wextra -std=c11 -I. -DGL_SILENCE_DEPRECATION -D_DEFAULT_SOURCE \
           -Wno-unused-parameter -Wno-missing-field-initializers
LDFLAGS  =
LIBS     =
UNAME_S ?= $(shell uname -s)
PREFIX  ?= /opt/orion
DESTDIR ?=
INSTALL ?= install
ALLOW_HIGHDPI ?= 1
CFLAGS += -DORION_ALLOW_HIGHDPI=$(ALLOW_HIGHDPI)
# Optimisation is opt-in for Scener releases; debug builds and other apps remain unoptimised.
OPT ?=
CFLAGS += $(OPT)
SCENER_RELEASE ?= 0
SCENER_RELEASE_OPT = $(if $(filter 1,$(SCENER_RELEASE)),-O2)
# Optional Jamsheet MP3 export; requires apps/groove/third_party/shine/.
GROOVE_USE_SHINE ?= 0
CFLAGS += $(if $(filter 1,$(GROOVE_USE_SHINE)),-DGROOVE_USE_SHINE)

# ── Platform ─────────────────────────────────────────────────────────────
# Native Windows and MinGW/MSYS share one configuration; IS_WIN gates the
# remaining differences (gems skipped in all, DLLs copied next to binaries).
COPY_DLLS = :
ifneq (,$(filter Windows_NT,$(OS))$(findstring MINGW,$(UNAME_S))$(findstring MSYS,$(UNAME_S)))
IS_WIN   = 1
# MinGW's math.h declares M_PI under -std=c11 only with _USE_MATH_DEFINES.
CFLAGS  += -D_USE_MATH_DEFINES
LIBS    += -lglew32 -lopengl32 -lgdi32 -lwinmm -limm32 -lole32 -loleaut32 -lversion -luuid -lsetupapi -lxmllite
LIB_EXT  = dll
# A vendored header that marks its API dllexport (bmplib) would otherwise switch off ld's automatic export of everything else.
LIB_FLAGS = -shared -Wl,--export-all-symbols
EXE_EXT  = .exe
IMPLIB_FLAGS    = -Wl,--out-implib,$@.a
LDFLAGS_EXAMPLE = -mwindows
LDFLAGS_TEST    = -mconsole
GEM_NM   = dumpbin //EXPORTS
GEM_SYM  = gem_get_interface
COPY_DLLS = cp -f $(PLATFORM_LIB) $(CORE_LIBS) $(BIN_DIR)/
else ifeq ($(UNAME_S),Darwin)
ARCH     ?= arm64
CFLAGS   += -arch $(ARCH)
LDFLAGS  += -arch $(ARCH)
LIBS     += -framework OpenGL -framework AVFoundation -framework AudioToolbox -framework CoreMedia -framework CoreVideo -framework AppKit -framework CoreFoundation -lobjc
KERNEL_INPUT_OBJ = $(BUILD_DIR)/audio_input_apple.o $(BUILD_DIR)/media_export_apple.o
# Scener encodes reel videos with VideoToolbox.
SCENER_LIBS = -framework VideoToolbox -framework CoreMedia -framework CoreVideo -framework CoreFoundation
LIB_EXT  = dylib
LIB_FLAGS = -dynamiclib
RPATH_FLAGS = -Wl,-rpath,@loader_path/../lib
GEM_INSTALL_RPATH_FLAGS = -Wl,-rpath,@loader_path/../..
lib_id_flags = -Wl,-install_name,@rpath/lib$(1).$(LIB_EXT)
component_id_flags = -Wl,-install_name,@rpath/$(notdir $@)
GEM_NM   = nm -g
GEM_SYM  = T _gem_get_interface
else ifeq ($(UNAME_S),Linux)
LIBS     += -lGL -lutil -ldl
LDFLAGS_TEST += -lEGL
CFLAGS   += -fPIC
LIB_EXT  = so
# Like dylibs and DLLs, a library must resolve every symbol it uses at link time.
LIB_FLAGS = -shared -fPIC -Wl,--no-undefined
RPATH_FLAGS = -Wl,-rpath,'$$ORIGIN/../lib'
GEM_INSTALL_RPATH_FLAGS = -Wl,-rpath,'$$ORIGIN/../..'
component_id_flags = -Wl,-soname,$(notdir $@)
GEM_NM   = nm -D
GEM_SYM  = T gem_get_interface
else
$(error Unsupported platform: OS=$(OS) UNAME_S=$(UNAME_S))
endif

# ── Dependencies ─────────────────────────────────────────────────────────
BUILD_DIR = build
PKG_CONFIG ?= pkg-config
LUA_PKG_CONFIG = $(PKG_CONFIG)
find_lua_pkg = $(shell for pkg in lua5.4 lua-5.4 lua54 lua; do \
  if $(LUA_PKG_CONFIG) --exists "$$pkg >= 5.4" 2>/dev/null; then echo $$pkg; break; fi; done)
LUA_PKG := $(find_lua_pkg)
# Homebrew's versioned Lua is keg-only, outside pkg-config's default search path.
ifeq ($(LUA_PKG),)
ifeq ($(UNAME_S),Darwin)
LUA_PREFIX := $(shell brew --prefix lua@5.4 2>/dev/null)
ifneq ($(wildcard $(LUA_PREFIX)/lib/pkgconfig),)
LUA_PKG_CONFIG = PKG_CONFIG_PATH="$(LUA_PREFIX)/lib/pkgconfig:$${PKG_CONFIG_PATH}" $(PKG_CONFIG)
LUA_PKG := $(find_lua_pkg)
endif
endif
endif
LUA_CFLAGS ?= $(if $(LUA_PKG),$(shell $(LUA_PKG_CONFIG) --cflags $(LUA_PKG)))
LUA_LIBS   ?= $(if $(LUA_PKG),$(shell $(LUA_PKG_CONFIG) --libs $(LUA_PKG)))
ifneq ($(MAKECMDGOALS),clean)
ifneq ($(MAKECMDGOALS),help)
ifeq ($(shell $(PKG_CONFIG) --exists libxml-2.0 2>/dev/null && echo yes),)
$(error libxml2 development files are required (install libxml2-dev or libxml2 via your package manager; pkg-config must find libxml-2.0))
endif
endif
endif
LIBXML_CFLAGS := $(shell $(PKG_CONFIG) --cflags libxml-2.0 2>/dev/null)
LIBXML_LIBS   := $(shell $(PKG_CONFIG) --libs libxml-2.0 2>/dev/null)

CFLAGS += $(LUA_CFLAGS) $(LIBXML_CFLAGS) -DHAVE_LUA -I$(APPS)/scener/sdk/include
LIBS   += $(filter-out -lm,$(LUA_LIBS) $(LIBXML_LIBS)) -lm

# Bundled FreeType, built from source for the selected platform.
FREETYPE_DIR = vendor/freetype
FREETYPE_LIB = $(BUILD_DIR)/lib/liborion_freetype.a
CFLAGS += -I$(FREETYPE_DIR)/include
LIBS += -x none $(FREETYPE_LIB)
FREETYPE_SRCS = $(addprefix $(FREETYPE_DIR)/src/,base/ftbase.c base/ftinit.c base/ftsystem.c base/ftglyph.c base/ftbitmap.c base/ftdebug.c base/ftmm.c gzip/ftgzip.c autofit/autofit.c truetype/truetype.c cff/cff.c psaux/psaux.c psnames/psnames.c pshinter/pshinter.c sfnt/sfnt.c smooth/smooth.c sdf/sdf.c raster/raster.c)
FREETYPE_OBJS = $(patsubst $(FREETYPE_DIR)/src/%.c,$(BUILD_DIR)/freetype/%.o,$(FREETYPE_SRCS))

$(BUILD_DIR)/freetype/%.o: $(FREETYPE_DIR)/src/%.c
	@mkdir -p $(@D)
	@$(CC) $(CFLAGS) -I. -DFT2_BUILD_LIBRARY -DFT_CONFIG_MODULES_H='"orion/user/freetype_modules.h"' -fPIC -c $< -o $@

$(FREETYPE_OBJS): orion/user/freetype_modules.h $(wildcard $(FREETYPE_DIR)/include/*.h $(FREETYPE_DIR)/include/freetype/*.h $(FREETYPE_DIR)/include/freetype/config/*.h)

$(FREETYPE_LIB): $(FREETYPE_OBJS)
	@mkdir -p $(@D)
	@$(AR) rcs $@ $^

PNG_DIR ?= vendor/libpng
JPEG_DIR ?= vendor/libjpeg
BMP_DIR ?= vendor/libnsbmp
BMPLIB_DIR ?= vendor/bmplib
ZLIB_DIR ?= vendor/zlib
IMAGE_CONFIG = orion/user/image_deps_config
IMAGE_LIB = $(BUILD_DIR)/lib/liborion_image_deps.a
BMPLIB_GENERATED = $(BUILD_DIR)/generated/bmplib
HOSTCC ?= cc
IMAGE_INCLUDES = -I$(IMAGE_CONFIG) -Iorion/user/bmplib_config -I$(BMPLIB_GENERATED) -I$(PNG_DIR) -I$(JPEG_DIR) -I$(BMP_DIR)/include -I$(BMPLIB_DIR) -I$(ZLIB_DIR)
CFLAGS += $(IMAGE_INCLUDES)
LIBS += -x none $(IMAGE_LIB)
PNG_COMPONENTS = png pngerror pngget pngmem pngpread pngread pngrio pngrtran pngrutil pngset pngtrans pngwio pngwrite pngwtran pngwutil
JPEG_COMPONENTS = jaricom jcomapi jutils jerror jmemmgr jmemnobs jcapimin jcapistd jcarith jctrans jcparam jdatadst jcinit jcmaster jcmarker jcmainct jcprepct jccoefct jccolor jcsample jchuff jcdctmgr jfdctfst jfdctflt jfdctint jdapimin jdapistd jdarith jdtrans jdatasrc jdmaster jdinput jdmarker jdhuff jdmainct jdcoefct jdpostct jddctmgr jidctfst jidctflt jidctint jdsample jdcolor jquant1 jquant2 jdmerge
ZLIB_COMPONENTS = adler32 compress crc32 deflate infback inffast inflate inftrees trees uncompr zutil
BMPLIB_COMPONENTS = bmp-read bmp-write bmp-read-loadimage bmp-read-loadindexed bmp-read-icons bmp-common huffman logging
IMAGE_OBJS = $(addprefix $(BUILD_DIR)/image-deps/png/,$(addsuffix .o,$(PNG_COMPONENTS))) $(addprefix $(BUILD_DIR)/image-deps/jpeg/,$(addsuffix .o,$(JPEG_COMPONENTS))) $(addprefix $(BUILD_DIR)/image-deps/zlib/,$(addsuffix .o,$(ZLIB_COMPONENTS))) $(addprefix $(BUILD_DIR)/image-deps/bmplib/,$(addsuffix .o,$(BMPLIB_COMPONENTS))) $(BUILD_DIR)/image-deps/bmp/libnsbmp.o

$(BUILD_DIR)/image-deps/png/%.o: $(PNG_DIR)/%.c
	@mkdir -p $(@D)
	@$(CC) $(CFLAGS) -DPNG_ARM_NEON_OPT=0 -fPIC -c $< -o $@
$(BUILD_DIR)/image-deps/jpeg/%.o: $(JPEG_DIR)/%.c
	@mkdir -p $(@D)
	@$(CC) $(CFLAGS) -fPIC -c $< -o $@
$(BUILD_DIR)/image-deps/zlib/%.o: $(ZLIB_DIR)/%.c
	@mkdir -p $(@D)
	@$(CC) $(CFLAGS) -fPIC -c $< -o $@
$(BUILD_DIR)/image-deps/bmp/%.o: $(BMP_DIR)/src/%.c
	@mkdir -p $(@D)
	@$(CC) $(CFLAGS) -DNDEBUG -fPIC -c $< -o $@
$(BMPLIB_GENERATED)/huffman-codes.h: $(BMPLIB_DIR)/gen-huffman.c $(BMPLIB_DIR)/gen-huffman-codes.h
	@mkdir -p $(@D)
	@$(HOSTCC) -std=c11 $(BMPLIB_DIR)/gen-huffman.c -o $(BMPLIB_GENERATED)/gen-huffman
	@$(BMPLIB_GENERATED)/gen-huffman $@
$(BUILD_DIR)/image-deps/bmplib/%.o: $(BMPLIB_DIR)/%.c
	@mkdir -p $(@D)
	@$(CC) $(CFLAGS) -DNDEBUG -DBMPLIB_LIB -fPIC -c $< -o $@
$(addprefix $(BUILD_DIR)/image-deps/bmplib/,$(addsuffix .o,$(BMPLIB_COMPONENTS))): $(BMPLIB_GENERATED)/huffman-codes.h
$(IMAGE_OBJS): $(IMAGE_CONFIG)/jconfig.h $(IMAGE_CONFIG)/pnglibconf.h orion/user/bmplib_config/config.h $(wildcard $(PNG_DIR)/*.h $(JPEG_DIR)/*.h $(ZLIB_DIR)/*.h $(BMP_DIR)/include/*.h $(BMP_DIR)/src/utils/*.h $(BMPLIB_DIR)/*.h)
$(IMAGE_LIB): $(IMAGE_OBJS)
	@mkdir -p $(@D)
	@$(AR) rcs $@ $^

# Compile flags for .gem shared libraries
GEM_CFLAGS = $(CFLAGS) -DBUILD_AS_GEM

APPS  = apps
COMPS = components
include tools/app_sources.mk

# Build directories
LIB_DIR       = $(BUILD_DIR)/lib
BIN_DIR       = $(BUILD_DIR)/bin
SHARE_DIR     = $(BUILD_DIR)/share
GEM_DIR       = $(BUILD_DIR)/gem
GENERATED_DIR = $(BUILD_DIR)/generated
TEST_DIR      = tests
BUILD_DIRS    = $(BUILD_DIR) $(LIB_DIR) $(BIN_DIR) $(SHARE_DIR) $(GEM_DIR) $(GENERATED_DIR)

# Platform submodule library
PLATFORM_DIR = platform
PLATFORM_LIB = $(LIB_DIR)/libplatform.$(LIB_EXT)
PLATFORM_SRCS = $(wildcard $(PLATFORM_DIR)/*.h) \
				$(wildcard $(PLATFORM_DIR)/*.c) \
				$(wildcard $(PLATFORM_DIR)/$(if $(IS_WIN),windows,unix)/*) \
				$(wildcard $(PLATFORM_DIR)/$(if $(IS_WIN),windows,macos)/*)

# Core Orion libraries (unity-built; see unity_lib below)
USER_LIB    = $(LIB_DIR)/libuser.$(LIB_EXT)
KERNEL_LIB  = $(LIB_DIR)/libkernel.$(LIB_EXT)
COMMCTL_LIB = $(LIB_DIR)/libcommctl.$(LIB_EXT)
COMMDLG_LIB = $(LIB_DIR)/libcommdlg.$(LIB_EXT)
SCRIPT_LIB  = $(LIB_DIR)/libscript.$(LIB_EXT)
CORE_LIBS   = $(USER_LIB) $(COMMCTL_LIB) $(COMMDLG_LIB) $(KERNEL_LIB) $(SCRIPT_LIB)

# Shared relocatable rpath used exactly once per link command.
PLATFORM_LDFLAGS = -L$(LIB_DIR) -lplatform
# Keep the providers of dialog layout and screen metrics after the static
# commdlg archive so --as-needed retains them when pulling in message_box.
CORE_LDLIBS      = -L$(LIB_DIR) -lscript -lcommctl -lcommdlg -luser -lkernel
# libuser already carries the dialog runtime it links from the static
# libcommdlg. macOS binds each symbol to the library that resolves it first,
# so libuser goes first there and binaries share its one copy of the dialog
# callbacks; GNU ld and MinGW keep the order above, which --as-needed needs.
ifeq ($(UNAME_S),Darwin)
CORE_LDLIBS      = -L$(LIB_DIR) -lscript -lkernel -lcommctl -luser -lcommdlg
endif

# Tools
ORIONC_BIN   = $(BIN_DIR)/orionc$(EXE_EXT)
CGEN_BIN     = $(BIN_DIR)/cgen$(EXE_EXT)
TOOLS_SRCS   = $(filter-out tools/orionc.c tools/cgen.c tools/penciltest_video.c,$(wildcard tools/*.c))
TOOLS_BINS   = $(patsubst tools/%.c,$(BIN_DIR)/%$(EXE_EXT),$(TOOLS_SRCS)) $(ORIONC_BIN) $(CGEN_BIN) $(if $(IS_WIN),,$(BIN_DIR)/penciltest-video)
TOOLS_CFLAGS = $(CFLAGS) -Wno-unused-function
PENCILTEST_VIDEO_CFLAGS = $(shell $(PKG_CONFIG) --cflags libpng 2>/dev/null)
PENCILTEST_VIDEO_LIBS   = $(shell $(PKG_CONFIG) --libs libpng 2>/dev/null)

# Examples are directory names under $(APPS)/, independent of their contents.
# The Doom editor uses separate translation units (see its build.mk).
EXAMPLES     = $(filter-out doom-ed,$(patsubst $(APPS)/%/,%,$(filter %/,$(wildcard $(APPS)/*/))))
EXAMPLE_BINS = $(patsubst %,$(BIN_DIR)/%$(EXE_EXT),$(EXAMPLES))
GEM_BINS     = $(patsubst %,$(GEM_DIR)/%.gem,$(filter-out shell,$(EXAMPLES)))
COMPONENT_PLUGIN_BINS = $(patsubst $(APPS)/%/$(COMPS),$(LIB_DIR)/%_components.$(LIB_EXT),$(wildcard $(APPS)/*/$(COMPS)))
app_plugin_file = $(if $(wildcard $(call appdir,$(1))/$(COMPS)),$(LIB_DIR)/$(notdir $(call appdir,$(1)))_components.$(LIB_EXT))
app_plugin = $(if $(call app_plugin_file,$(1)),-x none $(call app_plugin_file,$(1)))

# ── Phony apps ───────────────────────────────────────────────────────────
# Phony apps are alternative builds of existing apps with extra compiler
# flags.  Define PHONY_APPS_SRC_<name> + PHONY_APPS_CFLAGS_<name> and add
# <name> to PHONY_APP_NAMES; the source example must exist under $(APPS)/.
PHONY_APPS_SRC_ledger-qa    = ledger
PHONY_APPS_SRC_penciltest    = imageeditor
PHONY_APPS_CFLAGS_penciltest = -DIMAGEEDITOR_BW=1 -DIMAGEEDITOR_BW_RETINA
PHONY_APP_NAMES = penciltest

# Per-app theme for standalone binaries only. Gems never receive this flag —
# get_theme() is already the shell's live theme (and its palette).
# Values: classic, modern (dark, omit / default), light, navy, amber.
# Override per build: make imageeditor THEME_imageeditor=light
THEME_ledger ?= porcelain
THEME_ledger-qa ?= porcelain
THEME_lodge ?= porcelain
THEME_gitclient ?= porcelain
app_theme_cflags = $(if $(filter-out modern,$(THEME_$(1))),-DORION_THEME=$(THEME_$(1)))
define check_app_theme
$(if $(THEME_$(1)),$(if $(filter classic modern light navy amber porcelain porcelain_dark metro silver,$(THEME_$(1))),,$(error unknown THEME_$(1)=$(THEME_$(1)) (want classic, modern, light, navy, amber, porcelain, porcelain_dark, metro, or silver))))
endef
$(foreach n,$(EXAMPLES) $(PHONY_APP_NAMES),$(eval $(call check_app_theme,$(n))))
PHONY_APP_BINS  = $(patsubst %,$(BIN_DIR)/%$(EXE_EXT),$(PHONY_APP_NAMES))
PHONY_APP_GEMS  = $(patsubst %,$(GEM_DIR)/%.gem,$(PHONY_APP_NAMES))

# Resolve an output stem (example or phony-app name) to its source dir.
appdir = $(APPS)/$(or $(PHONY_APPS_SRC_$(1)),$(1))

# Unity-built apps need their real sources as prerequisites: without them an
# edited example leaves the binary newer than every listed prereq and make
# silently runs the stale executable.
app_srcs = $(shell $(call find_app_sources,$(call appdir,$(1)),\( -name '*.c' -o -name '*.h' \) ! -path '*/tests/*'))
$(foreach n,$(EXAMPLES) $(PHONY_APP_NAMES),$(eval $(BIN_DIR)/$(n)$(EXE_EXT): $(call app_srcs,$(n))))
$(foreach n,$(EXAMPLES) $(PHONY_APP_NAMES),$(eval $(BIN_DIR)/$(n)$(EXE_EXT): $(call app_plugin_file,$(n))))
$(foreach n,$(filter-out shell,$(EXAMPLES)) $(PHONY_APP_NAMES),$(eval $(GEM_DIR)/$(n).gem: $(call app_srcs,$(n))))
$(foreach n,$(filter-out shell,$(EXAMPLES)) $(PHONY_APP_NAMES),$(eval $(GEM_DIR)/$(n).gem: $(call app_plugin_file,$(n))))

GENERATED_HEADERS = $(patsubst $(APPS)/%.orion,$(GENERATED_DIR)/$(APPS)/%.h,$(wildcard $(APPS)/*/*.orion))
# An app's <orion stylesheet="name.css"> is embedded in its generated header.
$(foreach h,$(GENERATED_HEADERS),$(eval $(h): $(wildcard $(patsubst $(GENERATED_DIR)/%.h,%,$(h)).css)))

# Lua bindings declared in .cgen files (tools/cgen.c); the file implementing
# a module includes its generated <stem>_lua.h. Framework modules also get a
# generated reference in docs/lua/.
CGEN_SRCS      = $(wildcard orion/*/*.cgen) $(wildcard $(APPS)/*/*.cgen)
CGEN_HEADERS   = $(patsubst %.cgen,$(GENERATED_DIR)/%_lua.h,$(CGEN_SRCS))
CGEN_DOC_SRCS  = $(wildcard orion/*/*.cgen)
SCRIPT_METADATA = $(GENERATED_DIR)/orion/script/modules.h
GENERATED_HEADERS += $(CGEN_HEADERS) $(SCRIPT_METADATA)

$(SCRIPT_METADATA): tools/script_metadata.py $(wildcard orion/script/*.cgen)
	@mkdir -p $(dir $@)
	@python3 tools/script_metadata.py --registry $@ --annotations $(GENERATED_DIR)/lua $(wildcard orion/script/*.cgen)

.SECONDEXPANSION:

TEST_SRCS = $(sort $(filter-out $(TEST_DIR)/test_env.c,$(wildcard $(TEST_DIR)/*.c)) \
    $(wildcard $(APPS)/*/tests/*.c))
ifeq ($(IS_WIN),1)
TEST_SRCS := $(filter-out $(APPS)/imageeditor/tests/penciltest_video_test.c,$(TEST_SRCS))
endif
DOOM_ED_LUA ?= 1
ifeq ($(DOOM_ED_LUA),0)
TEST_SRCS := $(filter-out $(APPS)/doom-ed/tests/game_script_test.c $(APPS)/doom-ed/tests/world_file_test.c,$(TEST_SRCS))
endif
TEST_BINS = $(patsubst %,$(BIN_DIR)/test_%$(EXE_EXT),$(basename $(notdir $(TEST_SRCS))))

# Tests unity-include app implementations; edits must rebuild their executables.
$(foreach n,$(EXAMPLES),$(foreach t,$(wildcard $(APPS)/$(n)/tests/*.c),$(eval $(BIN_DIR)/test_$(basename $(notdir $(t)))$(EXE_EXT): $(call app_srcs,$(n)) $(wildcard $(APPS)/$(n)/tests/*.h))))
$(BIN_DIR)/test_groove_waveform_cache_test$(EXE_EXT): $(APPS)/groove/waveform_cache.c $(APPS)/groove/groove.h
$(BIN_DIR)/test_groove_synth_test$(EXE_EXT): $(APPS)/groove/synth.c $(wildcard $(APPS)/groove/synth*.h) $(APPS)/groove/third_party/tsf.h $(APPS)/groove/groove.h
$(BIN_DIR)/test_doom_ed_wad_test$(EXE_EXT): $(APPS)/doom-ed/wad.c $(APPS)/doom-ed/wad.h

# Shell fragment emitting the unity translation unit for example dir $(1):
# every .c outside $(COMPS), main.c last.  ('#' is backslash-escaped for make.)
unity_tu = $(call app_unity_sources,$(1)) | sed 's/.*/\#include "&"/'; if [ -f $(1)/main.c ]; then echo '\#include "$(1)/main.c"'; else echo '\#define ORION_APP_NAME "$(notdir $(1))"'; echo '\#include <orion/script/application_main.h>'; fi
app_inc  = -I. -I$(call appdir,$*) -I$(call appdir,$*)/$(COMPS) -DSHAREDIR='"../share/$(notdir $(call appdir,$*))"'
app_libs = $(LDFLAGS) $(CORE_LDLIBS) $(PLATFORM_LDFLAGS) $(RPATH_FLAGS) $(call app_plugin,$*) $(LIBS) $(if $(findstring scener,$*),$(SCENER_LIBS))

# Compile the FBX reader once for the Scener app, GEM and headless tests.
UFBX_OBJ = $(BUILD_DIR)/ufbx/ufbx.o
SCENER_LIBS += -x none $(UFBX_OBJ)
$(BIN_DIR)/scener$(EXE_EXT) $(GEM_DIR)/scener.gem $(filter $(BIN_DIR)/test_scener_%,$(TEST_BINS)): $(UFBX_OBJ)
$(UFBX_OBJ): vendor/ufbx/ufbx.c vendor/ufbx/ufbx.h Makefile
	@mkdir -p $(@D)
	$(CC) $(CFLAGS) -fPIC -MMD -MP -c $< -o $@
-include $(UFBX_OBJ:.o=.d)

# cgltf is a single header; its functions are compiled once here for the same targets.
CGLTF_OBJ = $(BUILD_DIR)/cgltf/cgltf.o
SCENER_LIBS += -x none $(CGLTF_OBJ)
$(BIN_DIR)/scener$(EXE_EXT) $(GEM_DIR)/scener.gem $(filter $(BIN_DIR)/test_scener_%,$(TEST_BINS)): $(CGLTF_OBJ)
$(CGLTF_OBJ): vendor/cgltf/cgltf.h Makefile
	@mkdir -p $(@D)
	$(CC) $(CFLAGS) -fPIC -DCGLTF_IMPLEMENTATION -x c -c $< -o $@

.PHONY: all install tools platform share library apps plugins gems scener exporters test clean help groove groove-demo mac-deploy $(PHONY_APP_NAMES)

all: library apps tools $(if $(IS_WIN),,gems)

# Build and run Jamsheet: empty sheet, or preloaded with the demo song.
groove: share $(BIN_DIR)/groove$(EXE_EXT)
	@cd $(BIN_DIR) && ./groove$(EXE_EXT)
groove-demo: share $(BIN_DIR)/groove$(EXE_EXT)
	@cd $(BIN_DIR) && ./groove$(EXE_EXT) --demo

# ── Tools ────────────────────────────────────────────────────────────────
.PHONY: check-lua
check-lua:
	@if [ -z "$(strip $(LUA_LIBS))" ]; then \
	  echo "Orion: Lua 5.4 development files were not found by $(PKG_CONFIG)." >&2; \
	  echo "Install lua@5.4 with Homebrew (macOS) or liblua5.4-dev (Debian/Ubuntu)." >&2; \
	  echo "For a custom installation, set PKG_CONFIG_PATH or LUA_CFLAGS and LUA_LIBS." >&2; \
	  exit 1; \
	fi

$(CORE_LIBS) $(ORIONC_BIN) $(CGEN_BIN): | check-lua

# Static checks of every Lua source against .luacheckrc: undeclared globals,
# unused values and shadowing. Needs luacheck (lua-check on Debian/Ubuntu,
# `luarocks install luacheck` elsewhere).
.PHONY: lua-check
lua-check:
	@command -v luacheck >/dev/null 2>&1 || { echo "luacheck is required: apt install lua-check, or luarocks install luacheck" >&2; exit 1; }
	@luacheck --quiet --codes .

tools: $(TOOLS_BINS)
	@echo "All tools built"

.PHONY: business-server-check
business-server-check: share $(BIN_DIR)/orion-service$(EXE_EXT) $(BIN_DIR)/ledger-run$(EXE_EXT)
	python3 -IB apps/ledger/tests/builtin_profiles_test.py --runner $(BIN_DIR)/ledger-run$(EXE_EXT) -v
	python3 -IB apps/lodge/tests/approved_handoff_test.py
	PYTHONDONTWRITEBYTECODE=1 python3 -m unittest discover -s tools/server -p 'test_*.py' -v

$(BIN_DIR)/%$(EXE_EXT): tools/%.c $(CORE_LIBS) | $(BIN_DIR)
	@echo "TOOL    $@"
	@$(CC) $(TOOLS_CFLAGS) -I. -Itools -o $@ $< \
	    $(LDFLAGS) $(CORE_LDLIBS) $(PLATFORM_LDFLAGS) $(RPATH_FLAGS) $(LIBS)
	@$(COPY_DLLS)

# Self-contained tools that don't need the core libraries.
$(ORIONC_BIN) $(CGEN_BIN): $(FREETYPE_LIB) $(IMAGE_LIB)
$(ORIONC_BIN) $(CGEN_BIN): TOOL_LINK = $(LDFLAGS) $(LIBS)
$(ORIONC_BIN) $(CGEN_BIN): $(BIN_DIR)/%$(EXE_EXT): tools/%.c | $(BIN_DIR)
	@echo "TOOL    $@"
	@$(CC) $(TOOLS_CFLAGS) -I. -Itools -o $@ $< $(TOOL_LINK)

# POSIX command-line converter; no Orion window system or graphics dependency.
$(BIN_DIR)/penciltest-video: tools/penciltest_video.c tools/simplify_lineart.py tools/lineart_strokes.py apps/imageeditor/io/flc_codec.h apps/imageeditor/palette.h apps/imageeditor/palette.c orion/user/palette_file.h | $(BIN_DIR)
	@echo "TOOL    $@"
	@$(CC) -std=c99 -Wall -Wextra -O2 $(PENCILTEST_VIDEO_CFLAGS) -o $@ $< apps/imageeditor/palette.c $(PENCILTEST_VIDEO_LIBS) -lm
	@cp tools/simplify_lineart.py tools/lineart_strokes.py $(BIN_DIR)/

.PHONY: penciltest-video
penciltest-video: $(BIN_DIR)/penciltest-video

$(BIN_DIR)/test_penciltest_video_test$(EXE_EXT): tools/penciltest_video.c
$(BIN_DIR)/test_penciltest_video_test$(EXE_EXT): CFLAGS += $(PENCILTEST_VIDEO_CFLAGS)
$(BIN_DIR)/test_penciltest_video_test$(EXE_EXT): LDFLAGS_TEST += $(PENCILTEST_VIDEO_LIBS)

$(GENERATED_DIR)/$(APPS)/%.h: $(APPS)/%.orion $(ORIONC_BIN) | $(GENERATED_DIR)
	@mkdir -p $(dir $@)
	@echo "GEN     $@"
	@$(ORIONC_BIN) --input $< --output $@ --prefix $(notdir $(basename $<))

$(GENERATED_DIR)/%_lua.h: %.cgen $(CGEN_BIN) | $(GENERATED_DIR)
	@mkdir -p $(dir $@)
	@echo "GEN     $@"
	@$(CGEN_BIN) --input $< --output $@

# docs/lua/<module>.md, the reference generated from each framework .cgen.
.PHONY: lua-docs lua-docs-check
lua-docs: $(CGEN_BIN)
	@mkdir -p docs/lua
	@for f in $(CGEN_DOC_SRCS); do \
	  $(CGEN_BIN) --input $$f --markdown docs/lua/$$(basename $$f .cgen).md --parent "Lua Add-ons" || exit 1; \
	done
lua-docs-check: $(CGEN_BIN)
	@rm -rf $(BUILD_DIR)/lua-docs && mkdir -p $(BUILD_DIR)/lua-docs
	@for f in $(CGEN_DOC_SRCS); do \
	  $(CGEN_BIN) --input $$f --markdown $(BUILD_DIR)/lua-docs/$$(basename $$f .cgen).md --parent "Lua Add-ons" || exit 1; \
	done
	@diff -r docs/lua $(BUILD_DIR)/lua-docs > /dev/null || { echo "FAIL docs/lua is out of date: run make lua-docs"; exit 1; }

# Every `make X` in launch.xml must still name a Makefile target (see AGENTS.md).
.PHONY: launch-check
launch-check:
	@python3 -I tools/launch_check.py .

# Lua bindings, editor metadata and reference share an XML source of truth.
LEDGER_API_XML = apps/ledger/ledger-api.xml
LEDGER_API_HEADER = $(GENERATED_DIR)/apps/ledger/ledger_api.h
LEDGER_API_DOCS = apps/ledger/docs/lua-api.md
LEDGER_API_SITE = docs/ledger/lua-api.md
LEDGER_API_ANNOTATIONS = apps/ledger/share/stdplugs/automation/ledger-api.d.lua
LEDGER_CATALOG = apps/ledger/share/stdplugs/automation/catalog.lua
LEDGER_CATALOG_DOCS = apps/ledger/docs/automation-catalog.md
LEDGER_CATALOG_SITE = docs/ledger/automation-catalog.md

$(LEDGER_API_HEADER): $(LEDGER_API_XML) apps/ledger/ledger.orion tools/generate_lua_api.py
	python3 tools/generate_lua_api.py $(LEDGER_API_XML) --header $(LEDGER_API_HEADER) --docs $(LEDGER_API_DOCS) --annotations $(LEDGER_API_ANNOTATIONS) --site $(LEDGER_API_SITE)

$(LEDGER_CATALOG): apps/ledger/automation.xml tools/generate_automation_catalog.py
	python3 tools/generate_automation_catalog.py apps/ledger/automation.xml --lua $(LEDGER_CATALOG) --docs $(LEDGER_CATALOG_DOCS) --site $(LEDGER_CATALOG_SITE)

# Secondary outputs are normally written by the primary target above. Recreate
# them when individually removed, including on older GNU Make versions.
$(LEDGER_API_DOCS): $(LEDGER_API_HEADER)
	python3 tools/generate_lua_api.py $(LEDGER_API_XML) --docs $@
$(LEDGER_API_ANNOTATIONS): $(LEDGER_API_DOCS)
	python3 tools/generate_lua_api.py $(LEDGER_API_XML) --annotations $@
$(LEDGER_CATALOG_DOCS): $(LEDGER_CATALOG)
	python3 tools/generate_automation_catalog.py apps/ledger/automation.xml --lua $(LEDGER_CATALOG) --docs $@

$(LEDGER_API_SITE): $(LEDGER_API_HEADER)
	python3 tools/generate_lua_api.py $(LEDGER_API_XML) --site $@
$(LEDGER_CATALOG_SITE): $(LEDGER_CATALOG)
	python3 tools/generate_automation_catalog.py apps/ledger/automation.xml --lua $(LEDGER_CATALOG) --docs $(LEDGER_CATALOG_DOCS) --site $@

LEDGER_CUSTOM_CATALOG = $(GENERATED_DIR)/apps/ledger/custom_catalog.lua
$(LEDGER_CUSTOM_CATALOG): apps/ledger/tests/fixtures/custom-plugin.xml tools/generate_automation_catalog.py
	python3 tools/generate_automation_catalog.py $< --lua $@ --docs $(GENERATED_DIR)/apps/ledger/custom-plugin.md
$(BIN_DIR)/test_ledger_automation_test$(EXE_EXT): $(LEDGER_CUSTOM_CATALOG)

.PHONY: ledger-api ledger-api-check
ledger-api: $(LEDGER_API_SITE) $(LEDGER_CATALOG_SITE) $(LEDGER_API_HEADER) $(LEDGER_API_DOCS) $(LEDGER_API_ANNOTATIONS) $(LEDGER_CATALOG) $(LEDGER_CATALOG_DOCS)
ledger-api-check:
	python3 tools/generate_lua_api.py $(LEDGER_API_XML) --header $(LEDGER_API_HEADER) --docs $(LEDGER_API_DOCS) --annotations $(LEDGER_API_ANNOTATIONS) --site $(LEDGER_API_SITE) --check
	python3 tools/generate_automation_catalog.py apps/ledger/automation.xml --lua $(LEDGER_CATALOG) --docs $(LEDGER_CATALOG_DOCS) --site $(LEDGER_CATALOG_SITE) --check

LEDGER_EXECUTOR_HEADER = $(GENERATED_DIR)/apps/ledger/executor_contract.h
LEDGER_EXECUTOR_LUA = apps/ledger/share/stdplugs/documents/register.lua
LEDGER_EXECUTOR_DOCS = docs/ledger/executor-contracts.md
$(LEDGER_EXECUTOR_HEADER): apps/ledger/executors.xml tools/generate_executor_contract.py apps/ledger/ledger.orion
	python3 tools/generate_executor_contract.py $< --header $@ --lua $(LEDGER_EXECUTOR_LUA) --docs $(LEDGER_EXECUTOR_DOCS)
$(LEDGER_EXECUTOR_LUA) $(LEDGER_EXECUTOR_DOCS): $(LEDGER_EXECUTOR_HEADER)
	python3 tools/generate_executor_contract.py apps/ledger/executors.xml --header $(LEDGER_EXECUTOR_HEADER) --lua $(LEDGER_EXECUTOR_LUA) --docs $(LEDGER_EXECUTOR_DOCS)

.PHONY: ledger-executor ledger-executor-check
ledger-executor: $(GENERATED_DIR)/apps/ledger/executor_lua.h $(LEDGER_EXECUTOR_HEADER) $(LEDGER_EXECUTOR_LUA) $(LEDGER_EXECUTOR_DOCS) $(CGEN_BIN)
	$(CGEN_BIN) --input apps/ledger/executor.cgen --markdown docs/ledger/executor.md
ledger-executor-check: $(CGEN_BIN)
	python3 tools/generate_executor_contract.py apps/ledger/executors.xml --header $(LEDGER_EXECUTOR_HEADER) --lua $(LEDGER_EXECUTOR_LUA) --docs $(LEDGER_EXECUTOR_DOCS) --check
	@mkdir -p $(GENERATED_DIR)/apps/ledger
	$(CGEN_BIN) --input apps/ledger/executor.cgen --markdown $(GENERATED_DIR)/apps/ledger/executor.md
	@diff docs/ledger/executor.md $(GENERATED_DIR)/apps/ledger/executor.md
	python3 apps/ledger/tests/executor_codegen_test.py
ledger-api: ledger-executor
ledger-api-check: ledger-executor-check
share: $(LEDGER_EXECUTOR_LUA)
$(BIN_DIR)/ledger-run$(EXE_EXT) $(BIN_DIR)/ledger$(EXE_EXT) $(BIN_DIR)/ledger-qa$(EXE_EXT) $(GEM_DIR)/ledger.gem $(patsubst apps/ledger/tests/%.c,$(BIN_DIR)/test_%$(EXE_EXT),$(wildcard apps/ledger/tests/*.c)): $(LEDGER_EXECUTOR_HEADER)

# The native and offline authoring tools read the same non-executing Lua data grammar.
# Pin and embed the trusted Ledger service, seven shipped factories and helper.
# No runtime package download, external loader, Python or digest library.
LEDGER_BUILTIN_BUNDLE = $(GENERATED_DIR)/apps/ledger/business_bundle.h
$(LEDGER_BUILTIN_BUNDLE): apps/ledger/tools/builtin_profiles.py apps/ledger/share/service.lua apps/ledger/share/business/shipped.json $(wildcard apps/ledger/share/business/*.lua)
	python3 -IB apps/ledger/tools/builtin_profiles.py header $@
LEDGER_CONFIG_PARSER = $(GENERATED_DIR)/apps/ledger/config_data.h
$(LEDGER_CONFIG_PARSER): apps/ledger/config_data.lua tools/embed_text.py
	@mkdir -p $(@D)
	@python3 tools/embed_text.py $< ledger_config_data_parser > $@
$(BIN_DIR)/ledger$(EXE_EXT) $(BIN_DIR)/ledger-qa$(EXE_EXT) $(GEM_DIR)/ledger.gem $(BIN_DIR)/ledger-run$(EXE_EXT) $(BIN_DIR)/ledger-fixture-check$(EXE_EXT) $(patsubst apps/ledger/tests/%.c,$(BIN_DIR)/test_%$(EXE_EXT),$(wildcard apps/ledger/tests/*.c)): $(LEDGER_CONFIG_PARSER) $(LEDGER_BUILTIN_BUNDLE)

# Ledger's in-process Appwrite provider uses system HTTPS, not a Python subprocess.
# Only Ledger links these libraries. macOS ships CommonCrypto. Linux and
# Windows use OpenSSL for hashes and the Windows client also uses its RNG.
LEDGER_CLOUD_LINK = -lcurl $(if $(filter Darwin,$(UNAME_S)),,-lcrypto) $(if $(IS_WIN),-ladvapi32)
LEDGER_CLOUD_TARGETS = $(BIN_DIR)/ledger$(EXE_EXT) $(BIN_DIR)/ledger-qa$(EXE_EXT) $(GEM_DIR)/ledger.gem $(BIN_DIR)/ledger-fixture-check$(EXE_EXT) $(patsubst apps/ledger/tests/%.c,$(BIN_DIR)/test_%$(EXE_EXT),$(wildcard apps/ledger/tests/*.c))
LIBS += $(if $(filter $(LEDGER_CLOUD_TARGETS),$@),$(LEDGER_CLOUD_LINK))

$(BIN_DIR)/ledger-fixture-check$(EXE_EXT) $(BIN_DIR)/test_ledger_test$(EXE_EXT): apps/ledger/tests/fixtures/issued_original_fixture.h

$(BIN_DIR)/ledger-fixture-check$(EXE_EXT): $(LEDGER_EXECUTOR_HEADER) $(GENERATED_DIR)/apps/ledger/executor_lua.h $(LEDGER_API_HEADER) $(GENERATED_DIR)/apps/ledger/ledger.h $(call app_srcs,ledger) $(LEDGER_CATALOG)

$(GENERATED_DIR)/apps/ledger/service_jurisdictions.h: docs/business-platform-api.json tools/company_jurisdictions.py
	python3 -IB tools/company_jurisdictions.py c $@
$(BIN_DIR)/ledger-run$(EXE_EXT): $(GENERATED_DIR)/apps/ledger/executor_lua.h $(GENERATED_DIR)/apps/ledger/service_jurisdictions.h
$(BIN_DIR)/ledger-run$(EXE_EXT): $(LEDGER_API_HEADER) $(GENERATED_DIR)/apps/ledger/ledger.h $(call app_srcs,ledger) $(LEDGER_CATALOG)
$(BIN_DIR)/ledger$(EXE_EXT) $(BIN_DIR)/ledger-qa$(EXE_EXT) $(GEM_DIR)/ledger.gem $(patsubst apps/ledger/tests/%.c,$(BIN_DIR)/test_%$(EXE_EXT),$(wildcard apps/ledger/tests/*.c)): $(LEDGER_API_HEADER) $(LEDGER_CATALOG)
share: $(LEDGER_CATALOG)

LEDGER_ASSISTANT_VOCABULARY = $(GENERATED_DIR)/apps/ledger/assistant/vocabulary.lua
$(LEDGER_ASSISTANT_VOCABULARY): $(wildcard apps/ledger/share/addons/assistant/vocabulary/*.xml) apps/ledger/share/addons/assistant/vocabulary tools/generate_assistant_vocabulary.py
	python3 tools/generate_assistant_vocabulary.py apps/ledger/share/addons/assistant/vocabulary --lua $@
share: $(LEDGER_ASSISTANT_VOCABULARY)

# ── Platform submodule ───────────────────────────────────────────────────
platform: $(PLATFORM_LIB)

$(PLATFORM_LIB): $(PLATFORM_SRCS) | $(LIB_DIR)
	@echo "PLATFORM"
	@$(MAKE) -B -s -C $(PLATFORM_DIR) OUTDIR=$(abspath $(LIB_DIR)) ARCH="$(ARCH)"

# ── Shared assets ────────────────────────────────────────────────────────
# Optional original Pencil Test coloring pack; never copied to the checkout.
export PENCILTEST_EXAMPLE_DIR
# Optional published Comics book for developer builds; mandatory in packages.
export COMICS_BOOK_DIR
HELP_APPS = $(notdir $(patsubst %/help/,%,$(dir $(wildcard $(APPS)/*/help/book.xml))))
HELP_BOOKS = $(foreach app,$(HELP_APPS),$(SHARE_DIR)/$(app)/$(app).ohlp)

define help_book
$(SHARE_DIR)/$(1)/$(1).ohlp: $$(wildcard $(APPS)/$(1)/help/*) $(APPS)/$(1)/help tools/pack_help.py
	@mkdir -p $$(@D)
	python3 tools/pack_help.py $(APPS)/$(1)/help/book.xml $$@
endef
$(foreach app,$(HELP_APPS),$(eval $(call help_book,$(app))))

share: $(HELP_BOOKS) | $(SHARE_DIR)
	@mkdir -p $(SHARE_DIR)/orion
	@cp -R share/. $(SHARE_DIR)/orion/
	@rm -f $(SHARE_DIR)/orion/fonts/NotoSans-Regular.ttf $(SHARE_DIR)/orion/fonts/NotoSans-Medium.ttf $(SHARE_DIR)/orion/fonts/NotoSans-OFL.txt
	@mkdir -p $(SHARE_DIR)/orion/themes
	@cp orion/themes/*.css $(SHARE_DIR)/orion/themes/
	@for dir in $(APPS)/*/share; do \
	  [ -d "$$dir" ] || continue; \
	  name=$$(basename $$(dirname "$$dir")); \
	  mkdir -p $(SHARE_DIR)/$$name; \
	  cp -R $$dir/. $(SHARE_DIR)/$$name/; \
	done
	@for dir in $(APPS)/*/*/share; do \
	  [ -d "$$dir" ] || continue; \
	  variant=$$(basename $$(dirname "$$dir")); name=$$(basename $$(dirname $$(dirname "$$dir"))); \
	  mkdir -p $(SHARE_DIR)/$$name/$$variant; \
	  cp -R $$dir/. $(SHARE_DIR)/$$name/$$variant/; \
	done
	@python3 -I tools/penciltest_examples.py "$(SHARE_DIR)/imageeditor/penciltest"
	@python3 -I tools/comics_book.py "$(SHARE_DIR)/comics"
	@python3 -I $(APPS)/ledger/tools/prune_staged_profiles.py "$(SHARE_DIR)" "$(APPS)/ledger/share/configurations"
	@# Clean stale metadata only for the current bundled profiles when upgrading an existing build tree.
	@for profile in $(APPS)/ledger/share/configurations/*/configuration.lua; do \
	  code=$$(basename "$$(dirname "$$profile")"); rm -f "$(SHARE_DIR)/ledger/configurations/$$code/configuration.xml"; \
	done
	@cp $(APPS)/ledger/appwrite/normalized/client.lua $(SHARE_DIR)/ledger/appwrite-v5-client.lua
	@cp $(APPS)/ledger/appwrite/normalized/schema.json $(SHARE_DIR)/ledger/appwrite-v5-schema.json
	@rm -f $(SHARE_DIR)/ledger/appwrite.lua $(SHARE_DIR)/ledger/ledger_appwrite_schema.json $(SHARE_DIR)/ledger/ledger_appwrite_schema_v3.json
	@cp $(LEDGER_ASSISTANT_VOCABULARY) $(SHARE_DIR)/ledger/addons/assistant/vocabulary.lua
	@mkdir -p $(SHARE_DIR)/ledger/tools/vendor/onecreader
	@cp $(APPS)/ledger/tools/inspect_1cd.py $(APPS)/ledger/tools/onecd_*.py $(SHARE_DIR)/ledger/tools/
	@cp $(APPS)/ledger/tools/vendor/onecreader/*.py $(APPS)/ledger/tools/vendor/onecreader/LICENSE $(SHARE_DIR)/ledger/tools/vendor/onecreader/

.PHONY: comics-release-check
comics-release-check:
	python3 -I tools/comics_book.py --check

# ── Core libraries ───────────────────────────────────────────────────────
library: $(CORE_LIBS)

$(KERNEL_LIB): orion/math/math3d.h
CORE_HEADERS = $(wildcard vendor/gl_shader/*.[ch]) $(wildcard orion/*.h orion/user/*.h orion/kernel/*.h orion/commctl/*.h orion/commdlg/*.h orion/script/*.h)

# unity_lib <name> <srcs> <lib-deps> <extra-cflags> <link-libs>
# The sources are #included into a single translation unit fed via stdin.
define unity_lib
$(LIB_DIR)/lib$(1).$(LIB_EXT): $(2) $(3) $(PLATFORM_LIB) $(CORE_HEADERS) $(FREETYPE_LIB) $(IMAGE_LIB) | $(LIB_DIR)
	@echo "LIB     $$@"
	@printf '%s\n' $(sort $(2)) | sed 's/.*/\#include "&"/' | \
	    $(CC) $(CFLAGS) $(LIB_FLAGS) $(call lib_id_flags,$(1)) $(4) -x c -o $$@ - \
        $(LDFLAGS) $$(RPATH_FLAGS) $(5) $(PLATFORM_LDFLAGS) $(LIBS) $$(IMPLIB_FLAGS)
endef

# libuser already carries commdlg's dialog runtime (event.c ends dialogs); the
# message box joins it, as MessageBox lives in user32, so controls can use it.
USER_SRCS = $(filter-out orion/user/dialog.c orion/user/component_registry.c,$(wildcard orion/user/*.c)) \
            orion/commdlg/msgbox.c

ifeq ($(UNAME_S),Darwin)
$(BUILD_DIR)/%_apple.o: orion/kernel/%_apple.m $(wildcard orion/kernel/*.h) | $(BUILD_DIR)
	$(CC) $(CFLAGS) -fblocks -c $< -o $@
endif
$(eval $(call unity_lib,kernel,$(wildcard orion/kernel/*.c),$(KERNEL_INPUT_OBJ),,$(if $(KERNEL_INPUT_OBJ),-x none $(KERNEL_INPUT_OBJ) -lobjc)))
CFLAGS += -I$(GENERATED_DIR)
$(eval $(call unity_lib,user,$(USER_SRCS),$(COMMDLG_LIB) $(KERNEL_LIB),,-lcommdlg -lkernel))
$(eval $(call unity_lib,commctl,$(wildcard orion/commctl/*.c),$(USER_LIB) $(KERNEL_LIB),-Icomponents,-luser -lkernel))
# Lua add-ons: runtime .orion forms driven by a script (orion/script/script.h).
$(eval $(call unity_lib,script,$(wildcard orion/script/*.c),$(COMMCTL_LIB) $(USER_LIB) $(KERNEL_LIB) $(filter $(GENERATED_DIR)/orion/%,$(CGEN_HEADERS)) $(SCRIPT_METADATA),,-lcommctl -luser -lkernel))

# commdlg is built by its own makefile as a static library
$(COMMDLG_LIB): orion/commdlg/Makefile $(wildcard orion/commdlg/*.c) $(CORE_HEADERS) | $(LIB_DIR)
	@echo "LIB     $@"
	@$(MAKE) -C orion/commdlg CC="$(CC)" CFLAGS="$(CFLAGS) -I$(abspath .)" \
	    OBJDIR="$(abspath $(BUILD_DIR)/commdlg)" ARCHIVE="$(abspath $@)"

# ── Examples, plugins, phony apps ────────────────────────────────────────
apps: share $(EXAMPLE_BINS) $(COMPONENT_PLUGIN_BINS) $(PHONY_APP_BINS)

plugins: $(COMPONENT_PLUGIN_BINS)

# A narrower goal (make test, make ledger, make library) relinks the core
# libraries without touching the other executables already in $(BIN_DIR), which
# then load libraries whose structures no longer match theirs and crash. Every
# build goal therefore also brings the already-built apps and runtime tools up
# to date. Goals that apps themselves depend on (shared assets, libraries,
# generated headers, orionc, cgen) are left out so the refresh cannot form a cycle.
LINKED_BINS      = $(EXAMPLE_BINS) $(PHONY_APP_BINS) $(BIN_DIR)/doom-ed$(EXE_EXT) $(patsubst tools/%.c,$(BIN_DIR)/%$(EXE_EXT),$(TOOLS_SRCS))
BUILT_APP_BINS   = $(filter-out $(MAKECMDGOALS),$(wildcard $(LINKED_BINS)))
NO_REFRESH_GOALS = clean help share install% ipad% tvos% android% mac-deploy mac-ledger-sandbox-smoke mac-notarize list-devices app-source check-lua launch-check .launch-check-database refresh-built-apps
NO_REFRESH_FILES = $(filter-out $(LINKED_BINS) $(TEST_BINS),$(filter $(BUILD_DIR)/%,$(MAKECMDGOALS)))
REFRESH_GOALS    = $(filter-out $(NO_REFRESH_GOALS) $(NO_REFRESH_FILES),$(MAKECMDGOALS))
.PHONY: refresh-built-apps
refresh-built-apps: $(BUILT_APP_BINS)
$(REFRESH_GOALS): | refresh-built-apps

# Scener's SDK: what plugins include and the library they link. See apps/scener/sdk/README.md.
SCENER_SDK_HEADERS = $(wildcard $(APPS)/scener/sdk/include/scener/*.h) orion/math/math3d.h
SCENER_SDK_OBJS = $(patsubst $(APPS)/scener/sdk/lib/%.c,$(BUILD_DIR)/scener-sdk/%.o,$(wildcard $(APPS)/scener/sdk/lib/*.c))
SCENER_SDK_LIB = $(BUILD_DIR)/scener-sdk/libscenersdk.a
$(BUILD_DIR)/scener-sdk/%.o: $(APPS)/scener/sdk/lib/%.c $(SCENER_SDK_HEADERS)
	@mkdir -p $(@D)
	@$(CC) $(CFLAGS) -fPIC -fvisibility=hidden -c $< -o $@
$(SCENER_SDK_LIB): $(SCENER_SDK_OBJS)
	@printf '%-8s%s\n' SDK "$@"
	@$(AR) rcs $@ $^

# Scener exporter plugins: one shared library per apps/scener/exporters/<id>/export_<id>.c.
SCENER_EXPORTER_DIR  = $(BUILD_DIR)/exporters
SCENER_EXPORTER_LIBS = $(foreach s,$(wildcard $(APPS)/scener/exporters/*/export_*.c),$(SCENER_EXPORTER_DIR)/$(basename $(notdir $(s))).$(LIB_EXT))

.SECONDEXPANSION:
$(SCENER_EXPORTER_DIR)/%.$(LIB_EXT): $$(wildcard $(APPS)/scener/exporters/*/%.c) $(SCENER_SDK_HEADERS)
	@mkdir -p $(@D)
	@printf '%-8s%s\n' EXPORT "$@"
	@$(CC) $(CFLAGS) $(LIB_FLAGS) -o $@ $< -lm

exporters: $(SCENER_EXPORTER_LIBS)

SCENER_GENERATOR_DIR = $(BUILD_DIR)/generators
SCENER_GENERATOR_LIBS = $(foreach s,$(wildcard $(APPS)/scener/generators/*/generate_*.c),$(SCENER_GENERATOR_DIR)/$(basename $(notdir $(s))).$(LIB_EXT))

$(SCENER_GENERATOR_DIR)/generate_foliage.$(LIB_EXT): orion/math/math3d.h
$(SCENER_GENERATOR_DIR)/%.$(LIB_EXT): $$(wildcard $(APPS)/scener/generators/*/%.c) $(SCENER_SDK_HEADERS)
	@mkdir -p $(@D)
	@printf '%-8s%s\n' GENERATE "$@"
	@$(CC) $(CFLAGS) $(LIB_FLAGS) -o $@ $< -lm

.PHONY: generators
generators: $(SCENER_GENERATOR_LIBS)

# Model plugins: apps/scener/models/<id>/model_<id>.c, free of Orion. Panels: apps/scener/panels/<id>/panel_<id>.c, which use it.
SCENER_MODEL_DIR  = $(BUILD_DIR)/models
SCENER_MODEL_LIBS = $(foreach s,$(wildcard $(APPS)/scener/models/*/model_*.c),$(SCENER_MODEL_DIR)/$(basename $(notdir $(s))).$(LIB_EXT))
SCENER_PANEL_DIR  = $(BUILD_DIR)/panels
SCENER_PANEL_LIBS = $(foreach s,$(wildcard $(APPS)/scener/panels/*/panel_*.c),$(SCENER_PANEL_DIR)/$(basename $(notdir $(s))).$(LIB_EXT))

$(SCENER_MODEL_DIR)/%.$(LIB_EXT): $$(wildcard $(APPS)/scener/models/*/%.c) $$(wildcard $(APPS)/scener/models/$$(patsubst model_%,%,$$*)/*.h) $(SCENER_SDK_HEADERS) $(SCENER_SDK_LIB)
	@mkdir -p $(@D)
	@printf '%-8s%s\n' MODEL "$@"
	@$(CC) $(CFLAGS) $(LIB_FLAGS) -o $@ $< $(SCENER_SDK_LIB) -lm $(LIBXML_LIBS)

$(BIN_DIR)/humanoid$(EXE_EXT): $(APPS)/scener/tools/humanoid.c $(wildcard $(APPS)/scener/models/humanoid/*) $(SCENER_SDK_HEADERS) $(SCENER_SDK_LIB)
	@mkdir -p $(@D)
	@printf '%-8s%s\n' BIN "$@"
	@$(CC) $(CFLAGS) -o $@ $< $(SCENER_SDK_LIB) -lm $(LIBXML_LIBS)

# Generated references: the SDK from its headers, the humanoid file from its schema.
define scener_docs
	@python3 $(APPS)/scener/sdk/help/generate.py $(1)
	@$(BIN_DIR)/humanoid$(EXE_EXT) --format > $(1)/humanoid-format.md
endef
.PHONY: scener-docs scener-docs-check
scener-docs: $(BIN_DIR)/humanoid$(EXE_EXT)
	$(call scener_docs,$(APPS)/scener/sdk/help)
scener-docs-check: $(BIN_DIR)/humanoid$(EXE_EXT)
	@mkdir -p $(BUILD_DIR)/scener-docs
	$(call scener_docs,$(BUILD_DIR)/scener-docs)
	@for f in $(BUILD_DIR)/scener-docs/*.md; do cmp -s $$f $(APPS)/scener/sdk/help/$$(basename $$f) || { echo "FAIL $$(basename $$f) is out of date: run make scener-docs"; exit 1; }; done

.PHONY: humanoid
humanoid: $(BIN_DIR)/humanoid$(EXE_EXT)

# The character reads JPEG drawings with the library's own sources, so it stays free of Orion too.
# Optimised in every build, for it measures the whole drawing.
CHARACTER_JPEG = $(JPEG_COMPONENTS:%=$(BUILD_DIR)/image-deps/jpeg/%.o)
$(SCENER_MODEL_DIR)/model_character.$(LIB_EXT): $(wildcard $(APPS)/scener/models/character/*) $(SCENER_SDK_HEADERS) $(CHARACTER_JPEG)
	@mkdir -p $(@D)
	@printf '%-8s%s\n' MODEL "$@"
	@$(CC) $(CFLAGS) -O2 $(LIB_FLAGS) -o $@ $(APPS)/scener/models/character/model_character.c $(CHARACTER_JPEG) -lm $(LIBXML_LIBS)

$(BIN_DIR)/character_check$(EXE_EXT): $(APPS)/scener/tools/character/check.c $(wildcard $(APPS)/scener/models/character/*) $(CHARACTER_JPEG) orion/user/image.c $(IMAGE_LIB)
	@mkdir -p $(@D)
	@printf '%-8s%s\n' CHECK "$@"
	@$(CC) $(CFLAGS) -O2 -o $@ $(APPS)/scener/tools/character/check.c orion/user/image.c $(CHARACTER_JPEG) $(IMAGE_LIB) -lm $(LIBXML_LIBS)

$(BIN_DIR)/character_measurements$(EXE_EXT): $(APPS)/scener/tests/character/measurements.c $(wildcard $(APPS)/scener/models/character/*) $(CHARACTER_JPEG) $(IMAGE_LIB)
	@mkdir -p $(@D)
	@printf '%-8s%s\n' MEASURE "$@"
	@$(CC) $(CFLAGS) -O2 -o $@ $< $(CHARACTER_JPEG) $(IMAGE_LIB) -lm $(LIBXML_LIBS)

$(BIN_DIR)/character_workflow$(EXE_EXT): $(APPS)/scener/tools/character/workflow.c $(wildcard $(APPS)/scener/models/character/*) $(CGLTF_OBJ)
	@mkdir -p $(@D)
	@printf '%-8s%s\n' WORKFLOW "$@"
	@$(CC) $(CFLAGS) -Wno-unused-function -O2 -o $@ $< $(CGLTF_OBJ) $(LIBXML_LIBS)

$(BIN_DIR)/character_export$(EXE_EXT): $(APPS)/scener/tools/character/export.c $(APPS)/scener/models/character/model_character.c $(wildcard $(APPS)/scener/models/character/*) $(SCENER_SDK_HEADERS) $(CHARACTER_JPEG) orion/user/image.c $(IMAGE_LIB)
	@mkdir -p $(@D)
	@printf '%-8s%s\n' EXPORT "$@"
	@$(CC) $(CFLAGS) -O2 -o $@ $(APPS)/scener/tools/character/export.c $(APPS)/scener/models/character/model_character.c orion/user/image.c $(CHARACTER_JPEG) $(IMAGE_LIB) -lm $(LIBXML_LIBS)

$(BIN_DIR)/character_draft$(EXE_EXT): $(APPS)/scener/tools/character/draft.c $(wildcard $(APPS)/scener/models/character/*) $(CHARACTER_JPEG) orion/user/image.c $(IMAGE_LIB)
	@mkdir -p $(@D)
	@printf '%-8s%s\n' DRAFT "$@"
	@$(CC) $(CFLAGS) -O2 -o $@ $< orion/user/image.c $(CHARACTER_JPEG) $(IMAGE_LIB) -lm $(LIBXML_LIBS)

$(BIN_DIR)/character_rig$(EXE_EXT): $(APPS)/scener/tools/character/rig_base.c $(APPS)/scener/tools/character/origin_map.h $(APPS)/scener/models/character/hand_relief.h $(APPS)/scener/models/character/make.h $(APPS)/scener/models/character/portrait.h $(APPS)/scener/models/character/mesh.h $(APPS)/scener/models/character/spec.h $(APPS)/scener/models/character/spec_xml.h
	@mkdir -p $(@D)
	@printf '%-8s%s\n' RIG "$@"
	@$(CC) $(CFLAGS) -O2 -o $@ $< -framework CoreFoundation -lm $(LIBXML_LIBS)

$(BIN_DIR)/character_validate$(EXE_EXT): $(APPS)/scener/tools/character/validate.swift
	@mkdir -p $(@D)
	@printf '%-8s%s\n' VALIDATE "$@"
	@swiftc -module-cache-path $(BUILD_DIR)/swift-module-cache -O $< -o $@

CHARACTER_RIG_OUT ?= $(BUILD_DIR)/characters/rig.bin
CHARACTER_BASE_OUT ?= $(BUILD_DIR)/characters/base-native.bin

$(SCENER_PANEL_DIR)/panel_character.$(LIB_EXT): $(APPS)/scener/models/character/spec_xml_write.h $(APPS)/scener/models/character/spec_xml.h

$(SCENER_PANEL_DIR)/%.$(LIB_EXT): $$(wildcard $(APPS)/scener/panels/*/%.c) $(SCENER_SDK_HEADERS) $(wildcard orion/*.h orion/*/*.h) $(CORE_LIBS)
	@mkdir -p $(@D)
	@printf '%-8s%s\n' PANEL "$@"
	@$(CC) $(CFLAGS) $(LIB_FLAGS) -o $@ $< $(LDFLAGS) $(CORE_LDLIBS) $(PLATFORM_LDFLAGS) $(RPATH_FLAGS) $(LIBS)

.PHONY: models panels character-meshes character-export character-draft character-rig character-rig-check character-base character-base-check character-measurements character-origin-map-test
models: $(SCENER_MODEL_LIBS)
panels: $(SCENER_PANEL_LIBS)
character-export: $(BIN_DIR)/character_export$(EXE_EXT)
character-draft: $(BIN_DIR)/character_draft$(EXE_EXT)
character-rig: $(BIN_DIR)/character_rig$(EXE_EXT)
	@test -n "$(CHARACTER_POSES)" || { echo 'set CHARACTER_POSES to Harbor District poses.plist' >&2; exit 2; }
	@mkdir -p "$(dir $(CHARACTER_RIG_OUT))"
	@$(BIN_DIR)/character_rig$(EXE_EXT) --poses "$(CHARACTER_POSES)" --out "$(CHARACTER_RIG_OUT)"
character-rig-check: character-rig $(BIN_DIR)/character_validate$(EXE_EXT)
	@$(BIN_DIR)/character_validate$(EXE_EXT) rig "$(CHARACTER_RIG_OUT)" "$(CHARACTER_POSES)"
character-base: $(BIN_DIR)/character_rig$(EXE_EXT)
	@test -n "$(CHARACTER_POSES)" -a -n "$(CHARACTER_FIT_INPUTS)" -a -n "$(CHARACTER_PORTRAIT)" -a -n "$(CHARACTER_LAYOUT)" -a -n "$(CHARACTER_DIR)" -a -n "$(CHARACTER_NAME)" || { echo 'set CHARACTER_POSES, CHARACTER_FIT_INPUTS, CHARACTER_PORTRAIT, CHARACTER_LAYOUT, CHARACTER_DIR and CHARACTER_NAME' >&2; exit 2; }
	@mkdir -p "$(dir $(CHARACTER_BASE_OUT))"
	@$(BIN_DIR)/character_rig$(EXE_EXT) --poses "$(CHARACTER_POSES)" --fits "$(CHARACTER_FIT_INPUTS)" --portrait "$(CHARACTER_PORTRAIT)" --layout "$(CHARACTER_LAYOUT)" --characters "$(CHARACTER_DIR)" --character "$(CHARACTER_NAME)" --out "$(CHARACTER_BASE_OUT)"
character-base-check: character-base $(BIN_DIR)/character_validate$(EXE_EXT)
	@$(BIN_DIR)/character_validate$(EXE_EXT) base "$(CHARACTER_BASE_OUT)"

# Meshes of the cast, kept outside Git: drawings and specifications in characters/, everything built in build/.
CHARACTER_HOME ?= $(HOME)/Documents/HarborCharacters
CHARACTER_MESHES = $(CHARACTER_HOME)/build/meshes
CHARACTER_BODY = $(CHARACTER_HOME)/build/characters/base.bin
CHARACTER_MESH_TOOLS = $(addprefix $(BIN_DIR)/character_,$(addsuffix $(EXE_EXT),check export workflow))
character-meshes: $(CHARACTER_MESH_TOOLS)
	@names=$$($(BIN_DIR)/character_workflow$(EXE_EXT) list --characters "$(CHARACTER_HOME)/characters") || exit; \
	$(MAKE) --no-print-directory $$(printf '$(CHARACTER_MESHES)/%s/Build.sha256 ' $$names)
$(CHARACTER_MESHES)/%/Build.sha256: $(CHARACTER_HOME)/characters/%.xml $(CHARACTER_HOME)/characters/%.jpg $(CHARACTER_BODY) $(CHARACTER_MESH_TOOLS)
	@mkdir -p $(@D)
	@printf '%-8s%s\n' MESH "$*"
	@$(BIN_DIR)/character_check$(EXE_EXT) --characters $(CHARACTER_HOME)/characters --body $(CHARACTER_BODY) --out $(CHARACTER_MESHES) $*
	@$(BIN_DIR)/character_export$(EXE_EXT) --characters $(CHARACTER_HOME)/characters --body $(CHARACTER_BODY) --out $(@D) $*
	@$(BIN_DIR)/character_workflow$(EXE_EXT) stamp --characters $(CHARACTER_HOME)/characters --body $(CHARACTER_BODY) --out $(CHARACTER_MESHES) $*
	@$(BIN_DIR)/character_workflow$(EXE_EXT) review --characters $(CHARACTER_HOME)/characters --body $(CHARACTER_BODY) --out $(CHARACTER_MESHES) $*

character-measurements: $(BIN_DIR)/character_measurements$(EXE_EXT)
character-origin-map-test:
	@mkdir -p $(BIN_DIR)
	@$(CC) $(CFLAGS) -O2 -o $(BIN_DIR)/character_origin_map_test$(EXE_EXT) $(APPS)/scener/tools/character/origin_map_test.c
	@$(BIN_DIR)/character_origin_map_test$(EXE_EXT)
scener: $(BIN_DIR)/scener$(EXE_EXT) exporters generators models panels humanoid

# Launch localized Ledger demos: make run-ledger-ru / make run-ledger-de.
# A fresh infobase loads and posts the configuration's original demo documents.
.PHONY: run-ledger-ru run-ledger-de
run-ledger-ru run-ledger-de: run-ledger-%: $(BIN_DIR)/ledger-qa$(EXE_EXT) share
	@set -e; \
	  sample_dir=$$(mktemp -d "$${TMPDIR:-/tmp}/orion-ledger-$*-XXXXXX"); \
	  printf 'Ledger demo data: %s\n' "$$sample_dir"; \
	  "$(BIN_DIR)/ledger-qa$(EXE_EXT)" --config $*-2026 --lang $* --data "$$sample_dir"

INSTALL_BINS = $(EXAMPLE_BINS) $(PHONY_APP_BINS) $(filter-out $(BIN_DIR)/ledger-fixture-check$(EXE_EXT),$(TOOLS_BINS))
INSTALL_RUNTIME_LIBS = $(KERNEL_LIB) $(USER_LIB) $(COMMCTL_LIB) $(COMMDLG_LIB) $(SCRIPT_LIB) $(PLATFORM_LIB)
INSTALL_GEMS = $(if $(IS_WIN),,$(GEM_BINS) $(PHONY_APP_GEMS))

install: all exporters generators models panels
	@echo "INSTALL $(DESTDIR)$(PREFIX)"
	@$(INSTALL) -d "$(DESTDIR)$(PREFIX)/bin" "$(DESTDIR)$(PREFIX)/lib" \
	    "$(DESTDIR)$(PREFIX)/include/vendor/gl_shader" "$(DESTDIR)$(PREFIX)/include/orion" "$(DESTDIR)$(PREFIX)/include/platform" \
	    "$(DESTDIR)$(PREFIX)/lib/orion/gems" "$(DESTDIR)$(PREFIX)/share" \
	    "$(DESTDIR)$(PREFIX)/share/doc/orion"
	@$(INSTALL) -m 755 $(INSTALL_BINS) "$(DESTDIR)$(PREFIX)/bin/"
	@$(INSTALL) -m 755 $(INSTALL_RUNTIME_LIBS) $(COMPONENT_PLUGIN_BINS) "$(DESTDIR)$(PREFIX)/lib/"
	@$(INSTALL) -d "$(DESTDIR)$(PREFIX)/lib/scener/generators"
	@$(INSTALL) -m 755 $(SCENER_GENERATOR_LIBS) "$(DESTDIR)$(PREFIX)/lib/scener/generators/"
	@$(INSTALL) -d "$(DESTDIR)$(PREFIX)/lib/scener/models" "$(DESTDIR)$(PREFIX)/lib/scener/panels"
	@$(INSTALL) -m 755 $(SCENER_MODEL_LIBS) "$(DESTDIR)$(PREFIX)/lib/scener/models/"
	@$(INSTALL) -m 755 $(SCENER_PANEL_LIBS) "$(DESTDIR)$(PREFIX)/lib/scener/panels/"
	@$(INSTALL) -d "$(DESTDIR)$(PREFIX)/lib/scener/exporters"
	@$(INSTALL) -m 755 $(SCENER_EXPORTER_LIBS) "$(DESTDIR)$(PREFIX)/lib/scener/exporters/"
	@find orion -type f -name '*.h' | while IFS= read -r file; do \
	  dest="$(DESTDIR)$(PREFIX)/include/$$file"; \
	  $(INSTALL) -d "$$(dirname "$$dest")"; \
	  $(INSTALL) -m 644 "$$file" "$$dest"; \
	done
	@$(INSTALL) -m 644 vendor/gl_shader/gl_shader.h vendor/gl_shader/gl_shader.c vendor/gl_shader/LICENSE "$(DESTDIR)$(PREFIX)/include/vendor/gl_shader/"
	@$(INSTALL) -m 644 platform/platform.h platform/events.h "$(DESTDIR)$(PREFIX)/include/platform/"
	@if [ -n "$(INSTALL_GEMS)" ]; then \
	  $(INSTALL) -m 755 $(INSTALL_GEMS) "$(DESTDIR)$(PREFIX)/lib/orion/gems/"; \
	fi
	@cp -R "$(SHARE_DIR)/." "$(DESTDIR)$(PREFIX)/share/"
	@$(INSTALL) -d "$(DESTDIR)$(PREFIX)/share/scener/share"
	@# The prefab aliases point into the source-only characters tree.
	@cp -R "$(APPS)/scener/scenes" "$(APPS)/scener/mocap" "$(DESTDIR)$(PREFIX)/share/scener/"
	@cp -RL "$(APPS)/scener/prefabs" "$(DESTDIR)$(PREFIX)/share/scener/"
	@cp -R "$(APPS)/scener/share/screens" "$(DESTDIR)$(PREFIX)/share/scener/share/"
	@find . -maxdepth 1 -type f -name '*.md' | while IFS= read -r file; do \
	  $(INSTALL) -m 644 "$$file" "$(DESTDIR)$(PREFIX)/share/doc/orion/$${file#./}"; \
	done
	@$(INSTALL) -m 644 packaging/README.md "$(DESTDIR)$(PREFIX)/share/doc/orion/package-manager.md"
	@cp -R docs "$(DESTDIR)$(PREFIX)/share/doc/orion/"
	@find apps -type f -name '*.md' | while IFS= read -r file; do \
	  dest="$(DESTDIR)$(PREFIX)/share/doc/orion/$$file"; \
	  $(INSTALL) -d "$$(dirname "$$dest")"; \
	  $(INSTALL) -m 644 "$$file" "$$dest"; \
	done

# Git Client runs launch targets in the Terminal app's TerminalView, loaded from its plugin.
$(BIN_DIR)/gitclient$(EXE_EXT) $(GEM_DIR)/gitclient.gem: | $(LIB_DIR)/terminal_components.$(LIB_EXT)

ifeq ($(UNAME_S)-$(GITCLIENT_APP_STORE),Darwin-1)
$(BUILD_DIR)/gitclient_access.o: apps/gitclient/mac_access.m | $(BUILD_DIR)
	@$(CC) $(CFLAGS) -fobjc-arc -c $< -o $@
$(BIN_DIR)/gitclient: $(BUILD_DIR)/gitclient_access.o
$(BIN_DIR)/gitclient: CFLAGS_EXAMPLE += -DGITCLIENT_APP_STORE=1
$(BIN_DIR)/gitclient: LDFLAGS_EXAMPLE += -x none $(BUILD_DIR)/gitclient_access.o -framework Foundation
endif

# Individual phony-app convenience targets (e.g. "make penciltest").
$(foreach a,$(PHONY_APP_NAMES),$(eval $(a): $(BIN_DIR)/$(a)$(EXE_EXT)))

$(LIB_DIR)/%_components.$(LIB_EXT): $$(wildcard $(APPS)/$$*/$(COMPS)/*.c) $(CORE_LIBS) $(GENERATED_HEADERS) | $(LIB_DIR)
	@echo "PLUGIN  $@"
	@$(CC) $(CFLAGS) $(LIB_FLAGS) $(component_id_flags) -I. -I$(APPS)/$* -I$(APPS)/$*/$(COMPS) -o $@ $(wildcard $(APPS)/$*/$(COMPS)/*.c) \
	    $(LDFLAGS) $(CORE_LDLIBS) $(PLATFORM_LDFLAGS) $(RPATH_FLAGS) $(LIBS)

$(EXAMPLE_BINS) $(PHONY_APP_BINS): $(BIN_DIR)/%$(EXE_EXT): tools/app_sources.mk $(CORE_LIBS) $(GENERATED_HEADERS) | $(BIN_DIR) share
	@printf '%-8s%s\n' '$(if $(PHONY_APPS_SRC_$*),PHONY,BIN)' "$@"
	@{ $(call unity_tu,$(call appdir,$*)); } | \
	    $(CC) $(CFLAGS) $(if $(filter scener,$*),$(SCENER_RELEASE_OPT)) $(CFLAGS_EXAMPLE) $(PHONY_APPS_CFLAGS_$*) $(call app_theme_cflags,$*) $(app_inc) -x c -o $@ - \
	    $(LDFLAGS_EXAMPLE) $(app_libs)

# The mode file makes flag changes visible to make even when source timestamps
# are unchanged. The check is portable to the older make and shell versions used
# by Windows builds, and only the Scener executable depends on it.
.PHONY: scener-release-mode-force
$(BUILD_DIR)/.scener-release-mode: scener-release-mode-force | $(BUILD_DIR)
	@mode='$(SCENER_RELEASE)'; if test ! -f $@ || test "$$(cat $@)" != "$$mode"; then printf '%s\n' "$$mode" > $@; fi
$(BIN_DIR)/scener$(EXE_EXT): $(BUILD_DIR)/.scener-release-mode

ifeq ($(UNAME_S)-$(GROOVE_USE_SHINE),Darwin-1)
$(BUILD_DIR)/groove_share.o: apps/groove/share_song_apple.m | $(BUILD_DIR)
	@$(CC) $(CFLAGS) -fblocks -c $< -o $@
$(BIN_DIR)/groove: $(BUILD_DIR)/groove_share.o
$(BIN_DIR)/groove: CFLAGS_EXAMPLE += -DGROOVE_SHARE_LINKS=1
$(BIN_DIR)/groove: LDFLAGS_EXAMPLE += -x none $(BUILD_DIR)/groove_share.o -framework Foundation
endif

# Explicit development/CI fixture UI only. It is not in apps, gems, tools,
# INSTALL_BINS or distribution package targets.
$(BIN_DIR)/ledger-qa$(EXE_EXT): $(BIN_DIR)/%$(EXE_EXT): tools/app_sources.mk $(call app_srcs,ledger) $(CORE_LIBS) $(GENERATED_HEADERS) | $(BIN_DIR) share
	@printf '%-8s%s\n' 'QA' "$@"
	@{ $(call unity_tu,$(call appdir,$*)); } | \
	    $(CC) $(CFLAGS) $(CFLAGS_EXAMPLE) -DLEDGER_LOCAL_QA=1 $(call app_theme_cflags,$*) $(app_inc) -x c -o $@ - \
	    $(LDFLAGS_EXAMPLE) $(app_libs)

# Ledger's native launcher identity uses the same artwork on every platform.
ifeq ($(IS_WIN),1)
WINDRES ?= windres
$(BUILD_DIR)/ledger-icon.o: apps/ledger/icon.rc apps/ledger/share/icon.ico
	@mkdir -p "$(@D)"
	$(WINDRES) -I apps/ledger -i $< -o $@
$(BIN_DIR)/ledger$(EXE_EXT): $(BUILD_DIR)/ledger-icon.o
$(BIN_DIR)/ledger$(EXE_EXT): LDFLAGS_EXAMPLE += -x none $(BUILD_DIR)/ledger-icon.o
endif

ifeq ($(UNAME_S),Linux)
.PHONY: install-ledger-desktop
install: install-ledger-desktop
install-ledger-desktop:
	@$(INSTALL) -d "$(DESTDIR)$(PREFIX)/share/applications" "$(DESTDIR)$(PREFIX)/share/icons/hicolor/1024x1024/apps"
	@sed 's|^Exec=ledger|Exec=$(PREFIX)/bin/ledger|' packaging/linux/com.orion.ledger.desktop > "$(DESTDIR)$(PREFIX)/share/applications/com.orion.ledger.desktop"
	@chmod 644 "$(DESTDIR)$(PREFIX)/share/applications/com.orion.ledger.desktop"
	@$(INSTALL) -m 644 apps/ledger/share/icon.png "$(DESTDIR)$(PREFIX)/share/icons/hicolor/1024x1024/apps/com.orion.ledger.png"
endif

# Each .gem is built against the split core libraries so it shares the same
# runtime infrastructure as the shell.  orion/gem.h is force-included at the
# top of the unity build so BUILD_AS_GEM macros (running stub, ui_init and
# ui_shutdown no-ops, etc.) apply to every source file without manual edits.
gems: $(GEM_BINS) $(PHONY_APP_GEMS)
	@echo "OK All .gems built and validated"

$(GEM_BINS) $(PHONY_APP_GEMS): $(GEM_DIR)/%.gem: tools/app_sources.mk $(CORE_LIBS) $(GENERATED_HEADERS) | $(GEM_DIR)
	@printf '%-8s%s\n' '$(if $(PHONY_APPS_SRC_$*),GEM(P),GEM)' "$@"
	@{ echo '#include <orion/gem.h>'; $(call unity_tu,$(call appdir,$*)); } | \
	    $(CC) $(GEM_CFLAGS) $(PHONY_APPS_CFLAGS_$*) $(LIB_FLAGS) $(app_inc) -x c -o $@ - \
	    $(app_libs) $(GEM_INSTALL_RPATH_FLAGS)
	@$(GEM_NM) $@ 2>/dev/null | grep -q '$(GEM_SYM)' || { echo 'FAIL missing gem_get_interface'; exit 1; }

# ── Tests ────────────────────────────────────────────────────────────────
include apps/doom-ed/build.mk

test: share $(TEST_BINS) lua-docs-check scener-docs-check launch-check
	@python3 -B tools/test_app_sources.py
	@python3 -B -m unittest discover -s packaging/macos -p 'test_*.py'
	@python3 -B -m unittest discover -s tools/ipad -p 'test_*.py'
	@python3 -B tools/test_penciltest_examples.py
	@python3 -B tools/test_penciltest_tooltips.py
	@python3 -B tools/test_comics_book.py
	@echo "Running tests..."
	python3 apps/ledger/tests/test_1cd_extract.py
	python3 apps/ledger/tests/test_1cd_stage.py
	python3 apps/ledger/tests/test_1c_reconcile.py
	python3 apps/ledger/tests/provider_exchange_test.py
	@$(COPY_DLLS)
	@for t in $(TEST_BINS); do \
	    echo "Running $$t..."; \
	    $$t || exit 1; \
	done
	@echo "All tests passed!"

$(BIN_DIR)/test_scener_input_test$(EXE_EXT): | $(SCENER_MODEL_LIBS) $(SCENER_PANEL_LIBS)
$(BIN_DIR)/scener$(EXE_EXT) $(GEM_DIR)/scener.gem $(filter $(BIN_DIR)/test_scener_%,$(TEST_BINS)) $(BIN_DIR)/test_math3d_test$(EXE_EXT): $(wildcard orion/math/*.h)

$(filter-out $(DOOM_ED_TEST_BINS),$(TEST_BINS)): $(BIN_DIR)/test_%$(EXE_EXT): tools/app_sources.mk $(TEST_SRCS) $(wildcard $(TEST_DIR)/*.h) $(TEST_DIR)/test_env.c $(GENERATED_HEADERS) $(CORE_LIBS) $(COMPONENT_PLUGIN_BINS) | $(BIN_DIR) share

	@echo "TEST    $@"
	@src='$(firstword $(filter %/$*.c,$(TEST_SRCS)))'; \
	app_dir=; app=; stem='$*'; \
	case $$src in \
	  $(APPS)/*/tests/*.c) app_dir=$${src#$(APPS)/}; app_dir=$${app_dir%%/*}; app=$$app_dir ;; \
	esac; \
	if [ -z "$$app" ]; then \
	  for cand in "$${stem%_test}" "$${stem%%_*}"; do \
	    if [ -d "$(APPS)/$$cand" ]; then app=$$cand; break; fi; \
	  done; \
	fi; \
	{ \
	  printf '#include "%s"\n' "$$src"; \
	  printf '#include "$(TEST_DIR)/test_env.c"\n'; \
	  if [ -n "$$app_dir" ] && [ -d "$(APPS)/$$app_dir" ]; then \
	    $(call app_unity_sources,"$(APPS)/$$app_dir") | sed 's/.*/#include "&"/'; \
	  fi; \
	  if [ -n "$$app_dir" ] && [ -d "$(APPS)/$$app_dir/tests/support" ]; then \
	    find "$(APPS)/$$app_dir/tests/support" -name '*.c' | sort | sed 's/.*/#include "&"/'; \
	  fi; \
	} | $(CC) $(CFLAGS) -I. -Itests -I$(APPS)/$$app -I$(APPS)/$$app/$(COMPS) -x c -o $@ - \
	    $(LDFLAGS_TEST) $(app_libs)

# ── Directories, clean, help ─────────────────────────────────────────────
$(BUILD_DIRS):
	@mkdir -p $@

clean:
	@echo "Cleaning build artifacts..."
	@rm -rf $(BUILD_DIR)
	@$(MAKE) -s -C $(PLATFORM_DIR) OUTDIR=$(abspath $(LIB_DIR)) ARCH="$(ARCH)" clean 2>/dev/null || true

help:
	@echo "Orion UI Framework - Build System"
	@echo ""
	@echo "all       - Build library, apps, gems, and tools"
	@echo "install   - Install the complete Orion suite under PREFIX (default: /opt/orion)"
	@echo "library   - Build shared libraries"
	@echo "apps      - Build applications"
	@echo "scener    - Build the Scener application"
	@echo "groove    - Build and run Jamsheet (empty); groove-demo preloads the demo song"
	@echo "run-ledger-ru - Build and launch Russian Ledger with the current ru-2026 demo documents"
	@echo "run-ledger-de - Build and launch German Ledger with the current de-2026 demo documents"
	@echo "gems      - Build all .gem shared libraries"
	@echo "tools     - Build command-line tools"
	@echo "test      - Build and run tests"
	@echo "tvos / tvos-simulator / tvos-run - Build Jamsheet for Apple TV or run it in Simulator"
	@echo "ipad-all  - Build Image Editor, Pencil Test, Jamsheet and Comics for iPad"
	@echo "ipad / ipad-simulator / ipad-run / ipad-deploy / ipad-mac - APP=imageeditor|penciltest|groove|winamp|ledger|comics (winamp is an iPhone app)"
	@echo "android / android-all - Debug APKs in build/android/apk; APP=imageeditor|penciltest|groove|winamp, ABIS=\"arm64-v8a x86_64\""
	@echo "mac-deploy - Build a native macOS app bundle with its app icon (APP=<appname>)"
	@echo "mac-ledger-sandbox-smoke - Build the isolated sandboxed Ledger QA app (not a release)"
	@echo "mac-notarize - Sign and notarize the Mac release ZIPs (MAC_RELEASE_RUN=<GitHub Actions run ID>)"
	@echo "bundles   - Build portable downloads of every app for this platform into build/bundles (BUNDLE_APPS=\"a b\" for a subset)"
	@echo "list-devices - List paired devices (see packaging/ipad/README.md)"
	@echo "ALLOW_HIGHDPI=0 - Disable high-DPI surfaces (use with -B)"
	@echo "clean     - Remove all build artifacts"
	@echo "help      - Show this help message"
	@echo ""
	@echo "Phony apps (derived builds with extra flags):"
	@$(foreach a,$(PHONY_APP_NAMES),echo "  $a - $(call appdir,$(a)) + $(PHONY_APPS_CFLAGS_$(a))";)
	@echo ""
	@echo "Themes (standalone only; gems inherit the shell's get_theme()):"
	@echo "  THEME_<app>=classic|modern|light|navy|amber|porcelain|porcelain_dark|metro|silver"
	@echo ""
	@echo "$(LIB_DIR)   - Libraries"
	@echo "$(BIN_DIR)   - Binaries and tests"
	@echo "$(GEM_DIR)   - .gem shared libraries"
	@echo "$(SHARE_DIR) - Shared data assets (icons, etc.)"

# Direct SDK builds, with separate bundle identities for the two editor variants.
APP ?= imageeditor
.PHONY: tvos tvos-simulator tvos-run
tvos tvos-simulator tvos-run: APP = groove
tvos:
	@$(MAKE) -f packaging/ipad/build.mk APP=$(APP) SDK=appletvos app
tvos-simulator:
	@$(MAKE) -f packaging/ipad/build.mk APP=$(APP) SDK=appletvsimulator app
tvos-run:
	@$(MAKE) -f packaging/ipad/build.mk APP=$(APP) SDK=appletvsimulator run
.PHONY: ipad ipad-simulator ipad-run ipad-deploy ipad-mac ipad-all list-devices
ipad:
	@$(MAKE) -f packaging/ipad/build.mk APP=$(APP) SDK=iphoneos app
ipad-simulator:
	@$(MAKE) -f packaging/ipad/build.mk APP=$(APP) SDK=iphonesimulator app
ipad-run:
	@$(MAKE) -f packaging/ipad/build.mk APP=$(APP) SDK=iphonesimulator run
ipad-deploy:
	@$(MAKE) -f packaging/ipad/build.mk APP=$(APP) SDK=iphoneos deploy
ipad-mac:
	@$(MAKE) -f packaging/ipad/build.mk APP=$(APP) SDK=iphoneos mac
ipad-all:
	@$(MAKE) -f packaging/ipad/build.mk APP=imageeditor SDK=iphoneos app
	@$(MAKE) -f packaging/ipad/build.mk APP=penciltest SDK=iphoneos app
	@$(MAKE) -f packaging/ipad/build.mk APP=groove SDK=iphoneos app
	@$(MAKE) -f packaging/ipad/build.mk APP=comics SDK=iphoneos app
# Android debug APKs (build/android/apk/orion-<app>.apk); needs ANDROID_NDK_HOME,
# the Android SDK, Java 17 and Gradle. See packaging/android/README.md.
ABIS ?= arm64-v8a
.PHONY: android android-all
android:
	$(MAKE) -f packaging/android/build.mk APP=$(APP) ABIS="$(ABIS)" apk
android-all:
	@for app in imageeditor penciltest groove winamp; do $(MAKE) -f packaging/android/build.mk APP=$$app ABIS="$(ABIS)" apk || exit 1; done
mac-deploy:
	$(MAKE) -f packaging/macos/build.mk APP=$(APP) APP_SOURCE=$(or $(PHONY_APPS_SRC_$(APP)),$(APP)) deploy

.PHONY: mac-ledger-sandbox-smoke
mac-ledger-sandbox-smoke:
	$(MAKE) -f packaging/macos/build.mk APP=ledger APP_SOURCE=ledger ledger-sandbox-smoke

MAC_RELEASE_REPO ?= corepunch/orion-ui
.PHONY: mac-notarize
mac-notarize:
	python3 packaging/macos/notarize.py sign --repo "$(MAC_RELEASE_REPO)" --run "$(MAC_RELEASE_RUN)" --output "$(BUILD_DIR)/macos-notarized"

# Portable per-app downloads (zip / tar.gz) for this platform; see packaging/README.md.
.PHONY: bundles app-source
bundles: all
	sh scripts/bundle-apps.sh "" $(BUILD_DIR)/bundles $(BUNDLE_APPS)
# Source directory name of an app: itself, or the app a phony app is derived from.
app-source:
	@echo $(or $(PHONY_APPS_SRC_$(APP)),$(APP))
list-devices:
	xcrun devicectl list devices

.PHONY: ledger-check ledger-stress-test ledger-large-test
ledger-check: $(BIN_DIR)/ledger-fixture-check$(EXE_EXT) $(BIN_DIR)/test_ledger_cloud_startup_test$(EXE_EXT) $(BIN_DIR)/test_ledger_appwrite_romashka_test$(EXE_EXT) $(BIN_DIR)/ledger-run$(EXE_EXT) ledger-regulatory-check $(BIN_DIR)/test_ledger_management_report_test$(EXE_EXT) $(BIN_DIR)/test_ledger_camt053_test$(EXE_EXT)
	python3 -B apps/ledger/tests/country_data_test.py
	python3 -IB apps/ledger/tests/country_workflows_test.py
	$(BIN_DIR)/test_ledger_camt053_test$(EXE_EXT)
	python3 -B apps/ledger/tests/year_boundary_test.py --checker $(BIN_DIR)/ledger-fixture-check$(EXE_EXT)
	python3 -B apps/ledger/tests/gb_completed_service_test.py --checker $(BIN_DIR)/ledger-fixture-check$(EXE_EXT)
	python3 -B apps/ledger/tests/ie_table_meal_test.py --checker $(BIN_DIR)/ledger-fixture-check$(EXE_EXT)
	python3 -IB apps/ledger/tests/country_provider_reference.py --checker $(BIN_DIR)/ledger-fixture-check$(EXE_EXT)
	python3 -IB apps/ledger/tests/exact_tax_reconciliation_test.py --checker $(BIN_DIR)/ledger-fixture-check$(EXE_EXT) --runner $(BIN_DIR)/ledger-run$(EXE_EXT)
	python3 -B apps/ledger/tests/mt_art10_test.py --checker $(BIN_DIR)/ledger-fixture-check$(EXE_EXT)
	python3 -B apps/ledger/tests/nz_supply_info_test.py --checker $(BIN_DIR)/ledger-fixture-check$(EXE_EXT)
	python3 -B apps/ledger/tests/de_structured_invoice_test.py --checker $(BIN_DIR)/ledger-fixture-check$(EXE_EXT)
	python3 -IB apps/ledger/tests/appwrite_romashka_normalized_native.py --binary $(BIN_DIR)/test_ledger_appwrite_romashka_test$(EXE_EXT) --protocol apps/ledger/appwrite/normalized --paged --draft
	python3 -IB apps/ledger/tests/appwrite_management_report_native.py --binary $(BIN_DIR)/test_ledger_management_report_test$(EXE_EXT)
	python3 -IB apps/ledger/tests/appwrite_recovery_drill.py --checker $(BIN_DIR)/ledger-fixture-check$(EXE_EXT) --runner $(BIN_DIR)/ledger-run$(EXE_EXT) $(if $(LEDGER_RECOVERY_EVIDENCE),--evidence "$(LEDGER_RECOVERY_EVIDENCE)")

# Historical bulk diagnostics: deliberately not a dependency of any ordinary CI check.
ledger-stress-test: $(BIN_DIR)/ledger-fixture-check$(EXE_EXT)
	python3 -B apps/ledger/tests/large_infobase_test.py
	python3 -B apps/ledger/tools/check_large_infobases.py --checker $(BIN_DIR)/ledger-fixture-check$(EXE_EXT)

# Preserve the old comprehensive command as an explicit, local opt-in.
ledger-large-test: ledger-check ledger-stress-test

.PHONY: ledger-regulatory-check
ledger-regulatory-check:
	python3 -B apps/ledger/tests/country_data_test.py
	python3 -IB apps/ledger/tools/regulatory_sources.py validate
	python3 -IB apps/ledger/tools/regulatory_sources.py render --check
	python3 -IB apps/ledger/tests/regulatory_sources_test.py
	python3 -IB apps/ledger/tests/test_regulatory_deadlines.py
	python3 -IB apps/ledger/tests/regulatory_daily_test.py

# Current native reader/writer replay. Maintainers may additionally exercise an
# actual pre-amendment executable via the optional --previous test argument.
ledger-check: ledger-stock-amendment-check
.PHONY: ledger-stock-amendment-check
ledger-stock-amendment-check: $(BIN_DIR)/test_ledger_stock_test$(EXE_EXT) $(BIN_DIR)/ledger-run$(EXE_EXT)
	python3 -B apps/ledger/tests/stock_amendment_compat.py --stock-test $(BIN_DIR)/test_ledger_stock_test$(EXE_EXT) --runner $(BIN_DIR)/ledger-run$(EXE_EXT)

ledger-check: ledger-market-stock-review-check
.PHONY: ledger-market-stock-review-check
ledger-market-stock-review-check: $(BIN_DIR)/test_ledger_stock_test$(EXE_EXT) $(BIN_DIR)/ledger-run$(EXE_EXT)
	python3 -IB apps/ledger/tests/marketplace_stock_review_test.py --stock-test $(BIN_DIR)/test_ledger_stock_test$(EXE_EXT) --runner $(BIN_DIR)/ledger-run$(EXE_EXT)

# Included schemas are inputs to the generated test/native schema metadata.
$(GENERATED_DIR)/apps/lodge/lodge.h: apps/lodge/share/schema.orion
