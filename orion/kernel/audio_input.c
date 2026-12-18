#include <stdbool.h>
#include "kernel.h"
#include <stdio.h>
#if defined(__APPLE__)
#include <TargetConditionals.h>
#endif
#if !defined(__APPLE__) || TARGET_OS_TV
ui_microphone_permission_t ui_microphone_permission(bool request) { return UI_MIC_UNAVAILABLE; }
ui_audio_input_t *ui_audio_input_open(int rate, void (*receive)(void *, const int16_t *, int), void *userdata) { fprintf(stderr, "[microphone] capture unavailable on this platform\n"); fflush(stderr); return NULL; }
void ui_audio_input_close(ui_audio_input_t *input) { }
#endif
