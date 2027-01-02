DOOM_ED_DIR := apps/doom-ed
THEME_doom-ed ?= classic
$(call check_app_theme,doom-ed)
# The theme header installs a constructor. Compile it into the entry point once.
$(BUILD_DIR)/doom-ed/mapview/main.o: $(BUILD_DIR)/doom-ed/theme-$(THEME_doom-ed)
$(BUILD_DIR)/doom-ed/theme-$(THEME_doom-ed):
	@mkdir -p $(@D)
	@rm -f $(@D)/theme-*
	@touch $@

DOOM_ED_INCLUDES := -I$(DOOM_ED_DIR)
ifeq ($(DOOM_ED_LUA),1)
DOOM_ED_INCLUDES += -DDOOM_ED_LUA
endif
DOOM_ED_SRCS := $(DOOM_ED_DIR)/wad.c $(wildcard $(DOOM_ED_DIR)/mapview/*.c) \
  $(wildcard $(DOOM_ED_DIR)/editor/*.c) \
  $(wildcard $(DOOM_ED_DIR)/editor/windows/*.c)
DOOM_ED_OBJS := $(patsubst $(DOOM_ED_DIR)/%.c,$(BUILD_DIR)/doom-ed/%.o,$(DOOM_ED_SRCS))

.PHONY: doom-ed
doom-ed: $(BIN_DIR)/doom-ed$(EXE_EXT)
apps: $(BIN_DIR)/doom-ed$(EXE_EXT)
INSTALL_BINS += $(BIN_DIR)/doom-ed$(EXE_EXT)
install: $(BIN_DIR)/doom-ed$(EXE_EXT)

DOOM_ED_TEST_NAMES := triangulate bbox bsp collision wad walls player
# These tests link the editor objects directly in both test suites.
DOOM_ED_GEOMETRY_TESTS := $(addprefix $(BIN_DIR)/test_,$(addsuffix _test$(EXE_EXT),sector_geometry sector_bsp room_edit edit_tools))
DOOM_ED_TEST_BINS := $(addprefix $(BUILD_DIR)/doom-ed/tests/,$(DOOM_ED_TEST_NAMES)) $(DOOM_ED_GEOMETRY_TESTS)
ifeq ($(DOOM_ED_LUA),1)
DOOM_ED_SCRIPT_TEST_SUPPORT := $(BUILD_DIR)/doom-ed/mapview/objects.o $(BUILD_DIR)/doom-ed/mapview/bsp.o $(DOOM_ED_DIR)/tests/support/script_render.c
DOOM_ED_TEST_BINS += $(BIN_DIR)/test_game_script_test$(EXE_EXT) $(BIN_DIR)/test_world_file_test$(EXE_EXT)
$(BIN_DIR)/test_world_file_test$(EXE_EXT): $(DOOM_ED_DIR)/tests/world_file_test.c $(BUILD_DIR)/doom-ed/editor/resident.o $(BUILD_DIR)/doom-ed/mapview/world_file.o $(BUILD_DIR)/doom-ed/mapview/game_script.o $(DOOM_ED_SCRIPT_TEST_SUPPORT) orion/user/file.c
	@mkdir -p $(@D)
	$(CC) $(CFLAGS) $(DOOM_ED_INCLUDES) $^ $(LUA_LIBS) -lm -o $@

$(BIN_DIR)/test_game_script_test$(EXE_EXT): $(DOOM_ED_DIR)/tests/game_script_test.c $(BUILD_DIR)/doom-ed/mapview/game_script.o $(DOOM_ED_SCRIPT_TEST_SUPPORT) $(BUILD_DIR)/doom-ed/editor/resident.o
	@mkdir -p $(@D)
	$(CC) $(CFLAGS) $(DOOM_ED_INCLUDES) $^ $(LUA_LIBS) -lm -o $@
endif
.PHONY: doom-ed-test
doom-ed-test: $(DOOM_ED_TEST_BINS) $(BIN_DIR)/test_doom_ed_wad_test$(EXE_EXT) $(BIN_DIR)/doom-ed$(EXE_EXT)
	@$(BIN_DIR)/test_doom_ed_wad_test$(EXE_EXT)
	@for test in $(DOOM_ED_TEST_BINS); do $$test || exit 1; done
	@python3 $(DOOM_ED_DIR)/tests/map_import_test.py $(BIN_DIR)/doom-ed$(EXE_EXT)

$(BUILD_DIR)/doom-ed/tests/%: $(DOOM_ED_DIR)/tests/legacy/%_test.c $(DOOM_ED_DIR)/tests/map_test.h
	@mkdir -p $(@D)
	$(CC) $(CFLAGS) -std=c99 -I$(DOOM_ED_DIR) $< -lm -o $@

DOOM_ED_GEOMETRY := $(addprefix $(BUILD_DIR)/doom-ed/mapview/,sector_geometry.o sector_mesh.o bsp.o)
$(DOOM_ED_GEOMETRY_TESTS): $(BIN_DIR)/test_%_test$(EXE_EXT): $(DOOM_ED_DIR)/tests/%_test.c $(DOOM_ED_GEOMETRY)
	@mkdir -p $(@D)
	$(CC) $(CFLAGS) $(DOOM_ED_INCLUDES) $^ -lm -o $@

$(BIN_DIR)/test_room_edit_test$(EXE_EXT): $(BUILD_DIR)/doom-ed/editor/editor_sector.o $(BUILD_DIR)/doom-ed/mapview/wall_span.o

$(BIN_DIR)/test_edit_tools_test$(EXE_EXT): $(addprefix $(BUILD_DIR)/doom-ed/,editor/editor_sector.o editor/editor_tools.o editor/history.o editor/play.o editor/aim.o mapview/wall_span.o mapview/collision.o)

$(BUILD_DIR)/doom-ed/tests/triangulate: $(DOOM_ED_DIR)/tests/legacy/triangulate_test.c $(BUILD_DIR)/doom-ed/mapview/sector_mesh.o
	@mkdir -p $(@D)
	$(CC) $(CFLAGS) $(DOOM_ED_INCLUDES) $^ -lm -o $@

# Recompile all consumers of game_t when the runtime is toggled.
$(BUILD_DIR)/doom-ed/lua-$(DOOM_ED_LUA):
	@mkdir -p $(@D)
	@rm -f $(@D)/lua-0 $(@D)/lua-1
	@touch $@

$(BUILD_DIR)/doom-ed/%.o: $(DOOM_ED_DIR)/%.c $(BUILD_DIR)/doom-ed/lua-$(DOOM_ED_LUA)
	@mkdir -p $(@D)
	$(CC) $(CFLAGS) $(DOOM_ED_INCLUDES) $(if $(filter mapview/main,$*),$(call app_theme_cflags,doom-ed)) -MMD -MP -c $< -o $@

$(BIN_DIR)/doom-ed$(EXE_EXT): $(DOOM_ED_OBJS) $(CORE_LIBS) $(PLATFORM_LIB) | $(BIN_DIR) share
	$(CC) $(DOOM_ED_OBJS) $(LDFLAGS) $(CORE_LDLIBS) $(PLATFORM_LDFLAGS) $(RPATH_FLAGS) $(LIBS) -o $@

-include $(DOOM_ED_OBJS:.o=.d)

$(BUILD_DIR)/doom-ed/editor/windows/project.o: $(GENERATED_DIR)/apps/doom-ed/project.h
$(BUILD_DIR)/doom-ed/editor/windows/settings.o: $(GENERATED_DIR)/apps/doom-ed/settings.h
$(BUILD_DIR)/doom-ed/editor/windows/items.o: $(GENERATED_DIR)/apps/doom-ed/items.h
$(BUILD_DIR)/doom-ed/editor/windows/workspace.o: $(GENERATED_DIR)/apps/doom-ed/workspace.h

$(BUILD_DIR)/doom-ed/editor/windows/dialog_editor.o: $(GENERATED_DIR)/apps/doom-ed/dialog_editor.h $(GENERATED_DIR)/apps/doom-ed/resident.h
$(BUILD_DIR)/doom-ed/editor/windows/conversation.o: $(GENERATED_DIR)/apps/doom-ed/conversation.h

$(GENERATED_DIR)/apps/doom-ed/resident.h: $(DOOM_ED_DIR)/scripts/resident.lua $(DOOM_ED_DIR)/scripts/orchard.lua $(DOOM_ED_DIR)/scripts/harvest.lua $(DOOM_ED_DIR)/scripts/inventory.lua
	@mkdir -p $(@D)
	@python3 -c 'import json,pathlib,sys; [print("static const char " + p.stem + "_lua[] = " + json.dumps(p.read_text(encoding="utf-8"),ensure_ascii=False) + ";") for p in map(pathlib.Path,sys.argv[1:])]' $^ > $@
