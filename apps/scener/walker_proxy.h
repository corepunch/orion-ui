#ifndef SCENER_WALKER_PROXY_H
#define SCENER_WALKER_PROXY_H
/* Adapted from Harbor District LCWalkerProxy.m. Dimensions are in metres.
   Joint slots are Hips, Spine, Spine2, Neck, Head, HeadTop_End, then Left and Right
   Arm, ForeArm, Hand, HandMiddle4, UpLeg, Leg, Foot, ToeBase, Toe_End. */
#define WALKER_PROXY_VERTICES 186
#define WALKER_PROXY_TRIANGLES 344
enum {
	WALKER_JOINT_HIPS,
	WALKER_JOINT_SPINE,
	WALKER_JOINT_CHEST,
	WALKER_JOINT_NECK,
	WALKER_JOINT_HEAD,
	WALKER_JOINT_CROWN,
	WALKER_JOINT_LEFT_ARM,
	WALKER_JOINT_RIGHT_ARM = WALKER_JOINT_LEFT_ARM + 9
};
enum {
	WALKER_PROXY_SIDES = 6,
	WALKER_PROXY_BODY_RINGS = 7,
	WALKER_PROXY_ARM_RINGS = 5,
	WALKER_PROXY_LEG_RINGS = 4,
	WALKER_PROXY_SHOE_RINGS = 3,
	WALKER_PROXY_BODY_VERTICES = WALKER_PROXY_BODY_RINGS * WALKER_PROXY_SIDES,
	WALKER_PROXY_ARM_VERTICES = WALKER_PROXY_ARM_RINGS * WALKER_PROXY_SIDES,
	WALKER_PROXY_LEG_VERTICES = WALKER_PROXY_LEG_RINGS * WALKER_PROXY_SIDES,
	WALKER_PROXY_SHOE_VERTICES = WALKER_PROXY_SHOE_RINGS * WALKER_PROXY_SIDES,
	WALKER_PROXY_SIDE_VERTICES = WALKER_PROXY_ARM_VERTICES + WALKER_PROXY_LEG_VERTICES + WALKER_PROXY_SHOE_VERTICES
};

typedef struct {
	vec3 center;
	float width, depth;
} walker_proxy_ring_t;
static const float walker_proxy_profile[WALKER_PROXY_SIDES][2] = {{1, 0},  {.62f, 1},   {-.62f, 1},
                                                                  {-1, 0}, {-.62f, -1}, {.62f, -1}};
static const char *const walker_proxy_joint_names[WALKER_PROXY_JOINTS] = {
    "Hips",         "Spine",           "Spine2",           "Neck",
    "Head",         "HeadTop_End",     "LeftArm",          "LeftForeArm",
    "LeftHand",     "LeftHandMiddle4", "LeftUpLeg",        "LeftLeg",
    "LeftFoot",     "LeftToeBase",     "LeftToe_End",      "RightArm",
    "RightForeArm", "RightHand",       "RightHandMiddle4", "RightUpLeg",
    "RightLeg",     "RightFoot",       "RightToeBase",     "RightToe_End"};
static int walker_proxy_joint_slot(const char *name) {
	if (!name)
		return -1;
	for (int i = 0; i < WALKER_PROXY_JOINTS; i++)
		if (!strcmp(name, walker_proxy_joint_names[i]))
			return i;
	return -1;
}
static vec3 walker_proxy_lerp(vec3 a, vec3 b, float t) { return vadd(a, vscale(vsub(b, a), t)); }
static vec3 walker_proxy_unit(vec3 a, vec3 fallback) {
	float n = vlen(a);
	return n > 1e-6f ? vscale(a, 1 / n) : fallback;
}
static void walker_proxy_tube(Mesh *mesh, int base, const walker_proxy_ring_t *rings, int count, vec3 lateral,
                              vec3 fixedAxis) {
	for (int i = 0; i < count; i++) {
		vec3 before = rings[i ? i - 1 : i].center, after = rings[i + 1 < count ? i + 1 : i].center;
		vec3 axis =
		    vdot(fixedAxis, fixedAxis) > 0 ? fixedAxis : walker_proxy_unit(vsub(after, before), v3(0, 1, 0));
		vec3 side = vsub(lateral, vscale(axis, vdot(lateral, axis)));
		if (vdot(side, side) < .02f) {
			vec3 up = v3(0, 1, 0);
			side = vsub(up, vscale(axis, vdot(up, axis)));
		}
		side = vscale(walker_proxy_unit(side, v3(1, 0, 0)), rings[i].width);
		vec3 depth = vscale(walker_proxy_unit(vcross(axis, side), v3(0, 0, 1)), rings[i].depth);
		for (int k = 0; k < WALKER_PROXY_SIDES; k++) {
			Vertex *v = &mesh->verts[base + i * WALKER_PROXY_SIDES + k];
			v->pos = vadd(rings[i].center, vadd(vscale(side, walker_proxy_profile[k][0]),
			                                    vscale(depth, walker_proxy_profile[k][1])));
		}
	}
}
static void walker_proxy_tube_faces(Mesh *mesh, int base, int count) {
	for (int r = 1; r < count; r++)
		for (int k = 0; k < WALKER_PROXY_SIDES; k++) {
			int next = (k + 1) % WALKER_PROXY_SIDES, lo = base + (r - 1) * WALKER_PROXY_SIDES,
			    hi = lo + WALKER_PROXY_SIDES;
			mesh_add_tri(mesh, lo + k, lo + next, hi + k);
			mesh_add_tri(mesh, lo + next, hi + next, hi + k);
		}
	int end = base + (count - 1) * WALKER_PROXY_SIDES;
	for (int k = 1; k < WALKER_PROXY_SIDES - 1; k++) {
		mesh_add_tri(mesh, base, base + k + 1, base + k);
		mesh_add_tri(mesh, end, end + k, end + k + 1);
	}
}
static int walker_proxy_build(Mesh *mesh) {
	if (!mesh)
		return 0;
	memset(mesh, 0, sizeof(*mesh));
	mesh->verts = calloc(WALKER_PROXY_VERTICES, sizeof(*mesh->verts));
	mesh->tris = calloc(WALKER_PROXY_TRIANGLES, sizeof(*mesh->tris));
	if (!mesh->verts || !mesh->tris) {
		mesh_free(mesh);
		return 0;
	}
	mesh->nverts = mesh->cverts = WALKER_PROXY_VERTICES;
	mesh->ntris = 0;
	mesh->ctris = WALKER_PROXY_TRIANGLES;
	walker_proxy_tube_faces(mesh, 0, WALKER_PROXY_BODY_RINGS);
	for (int side = 0; side < 2; side++) {
		int base = WALKER_PROXY_BODY_VERTICES + side * WALKER_PROXY_SIDE_VERTICES;
		walker_proxy_tube_faces(mesh, base, WALKER_PROXY_ARM_RINGS);
		walker_proxy_tube_faces(mesh, base + WALKER_PROXY_ARM_VERTICES, WALKER_PROXY_LEG_RINGS);
		walker_proxy_tube_faces(mesh, base + WALKER_PROXY_ARM_VERTICES + WALKER_PROXY_LEG_VERTICES,
		                        WALKER_PROXY_SHOE_RINGS);
	}
	return mesh->ntris == WALKER_PROXY_TRIANGLES;
}
static int walker_proxy_pose(const model_file_t *f, const int joint[WALKER_PROXY_JOINTS], Mesh *mesh) {
	if (!f || !joint || !mesh || mesh->nverts != WALKER_PROXY_VERTICES || mesh->ntris != WALKER_PROXY_TRIANGLES)
		return 0;
	vec3 p[WALKER_PROXY_JOINTS];
	for (int i = 0; i < WALKER_PROXY_JOINTS; i++) {
		int j = joint[i];
		if (j < 0 || j >= f->nnodes)
			return 0;
		p[i] = v3(f->world[j].m[12], f->world[j].m[13], f->world[j].m[14]);
	}
	const vec3 across = {1, 0, 0}, forward = {0, 0, 1}, up = {0, 1, 0};
	vec3 shoulders = vscale(vadd(p[WALKER_JOINT_LEFT_ARM], p[WALKER_JOINT_RIGHT_ARM]), .5f);
	walker_proxy_ring_t body[WALKER_PROXY_BODY_RINGS] = {
	    {vsub(p[WALKER_JOINT_HIPS], vscale(up, .07f)), .132f, .103f},
	    {p[WALKER_JOINT_SPINE], .152f, .104f},
	    {p[WALKER_JOINT_CHEST], .184f, .115f},
	    {vadd(shoulders, vscale(up, .018f)), .175f, .096f},
	    {walker_proxy_lerp(p[WALKER_JOINT_NECK], p[WALKER_JOINT_HEAD], .54f), .062f, .062f},
	    {walker_proxy_lerp(p[WALKER_JOINT_HEAD], p[WALKER_JOINT_CROWN], .47f), .082f, .100f},
	    {walker_proxy_lerp(p[WALKER_JOINT_HEAD], p[WALKER_JOINT_CROWN], .91f), .056f, .069f}};
	walker_proxy_tube(mesh, 0, body, WALKER_PROXY_BODY_RINGS, across, v3(0, 0, 0));
	for (int s = 0; s < 2; s++) {
		int q = WALKER_JOINT_LEFT_ARM + s * 9, base = WALKER_PROXY_BODY_VERTICES + s * WALKER_PROXY_SIDE_VERTICES;
		vec3 arm = p[q], elbow = p[q + 1], wrist = p[q + 2];
		walker_proxy_ring_t sleeve[WALKER_PROXY_ARM_RINGS] = {
		    {walker_proxy_lerp(arm, shoulders, .16f), .078f, .071f},
		    {elbow, .045f, .048f},
		    {walker_proxy_lerp(elbow, wrist, .30f), .046f, .047f},
		    {wrist, .029f, .027f},
		    {p[q + 3], .026f, .020f}};
		walker_proxy_tube(mesh, base, sleeve, WALKER_PROXY_ARM_RINGS, forward, v3(0, 0, 0));
		vec3 thigh = p[q + 4], knee = p[q + 5], ankle = p[q + 6];
		walker_proxy_ring_t pant[WALKER_PROXY_LEG_RINGS] = {
		    {vadd(thigh, vscale(walker_proxy_unit(vsub(thigh, knee), up), .033f)), .090f, .101f},
		    {knee, .063f, .067f},
		    {walker_proxy_lerp(knee, ankle, .32f), .065f, .074f},
		    {vsub(ankle, vscale(walker_proxy_unit(vsub(knee, ankle), up), .025f)), .052f, .053f}};
		walker_proxy_tube(mesh, base + WALKER_PROXY_ARM_VERTICES, pant, WALKER_PROXY_LEG_RINGS, across,
		                  v3(0, 0, 0));
		vec3 toe = p[q + 7], tip = p[q + 8], shoeAxis = walker_proxy_unit(vsub(tip, toe), forward),
		     shoeUp = walker_proxy_unit(vcross(shoeAxis, across), up);
		vec3 heel = vadd(toe, vscale(shoeAxis, vdot(vsub(ankle, toe), shoeAxis) - .042f));
		walker_proxy_ring_t shoe[WALKER_PROXY_SHOE_RINGS] = {
		    {vadd(heel, vscale(shoeUp, .024f)), .043f, .057f},
		    {vadd(toe, vscale(shoeUp, .006f)), .057f, .039f},
		    {vsub(vadd(toe, vscale(vsub(tip, toe), .80f)), vscale(shoeUp, .008f)), .040f, .025f}};
		walker_proxy_tube(mesh, base + WALKER_PROXY_ARM_VERTICES + WALKER_PROXY_LEG_VERTICES, shoe,
		                  WALKER_PROXY_SHOE_RINGS, across, shoeAxis);
		for (int k = 0; k < WALKER_PROXY_SHOE_VERTICES; k++) {
			Vertex *v = &mesh->verts[base + WALKER_PROXY_ARM_VERTICES + WALKER_PROXY_LEG_VERTICES + k];
			if (v->pos.y < 0)
				v->pos.y = 0;
		}
	}
	mesh->rev++;
	return 1;
}
#endif
