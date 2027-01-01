#include "origin_map.h"
#include <stdio.h>

int main(void) {
	const bool front[] = {true, true, true, true};
	const double x[] = {-1, 1, 0, -1}, y[] = {0, 0, 1, 0};
	const int winding[] = {1, 1};
	character_origin_face_t faces[] = {{{0, 1, 2}}, {{1, 3, 2}}};
	int source[8] = {0, 1, 2, 3}, count = 0;
	if (!character_origin_split(4, 2, front, x, y, winding, faces, source, 8, &count) || count != 5 ||
	    source[4] != 1 || faces[0].v[1] != 4 || faces[1].v[0] != 1) {
		fputs("portrait source split failed\n", stderr);
		return 1;
	}
	{
		bool brow[8] = {true, false, false, false, true, false, false, false};
		bool lid[8] = {false, true, false, false, false, true, false, false};
		character_origin_face_t crease_faces[8] = {{{0, 1, 2}}, {{1, 0, 3}}, {{4, 5, 6}}, {{5, 4, 7}}};
		int source_ids[16] = {0, 1, 2, 3, 4, 5, 6, 7}, crease_count = 4, crease_vertices = 0;
		if (!character_origin_crease(8, &crease_count, 8, brow, lid, crease_faces, source_ids, 16, &crease_vertices) ||
		    crease_count != 8 || crease_vertices != 10 || source_ids[8] != -1 || source_ids[9] != -1 ||
		    crease_faces[0].v[1] != 8 || crease_faces[2].v[1] != 9) {
			fputs("eyelid crease source insertion failed\n", stderr);
			return 1;
		}
	}
	{
		bool brow[12] = {true, false, false, false, false, true, false, false, false, false, false, false};
		bool lid[12] = {false, true, false, false, false, false, true, false, false, false, false, false};
		bool outer[12] = {false, false, true, false, false, false, false, true, false, false, false, false};
		bool tail[12] = {false, false, false, true, false, false, false, false, true, false, false, false};
		character_origin_face_t fold[10] = {{{0, 1, 2}}, {{1, 0, 4}}, {{0, 2, 3}},
		                                    {{5, 6, 7}}, {{6, 5, 9}}, {{5, 7, 8}}};
		int source_ids[16] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9}, fold_count = 6, fold_vertices = 0;
		if (!character_origin_crease(10, &fold_count, 10, brow, lid, fold, source_ids, 12, &fold_vertices) ||
		    fold_count != 10 || fold_vertices != 12 || !character_origin_fold(10, fold_count, brow, outer, tail, fold) ||
		    fold[0].v[0] != 3 || fold[2].v[1] != 10) {
			fputs("brow fold fan rewrite failed\n", stderr);
			return 1;
		}
	}
	{
		bool corners[6] = {true, true, false, false, false, false};
		int weld[6] = {10, 11, 20, 30, 20, 30};
		double px[6] = {-1, 1, 0, 0, 0, 0}, py[6] = {0, 0, 2, 1, 2, 1}, u[6] = {0, 0, 0, 0, 2, 2};
		character_origin_face_t mouth[4] = {{{0, 1, 2}}, {{0, 1, 3}}, {{4, 0, 2}}, {{5, 1, 3}}};
		if (!character_origin_close_lips(6, 4, corners, weld, px, py, u, mouth) ||
		    mouth[0].v[0] != 4 || mouth[0].v[1] != 0 || mouth[0].v[2] != 5 ||
		    mouth[1].v[0] != 4 || mouth[1].v[1] != 5 || mouth[1].v[2] != 1) {
			fputs("mouth return topology failed\n", stderr);
			return 1;
		}
	}
	puts("portrait split, mouth return and crease topology passed");
	return 0;
}
