/* Native 5e character checks.
 * Usage: character_check --characters DIR --body BASE --out DIR NAME [NAME ...]
 * Exit 0: reports passed/read successfully; 1: usage/name error; 2: build, report or review failure. */
#include <sys/stat.h>
#include <errno.h>
#include "../../plugins/models/character/make.h"
#include "../../plugins/models/character/checks.h"

static bool directory(const char *path) {
	struct stat info;
	if (!stat(path, &info)) return S_ISDIR(info.st_mode);
	return errno == ENOENT && !mkdir(path, 0777);
}

int main(int argc, char **argv) {
	const char *characters = NULL, *base = NULL, *out = NULL;
	int at = 1;
	while (at < argc && argv[at][0] == '-') {
		if (at + 1 >= argc) break;
		if (!strcmp(argv[at], "--characters")) characters = argv[at + 1];
		else if (!strcmp(argv[at], "--body")) base = argv[at + 1];
		else if (!strcmp(argv[at], "--out")) out = argv[at + 1];
		else break;
		at += 2;
	}
	if (!characters || !base || !out || at == argc) {
		fprintf(stderr, "usage: %s --characters DIR --body BASE --out DIR NAME [NAME ...]\n", argv[0]);
		return 1;
	}
	for (int i = at; i < argc; i++) {
		const char *name = argv[i];
		if (!*name || !strcmp(name, ".") || !strcmp(name, "..") || strpbrk(name, "/\\")) {
			fprintf(stderr, "%s: expected a character name without a path\n", name); return 1;
		}
	}
	if (!directory(out)) { fprintf(stderr, "cannot create output directory: %s\n", out); return 2; }
	int failed = 0;
	for (; at < argc; at++) {
		const char *name = argv[at];
		char error[CHARACTER_ERROR] = {0};
		char character_out[4096];
		if (snprintf(character_out, sizeof character_out, "%s/%s", out, name) >= (int)sizeof character_out || !directory(character_out)) {
			fprintf(stderr, "%s: cannot create its report directory under %s\n", name, out); failed = 1; continue;
		}
		atlas_t atlas = {256, NULL};
		body_t *body = body_make(characters, name, base, &atlas, error);
		sources_t sources = {0};
		bool good = body && sources_take(&sources, characters, name, base, error) && character_check(body, &sources, &atlas, character_out, error);
		if (good) printf("%s: wrote Points.json, Outline.json, Review.json, Outline.png, Closeup.png, Walk.png and Review.png under %s\n", name, character_out);
		else { fprintf(stderr, "%s: %s\n", name, error[0] ? error : "could not build character"); failed = 1; }
		free(atlas.rgb);
		sources_free(&sources);
		body_free(body);
	}
	return failed ? 2 : 0;
}
