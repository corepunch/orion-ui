# Include after the main Makefile to reuse the app's compiler, plugins and platform libraries.
$(BIN_DIR)/groove-tv-capture: $(BIN_DIR)/%-tv-capture: tools/groove_audio/tv/driver.c tools/groove_audio/tv/capture.mk tools/app_sources.mk $(call app_srcs,groove) $(call app_plugin_file,groove) $(CORE_LIBS) $(GENERATED_HEADERS) | $(BIN_DIR) share
	@{ $(call app_unity_sources,$(APPS)/groove) | sed 's/.*/#include "&"/'; \
	    echo '#include "tools/groove_audio/tv/driver.c"'; } | \
	  $(CC) $(CFLAGS) -O2 $(app_inc) -x c -o $@ - $(app_libs)
