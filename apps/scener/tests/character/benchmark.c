/* Minimal serial caller for the production character builder, without export. */
#ifndef __APPLE__
#define _POSIX_C_SOURCE 200809L
#endif
#include "../../plugins/models/character/make.h"
#include <sys/resource.h>
#include <time.h>

static double seconds(void) {
	struct timespec now;
	clock_gettime(CLOCK_MONOTONIC, &now);
	return now.tv_sec + 1e-9 * now.tv_nsec;
}

int main(int argc, char **argv) {
	if (argc < 4) return 2;
	const char *folder = argv[1], *base = argv[2];
	for (int i = 3; i < argc; i++) {
		double start = seconds();
		char error[CHARACTER_ERROR] = {0};
		atlas_t atlas = {256, NULL};
		body_t *body = body_make(folder, argv[i], base, &atlas, error);
		if (!body) { fprintf(stderr, "%s: %s\n", argv[i], error); return 1; }
		free(atlas.rgb);
		body_free(body);
		printf("%s %.4f\n", argv[i], seconds() - start);
	}
	struct rusage usage;
	if (getrusage(RUSAGE_SELF, &usage)) return 1;
	printf("%ld\n", usage.ru_maxrss);
	return 0;
}
