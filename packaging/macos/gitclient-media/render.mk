# Include after the root Makefile. This target never builds a GUI entry point.
PHONY_APPS_SRC_gitclient-render = gitclient
GC_MEDIA_DIR := packaging/macos/gitclient-media

$(BIN_DIR)/gitclient-render: $(BIN_DIR)/%: $(GC_MEDIA_DIR)/render.c $(GC_MEDIA_DIR)/render.mk tests/test_graphics.h tools/app_sources.mk $(call app_srcs,gitclient) $(CORE_LIBS) $(GENERATED_HEADERS) $(call app_plugin_file,gitclient) | $(BIN_DIR) $(LIB_DIR)/terminal_components.$(LIB_EXT) share
	@echo "RENDER  $@"
	@{ $(call unity_tu,$(call appdir,$*)); echo '#include "$(GC_MEDIA_DIR)/render.c"'; } | \
	    $(CC) $(CFLAGS) $(CFLAGS_EXAMPLE) -DGITCLIENT_OFFSCREEN=1 $(call app_theme_cflags,gitclient) $(app_inc) -x c -o $@ - \
	    $(LDFLAGS_EXAMPLE) $(app_libs)
