#ifndef CHARACTER_CLIPS_H
#define CHARACTER_CLIPS_H
/* Fitted motion takes as local, timed animation tracks for the model builder. */
#include "body.h"
#include "../../model_plugin.h"

static void clips_quaternion(const turn_t *turn, float q[4]) {
	const double (*m)[3] = turn->at;
	double four[4] = {1 + m[0][0] - m[1][1] - m[2][2], 1 - m[0][0] + m[1][1] - m[2][2],
	                  1 - m[0][0] - m[1][1] + m[2][2], 1 + m[0][0] + m[1][1] + m[2][2]};
	int most = 0;
	for (int i = 1; i < 4; i++) if (four[i] > four[most]) most = i;
	const double skew[3] = {m[2][1] - m[1][2], m[0][2] - m[2][0], m[1][0] - m[0][1]};
	double v[4];
	for (int i = 0; i < 3; i++) v[i] = most == 3 ? skew[i] : i == most ? four[most] : m[i][most] + m[most][i];
	v[3] = most == 3 ? four[3] : skew[most];
	double length = sqrt(v[0]*v[0] + v[1]*v[1] + v[2]*v[2] + v[3]*v[3]);
	for (int i = 0; i < 4; i++) q[i] = (float)(v[i] / length);
}

static bool clips_add(const scener_model_builder_t *builder, const rig_t *rig) {
	for (int t = 0; t < rig->takes; t++) {
		const take_t *take = &rig->take[t];
		int clip = builder->clip(builder->context, take->name);
		if (clip < 0) return false;
		const int keys = take->frames + (take->loop && !take->includes_loop_end);
		float *times = malloc(sizeof *times * (size_t)keys);
		float *moves = malloc(sizeof *moves * (size_t)keys * 3);
		float *turns = malloc(sizeof *turns * (size_t)keys * 4);
		if (!times || !moves || !turns) { free(times); free(moves); free(turns); return false; }
		for (int f = 0; f < keys; f++) times[f] = (float)(f / take->fps);
		for (int j = 0; j < rig->joints; j++) {
			for (int f = 0; f < keys; f++) {
				const int frame = f == take->frames ? 0 : f;
				const bone_t *world = &take->pose[frame][j];
				const int parent = rig->parents[j];
				vec_t move = parent < 0 ? world->move : bone_local(&take->pose[frame][parent], world->move);
				turn_t turn = world->turn;
				if (parent >= 0)
					for (int a = 0; a < 3; a++) for (int b = 0; b < 3; b++) {
						turn.at[a][b] = 0;
						for (int k = 0; k < 3; k++) turn.at[a][b] += take->pose[frame][parent].turn.at[k][a] * world->turn.at[k][b];
					}
				for (int k = 0; k < 3; k++) moves[3 * f + k] = (float)move.at[k];
				float *q = turns + 4 * f;
				clips_quaternion(&turn, q);
				if (f) {
					double dot = 0;
					for (int k = 0; k < 4; k++) dot += q[k] * q[k - 4];
					if (dot < 0) for (int k = 0; k < 4; k++) q[k] = -q[k];
				}
			}
			if (builder->track(builder->context, &(scener_model_track_t){clip, j, SCENER_MODEL_MOVE, keys, times, moves}) < 0 ||
			    builder->track(builder->context, &(scener_model_track_t){clip, j, SCENER_MODEL_TURN, keys, times, turns}) < 0) {
				free(times); free(moves); free(turns); return false;
			}
		}
		free(times); free(moves); free(turns);
	}
	return true;
}
#endif
