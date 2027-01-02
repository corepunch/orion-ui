#ifndef CHARACTER_CHECKS_H
#define CHARACTER_CHECKS_H
/* Native character review data. Writes the same per-height comparisons used by
 * basemesh's silhouette review, in millimetres, against the turnaround sheet. */
#include "outline.h"
#include "image_rgba.h"
#include <orion/user/image.h>
#include <limits.h>

#define CHECK_HEIGHTS 33

typedef struct { double low, high; bool found; } check_span_t;
typedef struct { int width, height; uint8_t *rgba; double *depth; } check_image_t;

static bool checks_image_take(check_image_t *image, int width, int height) {
	if (!character_rgba_take(&image->rgba,width,height)) return false;
	image->depth = malloc((size_t)width * height * sizeof *image->depth);
	if (!image->depth) { character_rgba_free(&image->rgba); *image = (check_image_t){0}; return false; }
	image->width = width; image->height = height;
	for (size_t i = 0, n = (size_t)width * height; i < n; i++) image->depth[i] = -INFINITY;
	return true;
}

static void checks_image_free(check_image_t *image) { character_rgba_free(&image->rgba); free(image->depth); *image = (check_image_t){0}; }

static double checks_edge(double ax, double ay, double bx, double by, double x, double y) {
	return (x - ax) * (by - ay) - (y - ay) * (bx - ax);
}

static void checks_line(check_image_t *image, int x0, int y0, int x1, int y1) {
	int dx = abs(x1 - x0), sx = x0 < x1 ? 1 : -1, dy = -abs(y1 - y0), sy = y0 < y1 ? 1 : -1, err = dx + dy;
	for (;;) {
		if (x0 >= 0 && y0 >= 0 && x0 < image->width && y0 < image->height) {
			uint8_t *p = image->rgba + 4 * ((size_t)y0 * image->width + x0);
			p[0] = 40; p[1] = 80; p[2] = 190; p[3] = 255;
		}
		if (x0 == x1 && y0 == y1) break;
		int twice = 2 * err;
		if (twice >= dy) err += dy, x0 += sx;
		if (twice <= dx) err += dx, y0 += sy;
	}
}

static void checks_raster(check_image_t *image, const vec_t p[3], const double uv[3][2], const atlas_t *atlas,
			  double scale, double origin_x, double origin_y, int offset_x, int offset_y) {
	double sx[3], sy[3];
	for (int i = 0; i < 3; i++) sx[i] = origin_x + p[i].x * scale - offset_x, sy[i] = origin_y - p[i].y * scale - offset_y;
	double area = checks_edge(sx[0], sy[0], sx[1], sy[1], sx[2], sy[2]);
	if (fabs(area) < 1e-8) return;
	int left = (int)floor(fmin(sx[0], fmin(sx[1], sx[2]))), right = (int)ceil(fmax(sx[0], fmax(sx[1], sx[2])));
	int top = (int)floor(fmin(sy[0], fmin(sy[1], sy[2]))), bottom = (int)ceil(fmax(sy[0], fmax(sy[1], sy[2])));
	if (left < 0) left = 0; if (top < 0) top = 0; if (right > image->width) right = image->width; if (bottom > image->height) bottom = image->height;
	for (int y = top; y < bottom; y++) for (int x = left; x < right; x++) {
		double px = x + .5, py = y + .5;
		double w[3] = {checks_edge(sx[1], sy[1], sx[2], sy[2], px, py) / area,
			       checks_edge(sx[2], sy[2], sx[0], sy[0], px, py) / area,
			       checks_edge(sx[0], sy[0], sx[1], sy[1], px, py) / area};
		if (w[0] < -1e-6 || w[1] < -1e-6 || w[2] < -1e-6) continue;
		double depth = w[0] * p[0].z + w[1] * p[1].z + w[2] * p[2].z;
		size_t at = (size_t)y * image->width + x;
		if (depth <= image->depth[at]) continue;
		image->depth[at] = depth;
		uint8_t *pixel = image->rgba + 4 * at;
		if (atlas && atlas->rgb && atlas->width > 0) {
			double u = 0, v = 0;
			for (int i = 0; i < 3; i++) u += w[i] * uv[i][0], v += w[i] * uv[i][1];
			int tx = (int)floor(u * atlas->width), ty = (int)floor(v * atlas->width);
			if (tx < 0) tx = 0; if (ty < 0) ty = 0; if (tx >= atlas->width) tx = atlas->width - 1; if (ty >= atlas->width) ty = atlas->width - 1;
			memcpy(pixel, atlas->rgb + 3 * ((size_t)ty * atlas->width + tx), 3);
		} else pixel[0] = 214, pixel[1] = 209, pixel[2] = 202;
		pixel[3] = 255;
	}
}

static vec_t checks_projection(vec_t point, view_t view) {
	if (view == VIEW_FRONT) return point;
	if (view == VIEW_SIDE) return vec(-point.z, point.y, point.x);
	return vec(-point.x, point.y, -point.z);
}

static vec_t checks_wear_point(const body_t *body,const wear_t *wear,int point,const bone_t *pose) {
	const int joint=wear->joint;
	return bone_place(&pose[joint],bone_local(&body->rig.bind[joint],wear->point[point]));
}

/* Python's silhouettes.review strips every accessory except the single waistKnot part. */
static bool checks_outline_wear(const spec_t *spec) {
	const json_t *props=json_get(spec->json,"props");
	return props&&props->kind==JSON_ARRAY&&props->count==1&&json_at(props,0)->kind==JSON_STRING&&
		!strcmp(json_at(props,0)->string,"waistKnot");
}

static bool checks_views_picture(const char *path, const body_t *body, const drawing_t *drawing, const atlas_t *atlas,
				 double zoom, bool closeup) {
	box_t boxes[VIEWS];
	const int panes = closeup ? 3 : 2;
	int tile_width[VIEWS], tile_height[VIEWS], page_width = 1, page_height = 0;
	for (int v = 0; v < VIEWS; v++) {
		box_t box = drawing->sheet->body[v];
		if (closeup) {
			int middle = (box.left + box.right) / 2;
			box = (box_t){middle - 125, box.top + (int)(.02 * (box.bottom - box.top)), middle + 125,
				      box.top + (int)(.52 * (box.bottom - box.top))};
		}
		if (box.left < 0) box.left = 0; if (box.top < 0) box.top = 0;
		if (box.right > drawing->sheet->width) box.right = drawing->sheet->width;
		if (box.bottom > drawing->sheet->height) box.bottom = drawing->sheet->height;
		boxes[v] = box;
		double factor = zoom * (1. / drawing->scale[v]);
		tile_width[v] = (int)ceil((box.right - box.left) * zoom);
		tile_height[v] = (int)ceil((box.bottom - box.top) * zoom);
		(void)factor;
		if (tile_width[v] > page_width) page_width = tile_width[v];
		page_height += tile_height[v];
	}
	check_image_t page = {0};
	if (!checks_image_take(&page, panes * page_width, page_height)) return false;
	const bone_t *standing=rig_standing(&body->rig);
	vec_t posed[MESH_VERTICES];
	mesh_pose(&body->mesh, standing, posed, NULL);
	int row_top = 0;
	for (int v = 0; v < VIEWS; v++) {
		view_t view = (view_t)v;
		box_t box = boxes[v];
		const box_t art = drawing->sheet->body[v];
		double scale = zoom / drawing->scale[v];
		if (closeup) scale *= 1.0; /* zoom is both the sheet enlargement and the model enlargement. */
		double min_x = INFINITY, max_x = -INFINITY, min_y = INFINITY;
		for (int i = 0; i < body->mesh.vertices; i++) {
			vec_t p = checks_projection(posed[i], view);
			if (p.x < min_x) min_x = p.x; if (p.x > max_x) max_x = p.x; if (p.y < min_y) min_y = p.y;
		}
		for (int w = 0; w < body->worn; w++) for (int i = 0; i < body->wear[w].points; i++) {
			vec_t p = checks_projection(checks_wear_point(body,&body->wear[w],i,standing), view);
			if (p.x < min_x) min_x = p.x; if (p.x > max_x) max_x = p.x; if (p.y < min_y) min_y = p.y;
		}
		if (!isfinite(min_x) || !isfinite(min_y)) { checks_image_free(&page); return false; }
		double origin_x = (art.left + art.right) * .5 * zoom - (min_x + max_x) * .5 * scale;
		double origin_y = art.bottom * zoom + min_y * scale;
		for (int y = 0; y < tile_height[v]; y++) for (int x = 0; x < tile_width[v]; x++) {
			int sx = box.left + (int)(x / zoom), sy = box.top + (int)(y / zoom);
			if (sx >= box.right) sx = box.right - 1; if (sy >= box.bottom) sy = box.bottom - 1;
			const uint8_t *rgb = drawing->sheet->rgb + 3 * ((size_t)sy * drawing->sheet->width + sx);
			uint8_t *pixel = page.rgba + 4 * ((size_t)(row_top + y) * page.width + x);
			memcpy(pixel, rgb, 3);
		}
		check_image_t tile = {0}, geometry = {0};
		if (!checks_image_take(&tile, tile_width[v], tile_height[v]) || (closeup && !checks_image_take(&geometry, tile_width[v], tile_height[v]))) {
			checks_image_free(&tile); checks_image_free(&geometry); checks_image_free(&page); return false;
		}
		for (int g = 0; g < GROUPS; g++) for (int f = 0; f < body->mesh.faces[g]; f++) {
			vec_t tri[3]; double uv[3][2];
			for (int k = 0; k < 3; k++) {
				int index = body->mesh.face[g][f][k];
				tri[k] = checks_projection(posed[index], view);
				uv[k][0] = body->mesh.vertex[index].chart[0] / 256.; uv[k][1] = body->mesh.vertex[index].chart[1] / 256.;
			}
			checks_raster(&tile, tri, uv, atlas, scale, origin_x, origin_y, (int)(box.left * zoom), (int)(box.top * zoom));
			if (closeup) checks_raster(&geometry, tri, uv, NULL, scale, origin_x, origin_y, (int)(box.left * zoom), (int)(box.top * zoom));
			if (closeup) {
				for (int edge = 0; edge < 3; edge++) {
					int a = edge, b = (edge + 1) % 3;
					checks_line(&geometry, (int)lrint(origin_x + tri[a].x * scale - box.left * zoom),
						    (int)lrint(origin_y - tri[a].y * scale - box.top * zoom),
						    (int)lrint(origin_x + tri[b].x * scale - box.left * zoom),
						    (int)lrint(origin_y - tri[b].y * scale - box.top * zoom));
				}
			}
		}
		for (int w = 0; w < body->worn; w++) for (int f = 0; f < body->wear[w].faces; f++) {
			vec_t tri[3]; double uv[3][2];
			for (int k = 0; k < 3; k++) {
				int index = body->wear[w].face[f][k]; tri[k] = checks_projection(checks_wear_point(body,&body->wear[w],index,standing), view);
				uv[k][0] = body->wear[w].tex[index][0]; uv[k][1] = body->wear[w].tex[index][1];
			}
			checks_raster(&tile, tri, uv, atlas, scale, origin_x, origin_y, (int)(box.left * zoom), (int)(box.top * zoom));
			if (closeup) checks_raster(&geometry, tri, uv, NULL, scale, origin_x, origin_y, (int)(box.left * zoom), (int)(box.top * zoom));
			if (closeup) {
				for (int edge = 0; edge < 3; edge++) {
					int a = edge, b = (edge + 1) % 3;
					checks_line(&geometry, (int)lrint(origin_x + tri[a].x * scale - box.left * zoom),
							(int)lrint(origin_y - tri[a].y * scale - box.top * zoom),
							(int)lrint(origin_x + tri[b].x * scale - box.left * zoom),
							(int)lrint(origin_y - tri[b].y * scale - box.top * zoom));
				}
			}
		}
		for (int y = 0; y < tile.height; y++)
			memcpy(page.rgba + 4 * ((size_t)(row_top + y) * page.width + page_width), tile.rgba + 4 * (size_t)y * tile.width, 4 * (size_t)tile.width);
		if (closeup) for (int y = 0; y < geometry.height; y++)
			memcpy(page.rgba + 4 * ((size_t)(row_top + y) * page.width + 2 * page_width), geometry.rgba + 4 * (size_t)y * geometry.width, 4 * (size_t)geometry.width);
		checks_image_free(&tile); checks_image_free(&geometry);
		row_top += tile_height[v];
	}
	bool good = save_image_png(path, page.rgba, page.width, page.height);
	checks_image_free(&page);
	return good;
}

typedef struct { double rgb[3]; bool shown; } checks_colour_cell_t;
static int checks_double_order(const void *a,const void *b) {
	double x=*(const double *)a,y=*(const double *)b; return (x>y)-(x<y);
}

static bool checks_colour_cells(const check_image_t *model,const check_image_t *head,const drawing_t *drawing,box_t box,
				bool head_only,checks_colour_cell_t **out,int *width,int *height) {
	const int cw=(box.right-box.left)/8,ch=(box.bottom-box.top)/8;
	if(cw<1||ch<1||(size_t)cw>SIZE_MAX/(size_t)ch/sizeof **out) return false;
	checks_colour_cell_t *cells=calloc((size_t)cw*ch,sizeof *cells); if(!cells) return false;
	for(int cy=0;cy<ch;cy++) for(int cx=0;cx<cw;cx++) {
		int count=0; double sum[3]={0};
		for(int y=0;y<8;y++) for(int x=0;x<8;x++) {
			int px=cx*8+x,py=cy*8+y; bool shown; const uint8_t *rgb;
			if(model) {
				size_t at=(size_t)py*model->width+px; shown=model->depth[at]>-INFINITY; rgb=model->rgba+4*at;
				if(head_only) {
					size_t hat=(size_t)py*head->width+px; shown=shown&&head->depth[hat]>-INFINITY;
					for(int c=0;c<3&&shown;c++) if(abs((int)rgb[c]-(int)head->rgba[4*hat+c])>1) shown=false;
				}
			} else {
				int sx=box.left+px,sy=box.top+py; size_t at=(size_t)sy*drawing->sheet->width+sx;
				shown=drawing->sheet->figure[at]; rgb=drawing->sheet->rgb+3*at;
			}
			if(shown) { count++; for(int c=0;c<3;c++) sum[c]+=rgb[c]; }
		}
		checks_colour_cell_t *cell=&cells[(size_t)cy*cw+cx]; cell->shown=count>38;
		if(count) for(int c=0;c<3;c++) cell->rgb[c]=sum[c]/count;
	}
	*out=cells;*width=cw;*height=ch;return true;
}

static bool checks_colour_profile(const drawing_t *drawing,view_t view,box_t box,checks_colour_cell_t **out,int *width,int *height) {
	const box_t side=drawing->sheet->heads[VIEW_SIDE];const int cw=(side.right-side.left)/8,ch=(box.bottom-box.top)/8;
	if(cw<1||ch<1||(size_t)cw>SIZE_MAX/(size_t)ch/sizeof **out)return false;
	checks_colour_cell_t *cells=calloc((size_t)cw*ch,sizeof *cells);if(!cells)return false;
	const json_t *head=json_get(drawing->spec->json,"head"),*crowns=json_get(head,"crownY");
	double crown_side=side.top,crown_view=drawing->sheet->heads[view].top;
	if(crowns&&crowns->kind==JSON_ARRAY) {
		const json_t *a=json_at(crowns,VIEW_SIDE),*b=json_at(crowns,view);
		if(a&&a->kind==JSON_NUMBER)crown_side=a->number;if(b&&b->kind==JSON_NUMBER)crown_view=b->number;
	}
	const double slope=(drawing->spec->chin_side-crown_side)/(drawing->spec->chin_front-crown_view);
	for(int cy=0;cy<ch;cy++)for(int cx=0;cx<cw;cx++) {
		checks_colour_cell_t *cell=&cells[(size_t)cy*cw+cx];int count=0;double sum[3]={0};
		for(int y=0;y<8;y++) {
			double target_y=box.top+cy*8+y;
			int sy=(int)(crown_side+(target_y-crown_view)*slope);
			if(sy<0)sy=0;if(sy>=drawing->sheet->height)sy=drawing->sheet->height-1;
			for(int x=0;x<8;x++) {
				int sx=side.left+cx*8+x;size_t at=(size_t)sy*drawing->sheet->width+sx;
				if(drawing->sheet->figure[at]) { count++;for(int c=0;c<3;c++)sum[c]+=drawing->sheet->rgb[3*at+c]; }
			}
		}
		cell->shown=count>38;if(count)for(int c=0;c<3;c++)cell->rgb[c]=sum[c]/count;
	}
	*out=cells;*width=cw;*height=ch;return true;
}

static bool checks_colour_score(const body_t *body,const drawing_t *drawing,const atlas_t *atlas,view_t view,bool head_only,
				double *mean,double *p95,char error[CHARACTER_ERROR]) {
	const box_t art=head_only?drawing->sheet->heads[view]:drawing->sheet->body[view];
	box_t box={art.left>12?art.left-12:0,art.top>12?art.top-12:0,
		art.right+12<drawing->sheet->width?art.right+12:drawing->sheet->width,
		art.bottom+12<drawing->sheet->height?art.bottom+12:drawing->sheet->height};
	const bone_t *standing=head_only?body->rig.bind:rig_standing(&body->rig); vec_t posed[MESH_VERTICES]; mesh_pose(&body->mesh,standing,posed,NULL);
	double minx=INFINITY,maxx=-INFINITY,miny=INFINITY,maxy=-INFINITY,head_top=-INFINITY,skull_bottom=INFINITY;
	box_t panel=canvas_panel(GROUP_HEAD,256),neck_panel=canvas_panel(GROUP_NECK,256); double skull_minx=INFINITY,skull_maxx=-INFINITY,skull_miny=INFINITY,skull_maxy=-INFINITY;
	for(int i=0;i<body->mesh.vertices;i++) {
		const vertex_t *v=&body->mesh.vertex[i]; vec_t p=checks_projection(posed[i],view);
		if(!head_only|| (v->chart[0]>=panel.left&&v->chart[0]<=panel.right&&v->chart[1]>=panel.top&&v->chart[1]<=panel.bottom)) {
			if(p.x<minx)minx=p.x;if(p.x>maxx)maxx=p.x;if(p.y<miny)miny=p.y;if(p.y>maxy)maxy=p.y;
		}
		if(v->chart[0]>=panel.left&&v->chart[0]<=panel.right&&v->chart[1]>=panel.top&&v->chart[1]<panel.bottom) {
			if(p.x<skull_minx)skull_minx=p.x;if(p.x>skull_maxx)skull_maxx=p.x;
			if(p.y<skull_miny)skull_miny=p.y;if(p.y>skull_maxy)skull_maxy=p.y;
			if(p.y<skull_bottom)skull_bottom=p.y;
			if(p.y>head_top)head_top=p.y;
		}
	}
	const json_t *head=json_get(drawing->spec->json,"head");
	for(int w=0;w<body->worn;w++) {
		const wear_t *wear=&body->wear[w]; bool on_head=!strcmp(body->rig.names[wear->joint],"Head");
		for(int i=0;i<wear->points;i++) {
			vec_t p=checks_projection(checks_wear_point(body,wear,i,standing),view);
			if(!head_only||on_head) { if(p.x<minx)minx=p.x;if(p.x>maxx)maxx=p.x;if(p.y<miny)miny=p.y;if(p.y>maxy)maxy=p.y; }
			if(head_only&&on_head&&!json_get(head,"crownY")&&p.y>head_top)head_top=p.y;
		}
	}
	if(!isfinite(minx)||!isfinite(miny)||maxy<=miny) return character_fail(error,"A colour review has no visible model points");
	double scale,origin_x,origin_y;
	if(!head_only) {
		scale=(art.bottom-art.top)/(maxy-miny);
		origin_x=(art.left+art.right)*.5-(minx+maxx)*.5*scale;
		origin_y=art.top+maxy*scale;
	} else {
		const json_t *crown=json_get(head,"crownY");
		double top=(crown&&crown->kind==JSON_ARRAY&&json_at(crown,view)->kind==JSON_NUMBER)?json_at(crown,view)->number:drawing->sheet->heads[view].top;
		const double chin=view==VIEW_SIDE?drawing->spec->chin_side:drawing->spec->chin_front;
		scale=(chin-top)/(head_top-skull_bottom);
		if(view==VIEW_SIDE) {
			const json_t *profile=json_get(head,"profileX"),*tip=json_get(profile,"tip");
			if(!tip||tip->kind!=JSON_NUMBER) return character_fail(error,"The head profile has no tip mark");
			origin_x=tip->number-skull_minx*scale;
		} else {
			const json_t *mark=json_get(json_get(head,VIEW_NAMES[view]),"axis");
			if(!mark||mark->kind!=JSON_NUMBER)return character_fail(error,"The head has no view axis");
			origin_x=mark->number-(skull_minx+skull_maxx)*.5*scale;
		}
		origin_y=top+head_top*scale;
	}
	check_image_t model={0},head_image={0};
	if(!checks_image_take(&model,box.right-box.left,box.bottom-box.top)||
		(head_only&&!checks_image_take(&head_image,box.right-box.left,box.bottom-box.top))) {
		checks_image_free(&model);checks_image_free(&head_image);return character_fail(error,"The colour review does not fit in memory");
	}
	for(int g=0;g<GROUPS;g++) for(int f=0;f<body->mesh.faces[g];f++) {
		const int *face=body->mesh.face[g][f]; vec_t tri[3];double uv[3][2];bool skull_face=true;
		for(int k=0;k<3;k++) {
			int id=face[k];tri[k]=checks_projection(posed[id],view);
			uv[k][0]=body->mesh.vertex[id].chart[0]/256.;uv[k][1]=body->mesh.vertex[id].chart[1]/256.;
			const vertex_t *v=&body->mesh.vertex[id];
			bool in_head=v->chart[0]>=panel.left&&v->chart[0]<=panel.right&&v->chart[1]>=panel.top&&v->chart[1]<=panel.bottom;
			bool in_neck=v->chart[0]>=neck_panel.left&&v->chart[0]<=neck_panel.right&&v->chart[1]>=neck_panel.top&&v->chart[1]<=neck_panel.bottom;
			if(!in_head&&!in_neck) skull_face=false;
		}
		checks_raster(&model,tri,uv,atlas,scale,origin_x,origin_y,box.left,box.top);
		if(head_only&&skull_face) checks_raster(&head_image,tri,uv,atlas,scale,origin_x,origin_y,box.left,box.top);
	}
	for(int w=0;w<body->worn;w++) {
		const wear_t *wear=&body->wear[w];bool on_head=!strcmp(body->rig.names[wear->joint],"Head");
		for(int f=0;f<wear->faces;f++) {
			vec_t tri[3];double uv[3][2];
			for(int k=0;k<3;k++) { int id=wear->face[f][k];tri[k]=checks_projection(checks_wear_point(body,wear,id,standing),view);uv[k][0]=wear->tex[id][0];uv[k][1]=wear->tex[id][1]; }
			if(!head_only||on_head) checks_raster(&model,tri,uv,atlas,scale,origin_x,origin_y,box.left,box.top);
			if(head_only&&on_head) checks_raster(&head_image,tri,uv,atlas,scale,origin_x,origin_y,box.left,box.top);
		}
	}
	checks_colour_cell_t *ours=NULL,*theirs=NULL,*profile=NULL;int width=0,height=0,tw=0,th=0,pw=0,ph=0;
	bool good=checks_colour_cells(&model,head_only?&head_image:NULL,drawing,box,head_only,&ours,&width,&height)&&
		checks_colour_cells(NULL,NULL,drawing,box,false,&theirs,&tw,&th);
	if(good&&head_only&&view!=VIEW_SIDE)good=checks_colour_profile(drawing,view,box,&profile,&pw,&ph);
	if(!good||width!=tw||height!=th||(profile&&ph!=height)) { free(ours);free(theirs);free(profile);checks_image_free(&model);checks_image_free(&head_image);return character_fail(error,"The colour review does not fit in memory"); }
	double *dist=malloc(sizeof *dist*(size_t)width*height);int found=0,reach=head_only?4:8;
	if(!dist) { free(ours);free(theirs);free(profile);checks_image_free(&model);checks_image_free(&head_image);return character_fail(error,"The colour review does not fit in memory"); }
	for(int y=0;y<height;y++) for(int x=0;x<width;x++) {
		checks_colour_cell_t *a=&ours[(size_t)y*width+x];if(!a->shown)continue;
		double best=200;
		for(int dy=-reach;dy<=reach;dy++) for(int dx=-3;dx<=3;dx++) {
			int yy=y+dy,xx=x+dx;if(yy<0||yy>=height||xx<0||xx>=width)continue;
			checks_colour_cell_t *b=&theirs[(size_t)yy*width+xx];if(!b->shown)continue;
			double d=hypot(hypot(a->rgb[0]-b->rgb[0],a->rgb[1]-b->rgb[1]),a->rgb[2]-b->rgb[2]);if(d<best)best=d;
		}
		if(profile)for(int dy=-reach;dy<=reach;dy++) {
			int yy=y+dy;if(yy<0||yy>=ph)continue;
			for(int xx=0;xx<pw;xx++) { checks_colour_cell_t *b=&profile[(size_t)yy*pw+xx];if(!b->shown)continue;
				double d=hypot(hypot(a->rgb[0]-b->rgb[0],a->rgb[1]-b->rgb[1]),a->rgb[2]-b->rgb[2]);if(d<best)best=d;
			}
		}
		dist[found++]=best;
	}
	if(!found) { free(ours);free(theirs);free(profile);free(dist);checks_image_free(&model);checks_image_free(&head_image);return character_fail(error,"The colour review has no covered cells"); }
	qsort(dist,(size_t)found,sizeof *dist,checks_double_order);double sum=0;for(int i=0;i<found;i++)sum+=dist[i];
	double at=.95*(found-1),fraction=at-floor(at);int lower=(int)floor(at),upper=lower+1<found?lower+1:lower;
	*mean=sum/found;*p95=dist[lower]+fraction*(dist[upper]-dist[lower]);
	free(ours);free(theirs);free(profile);free(dist);checks_image_free(&model);checks_image_free(&head_image);return true;
}

static bool checks_walk_picture(const char *path, const body_t *body, const atlas_t *atlas) {
	int take_id = -1;
	for (int t = 0; t < body->rig.takes; t++) if (!strcmp(body->rig.take[t].name, "walk")) take_id = t;
	if (take_id < 0 || body->rig.take[take_id].frames < 1) return false;
	const take_t *take = &body->rig.take[take_id];
	const int tile_w = 300, tile_h = 420, steps = 4;
	check_image_t page = {0};
	if (!checks_image_take(&page, tile_w * steps, tile_h * 2)) return false;
	for (int row = 0; row < 2; row++) for (int step = 0; step < steps; step++) {
		int frame = step * take->frames / steps;
		vec_t posed[MESH_VERTICES]; mesh_pose(&body->mesh, take->pose[frame], posed, NULL);
		vec_t worn[WEAR_PARTS][WEAR_POINTS];
		for (int w = 0; w < body->worn; w++) for (int i = 0; i < body->wear[w].points; i++) {
			worn[w][i] = checks_wear_point(body,&body->wear[w],i,take->pose[frame]);
		}
		const view_t view = row ? VIEW_BACK : VIEW_FRONT;
		double min_x = INFINITY, max_x = -INFINITY, min_y = INFINITY, max_y = -INFINITY;
		for (int i = 0; i < body->mesh.vertices; i++) { vec_t p = checks_projection(posed[i], view); min_x = fmin(min_x,p.x); max_x = fmax(max_x,p.x); min_y = fmin(min_y,p.y); max_y = fmax(max_y,p.y); }
		for (int w = 0; w < body->worn; w++) for (int i = 0; i < body->wear[w].points; i++) {
			vec_t p = checks_projection(worn[w][i], view); min_x = fmin(min_x,p.x); max_x = fmax(max_x,p.x); min_y = fmin(min_y,p.y); max_y = fmax(max_y,p.y);
		}
		double span_x = fmax(max_x-min_x, 1e-6), span_y = fmax(max_y-min_y, 1e-6);
		double scale = fmin((tile_w-20)/span_x,(tile_h-28)/span_y);
		double origin_x = step * tile_w + (tile_w - span_x * scale) * .5 - min_x * scale;
		double origin_y = row * tile_h + 14 + (max_y * scale);
		for (int g = 0; g < GROUPS; g++) for (int f = 0; f < body->mesh.faces[g]; f++) {
			vec_t tri[3]; double uv[3][2];
			for (int k = 0; k < 3; k++) { int v = body->mesh.face[g][f][k]; tri[k] = checks_projection(posed[v],view); uv[k][0] = body->mesh.vertex[v].chart[0]/256.; uv[k][1] = body->mesh.vertex[v].chart[1]/256.; }
			checks_raster(&page,tri,uv,atlas,scale,origin_x,origin_y,0,0);
		}
		for (int w = 0; w < body->worn; w++) for (int f = 0; f < body->wear[w].faces; f++) {
			vec_t tri[3]; double uv[3][2];
			for (int k = 0; k < 3; k++) { int v = body->wear[w].face[f][k]; tri[k] = checks_projection(worn[w][v],view); uv[k][0] = body->wear[w].tex[v][0]; uv[k][1] = body->wear[w].tex[v][1]; }
			checks_raster(&page,tri,uv,atlas,scale,origin_x,origin_y,0,0);
		}
	}
	bool good = save_image_png(path,page.rgba,page.width,page.height); checks_image_free(&page); return good;
}

static void checks_span_add(check_span_t *s, double value) {
	if (!s->found) s->low = s->high = value, s->found = true;
	else if (value < s->low) s->low = value;
	else if (value > s->high) s->high = value;
}

/* Intersection of a posed triangle with a horizontal plane, measured along X or Z. */
static void checks_cut_triangle(const vec_t p[3], double y, int axis, check_span_t *span) {
	for (int i = 0; i < 3; i++) {
		vec_t a = p[i], b = p[(i + 1) % 3];
		if ((a.y <= y && b.y > y) || (b.y <= y && a.y > y)) {
			double t = (y - a.y) / (b.y - a.y);
			checks_span_add(span, a.at[axis] + t * (b.at[axis] - a.at[axis]));
		}
	}
}

static bool checks_triangle_interval(const vec_t p[3], double y, int axis, double *low, double *high) {
	double found[6]; int count = 0;
	for (int i = 0; i < 3; i++) {
		vec_t a = p[i], b = p[(i + 1) % 3];
		if ((a.y <= y && b.y > y) || (b.y <= y && a.y > y)) {
			double t = (y - a.y) / (b.y - a.y);
			found[count++] = a.at[axis] + t * (b.at[axis] - a.at[axis]);
		}
	}
	if (count < 2) return false;
	*low = *high = found[0];
	for (int i = 1; i < count; i++) { if (found[i] < *low) *low = found[i]; if (found[i] > *high) *high = found[i]; }
	return true;
}

static bool checks_limb_face(const body_t *body, const rig_t *rig, const int face[3]);

static double checks_model_gap(const body_t *body, const vec_t *posed, double y) {
	double left_arm = -INFINITY, left_body = -INFINITY, right_arm = INFINITY, right_body = INFINITY;
	for (int g = 0; g < GROUPS; g++) for (int f = 0; f < body->mesh.faces[g]; f++) {
		const int *face = body->mesh.face[g][f];
		vec_t tri[3] = {posed[face[0]], posed[face[1]], posed[face[2]]};
		double lo, hi;
		if (!checks_triangle_interval(tri, y, 0, &lo, &hi)) continue;
		bool arm = checks_limb_face(body, &body->rig, face);
		double middle = (lo + hi) * .5;
		if (arm) {
			if (middle < 0 && hi < 0 && hi > left_arm) left_arm = hi;
			if (middle > 0 && lo > 0 && lo < right_arm) right_arm = lo;
		} else {
			if (middle < 0 && lo < 0 && lo < left_body) left_body = lo;
			if (middle > 0 && hi > 0 && hi > right_body) right_body = hi;
		}
	}
	if (!isfinite(left_arm + left_body + right_arm + right_body)) return NAN;
	return ((left_body - left_arm) + (right_arm - right_body)) * .5;
}

typedef struct { view_t view; const char *point; double target, height, sheet_x, sheet_y; } check_point_t;

static void checks_point_add(check_point_t *rows, int *count, const drawing_t *drawn, view_t view, const char *name,
			     double target, double height) {
	check_point_t *p = &rows[(*count)++];
	*p = (check_point_t){view, name, target, height, NAN, NAN};
	if (!isfinite(target)) return;
	double x = view == VIEW_FRONT ? drawn->spec->axes[view] - target / drawn->scale[VIEW_FRONT] :
		drawn->spec->axes[view] + (drawing_ahead(drawn, drawn->spec->axes[view]) - target) / drawn->scale[VIEW_SIDE];
	p->sheet_x = nearbyint(x * 10) / 10;
	p->sheet_y = nearbyint(drawing_row(drawn, view, height) * 10) / 10;
}

static double checks_view_height(const drawing_t *drawing, view_t view, double row) {
	return (drawing->floor[view] - row) * drawing->scale[view];
}

static double checks_point_cut(const body_t *body, const vec_t *posed, double y, view_t view, bool neck, bool back) {
	int axis = view == VIEW_SIDE ? 2 : 0;
	check_span_t span = {0};
	for (int g = 0; g < GROUPS; g++) {
		if (neck ? g != GROUP_NECK : (g != GROUP_TORSO && g != GROUP_TROUSERS)) continue;
		for (int f = 0; f < body->mesh.faces[g]; f++) {
			vec_t tri[3];
			for (int k = 0; k < 3; k++) tri[k] = posed[body->mesh.face[g][f][k]];
			checks_cut_triangle(tri, y, axis, &span);
		}
	}
	if (!span.found) return NAN;
	return (back ? span.low : span.high) - (axis == 0 ? 0 : 0);
}

static bool checks_points(FILE *out, const body_t *body, const sources_t *sources, char error[CHARACTER_ERROR]) {
	const drawing_t *drawn = &sources->drawn;
	check_point_t rows[24]; int count = 0;
	const spec_t *spec = &sources->spec;
	const double neck = drawing_height(drawn, drawn->neck_row);
	checks_point_add(rows, &count, drawn, VIEW_FRONT, "neck", drawing_metres(drawn, MEASURE_NECK) * .5, neck);
	const int front_order[] = {FRONT_CHEST, FRONT_WAIST, FRONT_HIPS, FRONT_ARMPIT};
	for (int n = 0; n < 4; n++) {
		int p = front_order[n];
		double height = drawing_height(drawn, spec->front[p][1]);
		checks_point_add(rows, &count, drawn, VIEW_FRONT, FRONT_NAMES[p], trunk_half(&sources->trunk, height), height);
	}
	const int side_order[] = {SIDE_CHEST_BACK, SIDE_CHEST_FRONT, SIDE_WAIST_BACK, SIDE_WAIST_FRONT, SIDE_HIPS_BACK, SIDE_HIPS_FRONT};
	for (int n = 0; n < SIDE_POINTS; n++) {
		int p = side_order[n];
		double height = checks_view_height(drawn, VIEW_SIDE, spec->side[p][1]), back, front;
		drawing_profile(drawn, height, &back, &front);
		checks_point_add(rows, &count, drawn, VIEW_SIDE, SIDE_NAMES[p], strstr(SIDE_NAMES[p], "Back") ? back : front, height);
	}
	const int stations[3] = {ARM_SHOULDER, ARM_ELBOW, ARM_WRIST};
	const char *const labels[3] = {"shoulder", "elbow", "wrist"};
	for (int k = 0; k < 3; k++) {
		int s = stations[k];
		vec_t shoulder = arm_centre(&sources->arm, 0.);
		double height = k == 0 ? shoulder.y : drawing_height(drawn, spec->arm[s][1]);
		double across = k == 0 ? shoulder.x : drawing_reach(drawn, height);
		checks_point_add(rows, &count, drawn, VIEW_FRONT, labels[k], across, height);
		if (k) checks_point_add(rows, &count, drawn, VIEW_SIDE, labels[k], drawing_ahead(drawn, spec->side_arm[s][0]), height);
	}
	if (!spec->shorts) checks_point_add(rows, &count, drawn, VIEW_FRONT, "knee", NAN, drawing_height(drawn, spec->levels[LEVEL_KNEE]));
	checks_point_add(rows, &count, drawn, VIEW_FRONT, "fork", NAN, drawing_fork(drawn));
	vec_t posed[MESH_VERTICES]; mesh_pose(&body->mesh, rig_standing(&body->rig), posed, NULL);
	const list_t *hips = mesh_section(&body->mesh, "hips"), *sole_l = mesh_section(&body->mesh, "shoeSoleL"), *sole_r = mesh_section(&body->mesh, "shoeSoleR");
	double xlo = INFINITY, xhi = -INFINITY, zsum = 0;
	if (hips) for (int i = 0; i < hips->count; i++) { double x = posed[hips->at[i]].x; if (x < xlo) xlo = x; if (x > xhi) xhi = x; }
	if (sole_l && sole_r && sole_l->count && sole_r->count) {
		double low[2] = {INFINITY, INFINITY}, high[2] = {-INFINITY, -INFINITY}; const list_t *soles[2] = {sole_l, sole_r};
		for (int s = 0; s < 2; s++) for (int i = 0; i < soles[s]->count; i++) { double z = posed[soles[s]->at[i]].z; if (z < low[s]) low[s] = z; if (z > high[s]) high[s] = z; }
		zsum = ((low[0] + high[0]) + (low[1] + high[1])) * .25;
	}
	vec_t centre = vec((xlo + xhi) * .5, 0, zsum);
	const bone_t *stand = rig_standing(&body->rig);
	fputs("{\"points\":[", out);
	for (int i = 0; i < count; i++) {
		check_point_t *r = &rows[i]; double across = NAN, y = NAN;
		if (!strcmp(r->point, "shoulder") || !strcmp(r->point, "elbow") || !strcmp(r->point, "wrist")) {
			const char *joint_name = !strcmp(r->point, "shoulder") ? "LeftArm" : !strcmp(r->point, "elbow") ? "LeftForeArm" : "LeftHand";
			int joint = rig_joint(&body->rig, joint_name);
			if (joint >= 0) {
				vec_t p = vec_sub(stand[joint].move, centre); across = r->view == VIEW_FRONT ? p.x : p.z; y = p.y;
			}
		} else if (!strcmp(r->point, "knee") || !strcmp(r->point, "fork")) {
			if (!strcmp(r->point, "knee")) { int j = rig_joint(&body->rig, "LeftLeg"); if (j >= 0) y = stand[j].move.y; }
			else { const list_t *socket = mesh_section(&body->mesh, "socketL"); y = INFINITY; if (socket) for (int j = 0; j < socket->count; j++) if (posed[socket->at[j]].y < y) y = posed[socket->at[j]].y; }
		} else if (!strcmp(r->point, "armpit")) {
			const list_t *pit = mesh_section(&body->mesh, "armWidthL");
			if (pit && pit->count) { vec_t p = vec_sub(posed[pit->at[0]], centre); across = r->view == VIEW_FRONT ? p.x : p.z; y = p.y; }
		} else {
			y = r->height;
			double axis_value = checks_point_cut(body, posed, y, r->view, !strcmp(r->point, "neck"), strstr(r->point, "Back") != NULL);
			if (isfinite(axis_value)) {
				if (r->view == VIEW_FRONT) across = axis_value - centre.x;
				else across = axis_value - centre.z;
			}
		}
		double dx = isfinite(r->target) && isfinite(across) ? across - r->target : 0;
		double off = hypot(dx, y - r->height) * 1000;
		if (i) fputc(',', out);
		fprintf(out, "{\"view\":\"%s\",\"point\":\"%s\",\"sheet\":[", VIEW_NAMES[r->view], r->point);
		if (isfinite(r->sheet_x)) fprintf(out, "%.1f,%.1f", r->sheet_x, r->sheet_y); else fputs("null,null", out);
		fputs("],\"target\":[", out);
		if (isfinite(r->target)) fprintf(out, "%.4f,%.4f", r->target, r->height); else fprintf(out, "null,%.4f", r->height);
		fputs("],\"model\":[", out);
		if (isfinite(across)) fprintf(out, "%.4f,%.4f", across, y); else fprintf(out, "null,%.4f", y);
		fprintf(out, "],\"off\":%.1f}", nearbyint(off * 10) / 10);
	}
	fputs("]}\n", out);
	return !ferror(out);
}

static json_t *checks_json_file(const char *path, char error[CHARACTER_ERROR]) {
	FILE *file = fopen(path, "rb"); if (!file) return NULL;
	if (fseek(file, 0, SEEK_END)) { fclose(file); return NULL; }
	long end = ftell(file); rewind(file);
	char *text = end >= 0 ? malloc((size_t)end + 1) : NULL;
	bool good = text && fread(text, 1, (size_t)end, file) == (size_t)end;
	fclose(file);
	if (!good) { free(text); return NULL; }
	text[end] = 0; json_t *root = json_parse(text, (size_t)end, error); free(text); return root;
}

static double checks_number(const json_t *object, const char *key) {
	const json_t *value = json_get(object, key);
	return value && value->kind == JSON_NUMBER ? value->number : NAN;
}

static void checks_json_number(FILE *out, double value) {
	if (isfinite(value)) fprintf(out, "%.1f", value); else fputs("null", out);
}

static void checks_json_precise(FILE *out,double value,int precision) {
	if(isfinite(value)) fprintf(out,"%.*f",precision,value); else fputs("null",out);
}

static double checks_outline_mean(const json_t *outline, const char *view, const char *key, double low, double high, bool exempt) {
	if (exempt) return NAN;
	const json_t *rows = json_get(json_get(outline, view), key);
	double sum = 0; int count = 0;
	for (const json_t *row = rows ? rows->first : NULL; row; row = row->next) {
		double share = strtod(row->key, NULL), off = checks_number(row, "difference");
		if (share >= low && share <= high && isfinite(off)) sum += fabs(off), count++;
	}
	return count ? sum / count : NAN;
}

static bool checks_mark_moved(const sources_t *sources, view_t view, const char *key) {
	const spec_t *s=&sources->spec; const drawing_t *d=&sources->drawn;
	if(view==VIEW_FRONT) {
		int p=-1;
		for(int k=0;k<FRONT_POINTS;k++) if(!strcmp(key,FRONT_NAMES[k])) p=k;
		if(p<0||!isfinite(s->front[p][0])) return false;
		double height=drawing_height(d,s->front[p][1]);
		double across=fabs(s->front[p][0]-s->axes[VIEW_FRONT])*d->scale[VIEW_FRONT];
		double expected=p==FRONT_NECK?drawing_metres(d,MEASURE_NECK)*.5:
			(height<SECTIONS_TRUNK_FROM*d->stature?drawing_girth(d,height):drawing_trunk(d,height));
		return fabs(across-expected)>SECTIONS_MOVED*d->scale[VIEW_FRONT];
	}
	int p=-1; for(int k=0;k<SIDE_POINTS;k++) if(!strcmp(key,SIDE_NAMES[k])) p=k;
	if(p<0||!isfinite(s->side[p][0])) return false;
	double height=checks_view_height(d,VIEW_SIDE,s->side[p][1]),back,front;
	drawing_profile(d,height,&back,&front);
	double ahead=drawing_ahead(d,s->side[p][0]), expected=strstr(key,"Back")?back:front;
	return fabs(ahead-expected)>SECTIONS_MOVED*d->scale[VIEW_SIDE];
}

static bool checks_measure_stated(const spec_t *s, measure_t measure) { return isfinite(s->stated[measure]); }

static bool checks_proportions(const body_t *body,const sources_t *sources,double *head_mm,double *drawn_head_mm,
			       double *hand_share,double *foot_share,double loop[4]) {
	const bone_t *standing=rig_standing(&body->rig); vec_t posed[MESH_VERTICES];
	mesh_pose(&body->mesh,standing,posed,NULL);
	const box_t panel=canvas_panel(GROUP_HEAD,256); double low=INFINITY,high=-INFINITY;
	for(int i=0;i<body->mesh.vertices;i++) {
		const vertex_t *v=&body->mesh.vertex[i];
		if(v->chart[0]>=panel.left&&v->chart[0]<=panel.right&&v->chart[1]>=panel.top&&v->chart[1]<=panel.bottom) {
			if(posed[i].y<low) low=posed[i].y; if(posed[i].y>high) high=posed[i].y;
		}
	}
	const json_t *head=json_get(sources->spec.json,"head"),*crown=json_get(head,"crownY");
	if(!(crown&&crown->kind==JSON_ARRAY&&crown->count>0)) for(int w=0;w<body->worn;w++) for(int i=0;i<body->wear[w].points;i++) {
		const wear_t *wear=&body->wear[w]; double u=wear->tex[i][0]*256,v=wear->tex[i][1]*256;
		if(u>=panel.left&&u<=panel.right&&v>=panel.top&&v<=panel.bottom) {
			double y=checks_wear_point(body,wear,i,standing).y; if(y>high) high=y;
		}
	}
	if(!isfinite(low)||!isfinite(high)) return false;
	*head_mm=(high-low)*1000;
	*drawn_head_mm=drawing_metres(&sources->drawn,MEASURE_HEAD)*1000;
	if(crown&&crown->kind==JSON_ARRAY&&crown->count>0&&json_at(crown,0)->kind==JSON_NUMBER) {
		const json_t *landmarks=json_get(head,"landmarks"),*chin=json_get(landmarks,"chin");
		const double chin_y=json_at(chin,1)->number, crown_y=json_at(crown,0)->number, top=sources->drawn.sheet->heads[VIEW_FRONT].top;
		if(fabs(chin_y-top)>1e-9) *drawn_head_mm*=fabs(chin_y-crown_y)/fabs(chin_y-top);
	}
	build_t build; char error[CHARACTER_ERROR]={0};
	if(!fitting_measure(&build,&body->mesh,&body->rig,&sources->arm,error)) return false;
	*hand_share=build.hand*.223/sources->drawn.stature;
	*foot_share=build.foot*.324/sources->drawn.stature;
	const list_t *lower=mesh_section(&body->mesh,YOKE_LOWER_NAME),*pit=mesh_section(&body->mesh,"armWidthL");
	if(!lower||!pit||pit->count<1) return false;
	int half[MESH_LIST]; int count=yoke_half(posed,lower,half,error);
	if(count<=YOKE_CORNER) return false;
	loop[0]=posed[half[0]].y/sources->drawn.stature;
	loop[1]=posed[half[count-1]].y/sources->drawn.stature;
	loop[2]=posed[half[YOKE_CORNER]].y/sources->drawn.stature;
	loop[3]=posed[pit->at[0]].y/sources->drawn.stature;
	return true;
}

static void checks_misplaced_marks(const sources_t *sources,double out[3]) {
	for(int i=0;i<3;i++) out[i]=NAN;
	const drawing_t *d=&sources->drawn; const spec_t *s=&sources->spec;
	const double *sleeve=s->arm[ARM_SLEEVE],*wrist=s->arm[ARM_WRIST];
	double along_x=wrist[0]-sleeve[0],along_y=wrist[1]-sleeve[1],length=hypot(along_x,along_y);
	if(length>0) {
		double nx=along_y/length,ny=-along_x/length;
		double reach=.075*d->stature/d->scale[VIEW_FRONT];
		const double keys[2][2]={{s->arm[ARM_ELBOW][0],s->arm[ARM_ELBOW][1]},
			{s->arm[ARM_WRIST][0],s->arm[ARM_WRIST][1]}};
		for(int k=0;k<2;k++) {
			double across[2]={0,0};
			for(int way=0;way<2;way++) for(int sign=0;sign<2;sign++) {
				const int direction=way?-1:1, side=sign?-1:1; double stop=0;
				for(double step=0;step<reach;step+=.5) {
					int x=(int)nearbyint(s->axes[VIEW_FRONT]+direction*(keys[k][0]-s->axes[VIEW_FRONT]+side*step*nx));
					int y=(int)nearbyint(keys[k][1]+side*step*ny);
					if(x<0)x=0;if(x>=d->sheet->width)x=d->sheet->width-1;
					bool inside=y>=0&&y<d->sheet->height&&d->sheet->figure[(size_t)y*d->sheet->width+x];
					if(!inside){stop=step;break;} stop=step;
				}
				across[sign]+=stop*.5;
			}
			if(fmax(across[0],across[1])<reach-1) out[k]=fabs(across[0]-across[1])*.5*d->scale[VIEW_FRONT]*1000;
		}
	}
	const double *pit=s->front[FRONT_ARMPIT];
	if(d->spread_arms&&isfinite(pit[0])) {
		const box_t box=d->sheet->body[VIEW_FRONT]; const int axis=(int)nearbyint(s->axes[VIEW_FRONT]);
		const int reach=(int)fmax(axis-box.left,box.right-axis),start=(int)nearbyint(s->arm[ARM_SHOULDER][1]);
		const int end=(int)nearbyint(s->levels[LEVEL_HEM]); double rows=0;int found=0;
		for(int way=0;way<2;way++) {
			for(int y=start;y<end;y++) {
				int last=-1,missing=0;
				for(int away=(int)(.06*(box.bottom-box.top));away<reach;away++) {
					int x=axis+(way?-away:away); if(x<0)x=0;if(x>=d->sheet->width)x=d->sheet->width-1;
					if(d->sheet->figure[(size_t)y*d->sheet->width+x]) last=away;
				}
				if(last>=0) {
					for(int away=(int)(.06*(box.bottom-box.top));away<last;away++) {
						int x=axis+(way?-away:away); if(x<0)x=0;if(x>=d->sheet->width)x=d->sheet->width-1;
						missing+=!d->sheet->figure[(size_t)y*d->sheet->width+x];
					}
					if(missing>=3) { rows+=y; found++;break; }
				}
			}
		}
		if(found) { double seen=drawing_height(d,rows/found),stated=drawing_height(d,pit[1]); out[2]=fabs(stated-seen)*1000; }
	}
}

typedef struct {
	int triangles, max_influences, bad_weights, bad_uv, bad_uv_area;
	int walk_frames, first_bad_frame, bad_walk_triangles, bad_walk_normals;
	double max_seam_gap_mm;
	double bind_stretch[GROUPS], walk_stretch[GROUPS];
	bool clips_ok;
} checks_integrity_t;

static double checks_texel_stretch(const vec_t p[3],const double uv[3][2]) {
	vec_t abv=vec_sub(p[1],p[0]),acv=vec_sub(p[2],p[0]),bcv=vec_sub(p[2],p[1]);
	double ab=vec_length(abv),ac=vec_length(acv),bc=vec_length(bcv);
	if(ab<=1e-12) return INFINITY;
	double x=(ab*ab+ac*ac-bc*bc)/(2*ab);
	double area=(uv[1][0]-uv[0][0])*(uv[2][1]-uv[0][1])-(uv[1][1]-uv[0][1])*(uv[2][0]-uv[0][0]);
	double y=copysign(sqrt(fmax(0,ac*ac-x*x)),area);
	if(fabs(y)<1e-8) return INFINITY;
	double gx[3]={-1/ab,1/ab,0},gy[3]={(x/ab-1)/y,-x/(ab*y),1/y};
	double a=0,b=0,c=0,d=0;
	for(int i=0;i<3;i++) a+=uv[i][0]*gx[i],b+=uv[i][0]*gy[i],c+=uv[i][1]*gx[i],d+=uv[i][1]*gy[i];
	double total=hypot(a+d,c-b),diff=hypot(a-d,c+b),large=fmax(total,diff),small=fmin(total,diff);
	return large>small?(large+small)/(large-small):INFINITY;
}

static checks_integrity_t checks_integrity(const body_t *body) {
	static const char *const expected[] = {"idle","walk","run","jump","jump-running"};
	checks_integrity_t r={0};
	r.first_bad_frame=-1;
	for(int t=0;t<(int)(sizeof expected/sizeof expected[0]);t++) {
		bool found=false; for(int k=0;k<body->rig.takes;k++) if(!strcmp(body->rig.take[k].name,expected[t])) found=true;
		if(!found) r.clips_ok=false;
	}
	if(body->rig.takes==(int)(sizeof expected/sizeof expected[0])) r.clips_ok=true;
	else r.clips_ok=false;
	for(int i=0;i<body->mesh.vertices;i++) {
		const vertex_t *v=&body->mesh.vertex[i]; r.max_influences=r.max_influences>v->holds?r.max_influences:v->holds;
		double sum=0; if(v->holds<1||v->holds>MESH_HOLDS) r.bad_weights++;
		for(int h=0;h<v->holds&&h<MESH_HOLDS;h++) { sum+=v->hold[h].weight; if(v->hold[h].weight<0||!isfinite(v->hold[h].weight)) r.bad_weights++; }
		if(fabs(sum-1)>1e-6) r.bad_weights++;
		if(v->chart[0]<0||v->chart[0]>256||v->chart[1]<0||v->chart[1]>256) r.bad_uv++;
	}
	for(int g=0;g<GROUPS;g++) for(int f=0;f<body->mesh.faces[g];f++) {
		const int *face=body->mesh.face[g][f]; r.triangles++;
		const double ax=body->mesh.vertex[face[1]].chart[0]-body->mesh.vertex[face[0]].chart[0];
		const double ay=body->mesh.vertex[face[1]].chart[1]-body->mesh.vertex[face[0]].chart[1];
		const double bx=body->mesh.vertex[face[2]].chart[0]-body->mesh.vertex[face[0]].chart[0];
		const double by=body->mesh.vertex[face[2]].chart[1]-body->mesh.vertex[face[0]].chart[1];
		if(fabs(ax*by-ay*bx)<1e-12) r.bad_uv_area++;
	}
	for(int w=0;w<body->worn;w++) r.triangles+=body->wear[w].faces;
	vec_t posed[MESH_VERTICES],normals[MESH_VERTICES];
	mesh_pose(&body->mesh,body->rig.bind,posed,normals);
	for(int g=0;g<GROUPS;g++) for(int f=0;f<body->mesh.faces[g];f++) {
		const int *face=body->mesh.face[g][f]; vec_t p[3]; double uv[3][2];
		for(int k=0;k<3;k++) p[k]=posed[face[k]],uv[k][0]=body->mesh.vertex[face[k]].chart[0],uv[k][1]=body->mesh.vertex[face[k]].chart[1];
		double strain=checks_texel_stretch(p,uv); if(strain>r.bind_stretch[g]) r.bind_stretch[g]=strain;
	}
	int walk=-1; for(int t=0;t<body->rig.takes;t++) if(!strcmp(body->rig.take[t].name,"walk")) walk=t;
	if(walk>=0) {
		const take_t *take=&body->rig.take[walk]; r.walk_frames=take->frames;
		int weld[MESH_VERTICES];
		vec_t bind[MESH_VERTICES],normals[MESH_VERTICES],p[MESH_VERTICES],n[MESH_VERTICES];
		mesh_pose(&body->mesh,body->rig.bind,bind,normals);
		int unique=mesh_weld(bind,body->mesh.vertices,5,weld);
		int first[MESH_VERTICES]; for(int i=0;i<unique;i++) first[i]=-1;
		for(int i=0;i<body->mesh.vertices;i++) if(first[weld[i]]<0) first[weld[i]]=i;
		for(int sample=-2;sample<take->frames;sample++) {
			const bone_t *pose=sample==-2?body->rig.bind:sample==-1?rig_standing(&body->rig):take->pose[sample];
			mesh_pose(&body->mesh,pose,p,n);
			for(int i=0;i<body->mesh.vertices;i++) {
				double gap=vec_length(vec_sub(p[i],p[first[weld[i]]]))*1000;
				if(gap>r.max_seam_gap_mm) r.max_seam_gap_mm=gap;
			}
		}
		for(int frame=0;frame<take->frames;frame++) {
			mesh_pose(&body->mesh,take->pose[frame],p,n);
			int before=r.bad_walk_triangles+r.bad_walk_normals;
			for(int i=0;i<body->mesh.vertices;i++) if(!isfinite(p[i].x)||!isfinite(p[i].y)||!isfinite(p[i].z)||vec_length(n[i])<1e-4) r.bad_walk_normals++;
			for(int g=0;g<GROUPS;g++) for(int f=0;f<body->mesh.faces[g];f++) {
				const int *v=body->mesh.face[g][f]; vec_t a=vec_sub(p[v[1]],p[v[0]]),b=vec_sub(p[v[2]],p[v[0]]);
				if(vec_length(vec_cross(a,b))*.5<=1e-12) r.bad_walk_triangles++;
				double uv[3][2]; vec_t tri[3]; for(int k=0;k<3;k++) tri[k]=p[v[k]],uv[k][0]=body->mesh.vertex[v[k]].chart[0],uv[k][1]=body->mesh.vertex[v[k]].chart[1];
				double strain=checks_texel_stretch(tri,uv); if(strain>r.walk_stretch[g]) r.walk_stretch[g]=strain;
			}
			if(before<r.bad_walk_triangles+r.bad_walk_normals&&r.first_bad_frame<0) r.first_bad_frame=frame;
		}
	}
	return r;
}

#define CHECK_SHOULDER_FACES (2 * MESH_GROUP_FACES)
typedef struct { int a,b,face; } checks_shoulder_edge_t;
typedef struct { int vertex[3]; vec_t normal; bool meant; } checks_shoulder_face_t;
static int checks_shoulder_edge_order(const void *a,const void *b) {
	const checks_shoulder_edge_t *x=a,*y=b;
	if(x->a!=y->a)return (x->a>y->a)-(x->a<y->a);
	if(x->b!=y->b)return (x->b>y->b)-(x->b<y->b);
	return (x->face>y->face)-(x->face<y->face);
}
static int checks_shoulder_int_order(const void *a,const void *b) {
	int x=*(const int *)a,y=*(const int *)b;return (x>y)-(x<y);
}
static bool checks_shoulder(const body_t *body,const sources_t *sources,const double loop[4],
			    int *folds,int *front_rings,int *back_rings) {
	vec_t posed[MESH_VERTICES],bind[MESH_VERTICES];mesh_pose(&body->mesh,rig_standing(&body->rig),posed,NULL);mesh_pose(&body->mesh,body->rig.bind,bind,NULL);
	int weld[MESH_VERTICES],unique=mesh_weld(posed,body->mesh.vertices,5,weld),first[MESH_VERTICES];
	vec_t point[MESH_VERTICES];for(int i=0;i<unique;i++)first[i]=-1;
	for(int i=0;i<body->mesh.vertices;i++)if(first[weld[i]]<0)first[weld[i]]=i;
	for(int i=0;i<unique;i++)point[i]=posed[first[i]];
	box_t torso=canvas_panel(GROUP_TORSO,256),sleeve=canvas_panel(GROUP_SLEEVE,256);
	checks_shoulder_face_t face[CHECK_SHOULDER_FACES];int count=0;
	double height=-INFINITY;for(int i=0;i<body->mesh.vertices;i++)if(posed[i].y>height)height=posed[i].y;
	const double stature=sources->spec.height;
	for(int g=0;g<GROUPS;g++)for(int f=0;f<body->mesh.faces[g];f++) {
		const int *v=body->mesh.face[g][f];double u=(body->mesh.vertex[v[0]].chart[0]+body->mesh.vertex[v[1]].chart[0]+body->mesh.vertex[v[2]].chart[0])/3;
		double row=(body->mesh.vertex[v[0]].chart[1]+body->mesh.vertex[v[1]].chart[1]+body->mesh.vertex[v[2]].chart[1])/3;
		bool in_torso=u>=torso.left&&u<=torso.right&&row>=torso.top&&row<=torso.bottom;
		bool in_sleeve=u>=sleeve.left&&u<=sleeve.right&&row>=sleeve.top&&row<=sleeve.bottom;
		if(!in_torso&&!in_sleeve)continue;if(count==CHECK_SHOULDER_FACES)return false;
		checks_shoulder_face_t *out=&face[count];for(int k=0;k<3;k++)out->vertex[k]=weld[v[k]];
		vec_t a=vec_sub(point[out->vertex[1]],point[out->vertex[0]]),b=vec_sub(point[out->vertex[2]],point[out->vertex[0]]);
		out->normal=vec_cross(a,b);double norm=vec_length(out->normal);if(norm>1e-12)out->normal=vec_scale(out->normal,1/norm);
		out->meant=false;
		const json_t *garment=json_get(sources->spec.json,"garment"),*sleeve_json=json_get(garment,"sleeve"),*kind=json_get(sleeve_json,"kind");
		if(kind&&kind->kind==JSON_STRING&&(!strcmp(kind->string,"short")||!strcmp(kind->string,"rolled"))) {
			vec_t start=arm_centre(&sources->arm,0),along=vec_sub(arm_centre(&sources->arm,1),start);double len2=vec_dot(along,along),len=sqrt(len2);
			double station[3],texrow[3];int low=0,high=0;
			for(int k=0;k<3;k++) {
				vec_t p=bind[v[k]];if(p.x<0)p.x=-p.x;
				station[k]=len2>0?vec_dot(vec_sub(p,start),along)/len2:0;texrow[k]=body->mesh.vertex[v[k]].chart[1];
				if(texrow[k]<texrow[low])low=k;if(texrow[k]>texrow[high])high=k;
			}
			double mean=(station[0]+station[1]+station[2])/3;
			double stop=fmax(arm_hem(&sources->arm),CUTS_DELTOID+CUTS_ROOM),inside=TORSO_INSET*stature/fmax(len,1e-12);
			out->meant=station[high]<station[low]&&mean>stop-inside-.2&&mean<stop+.2;
		}
		count++;
	}
	checks_shoulder_edge_t edge[3*CHECK_SHOULDER_FACES];int edges=0;
	for(int f=0;f<count;f++)for(int k=0;k<3;k++) {
		int a=face[f].vertex[k],b=face[f].vertex[(k+1)%3];if(a>b){int swap=a;a=b;b=swap;}
		edge[edges++]=(checks_shoulder_edge_t){a,b,f};
	}
	qsort(edge,(size_t)edges,sizeof *edge,checks_shoulder_edge_order);*folds=0;
	for(int i=0;i<edges;) {
		int end=i+1;while(end<edges&&edge[end].a==edge[i].a&&edge[end].b==edge[i].b)end++;
		if(end-i==2) {
			int a=edge[i].face,b=edge[i+1].face;
			if(!face[a].meant&&!face[b].meant) {
				double dot=vec_dot(face[a].normal,face[b].normal);if(dot>1)dot=1;if(dot< -1)dot=-1;
				vec_t middle=vec_scale(vec_add(point[edge[i].a],point[edge[i].b]),.5);
				if(acos(dot)*180/acos(-1.)>150&&fmax(fabs(face[a].normal.x),fabs(face[b].normal.x))<.7&&middle.y/height>.65&&middle.y/height<.90)(*folds)++;
			}
		}
		i=end;
	}
	const double join_low=(loop[0]-.01)*height,join_high=.80*height;
	bool band[MESH_VERTICES]={false},reached[MESH_VERTICES]={false};double middle_z=0;int band_count=0;
	for(int i=0;i<unique;i++)if(point[i].y>join_low&&point[i].y<join_high)band[i]=true,middle_z+=point[i].z,band_count++;
	if(!band_count)return false;middle_z/=band_count;
	int queue[MESH_VERTICES],qhead=0,qtail=0;for(int i=0;i<unique;i++)if(band[i]&&fabs(point[i].x)<.005&&point[i].z>middle_z)reached[i]=true,queue[qtail++]=i;
	while(qhead<qtail) {
		int a=queue[qhead++];for(int f=0;f<count;f++)for(int k=0;k<3;k++)if(face[f].vertex[k]==a) {
			int b=face[f].vertex[(k+1)%3];if(band[a]&&band[b]&&point[b].x>point[a].x+1e-4&&!reached[b])reached[b]=true,queue[qtail++]=b;
			b=face[f].vertex[(k+2)%3];if(band[a]&&band[b]&&point[b].x>point[a].x+1e-4&&!reached[b])reached[b]=true,queue[qtail++]=b;
		}
	}
	double max_all=-INFINITY,max_side=-INFINITY,side_y=(join_low+join_high)*.5+.02*height;
	for(int i=0;i<unique;i++)if(band[i]&&point[i].y<side_y) {if(point[i].x>max_all)max_all=point[i].x;if(reached[i]&&point[i].x>max_side)max_side=point[i].x;}
	const bool joined=isfinite(max_side)&&isfinite(max_all)&&max_side>.93*max_all;
	box_t panel=torso;double centre=(panel.left+panel.right)*.5,fold_row=(panel.top+panel.bottom)*.5;
	const double ring_low=(fmin(loop[0],loop[1])-.004)*stature;
	int ring[2][MESH_VERTICES],rn[2]={0};
	for(int i=0;i<body->mesh.vertices;i++) {
		const vertex_t *v=&body->mesh.vertex[i];if(fabs(v->chart[0]-centre)>=.05)continue;
		if(v->chart[1]>fold_row+.5&&v->chart[1]<panel.bottom)ring[0][rn[0]++]=(int)lrint(posed[i].y*10000);
		if(v->chart[1]<fold_row-.5&&v->chart[1]>panel.top)ring[1][rn[1]++]=(int)lrint(posed[i].y*10000);
	}
	int *result[2]={front_rings,back_rings};for(int side=0;side<2;side++) {
		qsort(ring[side],(size_t)rn[side],sizeof(int),checks_shoulder_int_order);int n=0,previous=INT_MIN;
		for(int i=0;i<rn[side];i++)if(ring[side][i]!=previous){ring[side][n++]=ring[side][i];previous=ring[side][i];}
		*result[side]=0;for(int i=0;i<n-1;i++)if(ring[side][i]/10000.>ring_low)(*result[side])++;
	}
	return joined;
}

static bool checks_review_report(FILE *out, const body_t *body, const sources_t *sources, const atlas_t *atlas, const char *folder,
				 char error[CHARACTER_ERROR]) {
	char points_path[4096], outline_path[4096];
	if (snprintf(points_path,sizeof points_path,"%s/Points.json",folder)>=(int)sizeof points_path ||
	    snprintf(outline_path,sizeof outline_path,"%s/Outline.json",folder)>=(int)sizeof outline_path) return character_fail(error,"The report path is too long");
	json_t *points = checks_json_file(points_path,error), *outline = checks_json_file(outline_path,error);
	if (!points || !outline) { json_free(points); json_free(outline); return character_fail(error,"Could not read the generated character reports"); }
	const json_t *list = json_get(points,"points"); double point_max = 0; int point_count = 0;
	for (const json_t *row = list ? list->first : NULL; row; row = row->next) { double off = checks_number(row,"off"); if (isfinite(off)) { if (off > point_max) point_max=off; point_count++; } }
	const spec_t *spec=&sources->spec;
	bool width_exempt=checks_measure_stated(spec,MEASURE_CHEST)||checks_measure_stated(spec,MEASURE_WAIST)||checks_measure_stated(spec,MEASURE_HIPS)||
		checks_mark_moved(sources,VIEW_FRONT,"chest")||checks_mark_moved(sources,VIEW_FRONT,"waist")||checks_mark_moved(sources,VIEW_FRONT,"hips")||
		checks_mark_moved(sources,VIEW_SIDE,"chestFront")||checks_mark_moved(sources,VIEW_SIDE,"chestBack")||
		checks_mark_moved(sources,VIEW_SIDE,"waistFront")||checks_mark_moved(sources,VIEW_SIDE,"waistBack")||
		checks_mark_moved(sources,VIEW_SIDE,"hipsFront")||checks_mark_moved(sources,VIEW_SIDE,"hipsBack");
	bool total_exempt=checks_measure_stated(spec,MEASURE_SHOULDERS)||checks_measure_stated(spec,MEASURE_ARMS)||
		checks_mark_moved(sources,VIEW_FRONT,"shoulder")||checks_mark_moved(sources,VIEW_FRONT,"elbow")||checks_mark_moved(sources,VIEW_FRONT,"wrist");
	bool gap_exempt=width_exempt||total_exempt;
	double widths = checks_outline_mean(outline,"front","width",.475,.625,width_exempt), total = checks_outline_mean(outline,"front","total",.42,.60,total_exempt);
	double gap = checks_outline_mean(outline,"front","gap",.45,.65,gap_exempt), depth = checks_outline_mean(outline,"side","depth",.40,.60,false);
	double legs = checks_outline_mean(outline,"front","total",.10,.35,false);
	const checks_integrity_t integrity=checks_integrity(body);
	const int triangles=integrity.triangles;
	double head_mm=0,drawn_head_mm=0,hand_share=0,foot_share=0,loop[4]={0};
	const bool proportions_ok=checks_proportions(body,sources,&head_mm,&drawn_head_mm,&hand_share,&foot_share,loop);
	int shoulder_folds=0,front_rings=0,back_rings=0;
	const bool shoulder_joined=proportions_ok&&checks_shoulder(body,sources,loop,&shoulder_folds,&front_rings,&back_rings);
	const bool shoulder_fold_ok=proportions_ok&&shoulder_folds==0;
	const bool shoulder_rings_ok=proportions_ok&&front_rings==3&&back_rings==3;
	const bool head_ok=proportions_ok&&fabs(head_mm/drawn_head_mm-1)<=.05;
	const bool hand_ok=proportions_ok&&hand_share>=.095&&hand_share<=.13;
	const bool foot_ok=proportions_ok&&foot_share>=.145&&foot_share<=.185;
	const bool loop_ok=proportions_ok&&loop[2]-loop[0]>=.015&&loop[2]-loop[1]>=.015&&loop[3]<=loop[2];
	double colour[2][VIEWS][2]; bool colour_ok=true;
	for(int part=0;part<2;part++) for(int view=0;view<VIEWS;view++) {
		if(!checks_colour_score(body,&sources->drawn,atlas,(view_t)view,part!=0,&colour[part][view][0],&colour[part][view][1],error)) { json_free(points);json_free(outline);return false; }
		const double mean_limit=part?6.5:11,p95_limit=part?20:35;
		if(colour[part][view][0]>mean_limit||colour[part][view][1]>p95_limit) colour_ok=false;
	}
	double marks[3]; checks_misplaced_marks(sources,marks);
	const bool marks_ok=(!isfinite(marks[0])||marks[0]<=20)&&(!isfinite(marks[1])||marks[1]<=20)&&(!isfinite(marks[2])||marks[2]<=20);
	bool texture_ok=true;
	for(int g=0;g<GROUPS;g++) {
		double bind_limit=g==GROUP_TORSO?26:g==GROUP_HEAD?18:7,walk_limit=g==GROUP_TORSO?14:g==GROUP_HEAD?18:8;
		if(integrity.bind_stretch[g]>bind_limit||integrity.walk_stretch[g]>walk_limit) texture_ok=false;
	}
	const bool point_ok = point_max <= 40, width_ok = !isfinite(widths) || widths <= 35, total_ok = !isfinite(total) || total <= 40;
	const bool gap_ok = !isfinite(gap) || gap <= 26, depth_ok = !isfinite(depth) || depth <= 35, legs_ok = !isfinite(legs) || legs <= 22;
	const double shoulder = checks_number(json_get(outline,"peaks"),"shoulder"), hips = checks_number(json_get(outline,"peaks"),"hips");
	const bool shoulder_exempt=checks_measure_stated(spec,MEASURE_SHOULDERS)||checks_measure_stated(spec,MEASURE_ARMS)||
		checks_mark_moved(sources,VIEW_FRONT,"shoulder")||checks_mark_moved(sources,VIEW_FRONT,"elbow")||checks_mark_moved(sources,VIEW_FRONT,"wrist");
	const bool hips_exempt=checks_measure_stated(spec,MEASURE_CHEST)||checks_measure_stated(spec,MEASURE_WAIST)||checks_measure_stated(spec,MEASURE_HIPS)||
		checks_mark_moved(sources,VIEW_FRONT,"chest")||checks_mark_moved(sources,VIEW_FRONT,"waist")||checks_mark_moved(sources,VIEW_FRONT,"hips");
	const bool silhouette_ok = width_ok && total_ok && gap_ok && depth_ok && legs_ok && (shoulder_exempt||shoulder<=18) && (hips_exempt||hips<=18);
	const bool checks[]={point_ok,silhouette_ok,triangles<=BODY_TRIANGLES,integrity.clips_ok,integrity.bad_weights==0,
		integrity.bad_uv==0&&integrity.bad_uv_area==0,integrity.bad_walk_triangles==0&&integrity.bad_walk_normals==0,
		integrity.max_seam_gap_mm<=.001,texture_ok,head_ok,hand_ok,foot_ok,loop_ok,marks_ok,colour_ok,
		shoulder_fold_ok,shoulder_joined,shoulder_rings_ok};
	static const char *const check_names[]={"points","silhouette","triangle budget","animation clips","skin weights","UV integrity",
		"walk geometry","seam closure","texel stretch","head size","hand proportion","foot proportion","chest loop","point marks","colour likeness",
		"shoulder folds","chest to arm seam","chest rings"};
	bool passed=true; for(int i=0;i<(int)(sizeof checks/sizeof *checks);i++) if(!checks[i]) passed=false;
	fprintf(out,"{\"name\":\"%s\",\"coverageComplete\":true,\"triangles\":%d,\"pointsChecked\":%d,\"pointMaxMm\":%.1f,\"outlineMeanMm\":{\"frontWidth\":",sources->name?sources->name:"",triangles,point_count,point_max);
	checks_json_number(out,widths); fputs(",\"frontTotal\":",out); checks_json_number(out,total); fputs(",\"frontGap\":",out); checks_json_number(out,gap);
	fputs(",\"sideDepth\":",out); checks_json_number(out,depth); fputs(",\"legs\":",out); checks_json_number(out,legs); fputs("},",out);
	fprintf(out,"\"peaksMm\":{\"shoulder\":%.0f,\"hips\":%.0f},\"proportions\":{\"headMm\":",shoulder,hips);
	checks_json_number(out,proportions_ok?head_mm:NAN);fputs(",\"drawnHeadMm\":",out);checks_json_number(out,proportions_ok?drawn_head_mm:NAN);
	fputs(",\"headRatioError\":",out);checks_json_precise(out,proportions_ok?fabs(head_mm/drawn_head_mm-1):NAN,5);
	fputs(",\"handShare\":",out);checks_json_precise(out,proportions_ok?hand_share:NAN,5);
	fputs(",\"footShare\":",out);checks_json_precise(out,proportions_ok?foot_share:NAN,5);
	fputs(",\"chestLoop\":{\"middle\":",out);checks_json_precise(out,proportions_ok?loop[0]:NAN,4);
	fputs(",\"back\":",out);checks_json_precise(out,proportions_ok?loop[1]:NAN,4);
	fputs(",\"arm\":",out);checks_json_precise(out,proportions_ok?loop[2]:NAN,4);
	fputs(",\"armpit\":",out);checks_json_precise(out,proportions_ok?loop[3]:NAN,4);
	fputs("}},\"markOffsetsMm\":{\"elbow\":",out);
	checks_json_number(out,marks[0]);fputs(",\"wrist\":",out);checks_json_number(out,marks[1]);fputs(",\"armpit\":",out);checks_json_number(out,marks[2]);
	fprintf(out,"},\"geometry\":{\"clipsValid\":%s,\"maxInfluences\":%d,\"badWeights\":%d,\"badUV\":%d,\"degenerateUV\":%d,\"walkFrames\":%d,\"firstBadWalkFrame\":",
		integrity.clips_ok?"true":"false",integrity.max_influences,integrity.bad_weights,integrity.bad_uv,integrity.bad_uv_area,integrity.walk_frames);
	if(integrity.first_bad_frame<0) fputs("null",out); else fprintf(out,"%d",integrity.first_bad_frame);
	fprintf(out,",\"collapsedWalkTriangles\":%d,\"collapsedWalkNormals\":%d,\"maxSeamGapMm\":%.6f},\"texelStretch\":{",
		integrity.bad_walk_triangles,integrity.bad_walk_normals,integrity.max_seam_gap_mm);
	for(int g=0;g<GROUPS;g++) {
		if(g) fputc(',',out);
		fprintf(out,"\"%s\":{\"bindWorst\":%.3f,\"walkWorst\":%.3f}",GROUP_NAMES[g],integrity.bind_stretch[g],integrity.walk_stretch[g]);
	}
	fprintf(out,"},\"shoulderTopology\":{\"folds\":%d,\"chestLineJoined\":%s,\"frontRings\":%d,\"backRings\":%d},\"colourDifference\":{",shoulder_folds,shoulder_joined?"true":"false",front_rings,back_rings);
	for(int part=0;part<2;part++) for(int view=0;view<VIEWS;view++) {
		if(part||view) fputc(',',out);
		fprintf(out,"\"%s %s\":[%.1f,%.1f]",VIEW_NAMES[view],part?"heads":"body",colour[part][view][0],colour[part][view][1]);
	}
	fprintf(out,"},\"implementedChecks\":{\"points\":%s,\"silhouette\":%s,\"triangleBudget\":%s,\"animationIntegrity\":%s,\"skinWeights\":%s,\"uvIntegrity\":%s,\"walkGeometry\":%s,\"seamClosure\":%s,\"textureStretch\":%s,\"headSize\":%s,\"handProportion\":%s,\"footProportion\":%s,\"chestLoop\":%s,\"marks\":%s,\"colourLikeness\":%s,\"shoulderFolds\":%s,\"chestLineJoined\":%s,\"chestRings\":%s},",
		point_ok?"true":"false",silhouette_ok?"true":"false",triangles<=BODY_TRIANGLES?"true":"false",
		integrity.clips_ok?"true":"false",integrity.bad_weights==0?"true":"false",integrity.bad_uv==0&&integrity.bad_uv_area==0?"true":"false",
		integrity.bad_walk_triangles==0&&integrity.bad_walk_normals==0?"true":"false",integrity.max_seam_gap_mm<=.001?"true":"false",
		texture_ok?"true":"false",head_ok?"true":"false",hand_ok?"true":"false",foot_ok?"true":"false",loop_ok?"true":"false",marks_ok?"true":"false",colour_ok?"true":"false",
		shoulder_fold_ok?"true":"false",shoulder_joined?"true":"false",shoulder_rings_ok?"true":"false");
	fputs("\"problems\":[",out); bool first_problem=true;
	for(int i=0;i<(int)(sizeof checks/sizeof *checks);i++) if(!checks[i]) {
		if(!first_problem) fputc(',',out); first_problem=false; fprintf(out,"\"%s\"",check_names[i]);
	}
	fprintf(out,"],\"unimplemented\":[],\"passed\":%s}\n",passed?"true":"false");
	json_free(points); json_free(outline);
	return !ferror(out);
}

static double checks_peak_shoulder(const body_t *body, const drawing_t *drawing, const vec_t *posed) {
	const box_t box = drawing->sheet->body[VIEW_FRONT];
	double low=INFINITY; for(int i=0;i<body->mesh.vertices;i++) if(posed[i].y<low) low=posed[i].y;
	const bone_t *standing=rig_standing(&body->rig);
	if(checks_outline_wear(drawing->spec)) for(int w=0;w<body->worn;w++) for(int i=0;i<body->wear[w].points;i++) {
		vec_t p=checks_wear_point(body,&body->wear[w],i,standing);
		if(p.y<low) low=p.y;
	}
	double scale=(box.bottom-box.top)/drawing->stature, origin_y=box.bottom+low*scale;
	check_image_t model={0}; if(!checks_image_take(&model,drawing->sheet->width,drawing->sheet->height)) return 0;
	for(int g=0;g<GROUPS;g++) for(int f=0;f<body->mesh.faces[g];f++) {
		vec_t tri[3]; double uv[3][2]={{0}};
		for(int k=0;k<3;k++) tri[k]=posed[body->mesh.face[g][f][k]];
		checks_raster(&model,tri,uv,NULL,scale,drawing->spec->axes[VIEW_FRONT],origin_y,0,0);
	}
	if(checks_outline_wear(drawing->spec)) for(int w=0;w<body->worn;w++) for(int f=0;f<body->wear[w].faces;f++) {
		const wear_t *wear=&body->wear[w]; vec_t tri[3]; double uv[3][2]={{0}};
		for(int k=0;k<3;k++) tri[k]=checks_wear_point(body,wear,wear->face[f][k],standing);
		checks_raster(&model,tri,uv,NULL,scale,drawing->spec->axes[VIEW_FRONT],origin_y,0,0);
	}
	int edge_x[100000],edge_y[100000],edges=0;
	for(int y=box.top;y<box.bottom;y++) for(int x=box.left;x<box.right;x++) {
		size_t at=(size_t)y*drawing->sheet->width+x;
		if(!drawing->sheet->figure[at]) continue;
		bool boundary=false;
		for(int dy=-1;dy<=1&&!boundary;dy++) for(int dx=-1;dx<=1;dx++) if(dx||dy) {
			int xx=x+dx,yy=y+dy;
			if(xx<box.left||xx>=box.right||yy<box.top||yy>=box.bottom||!drawing->sheet->figure[(size_t)yy*drawing->sheet->width+xx]) { boundary=true; break; }
		}
		if(boundary&&edges<(int)(sizeof edge_x/sizeof edge_x[0])) edge_x[edges]=x,edge_y[edges++]=y;
	}
	double worst=0,axis=drawing->spec->axes[VIEW_FRONT],tall=box.bottom-box.top;
	for(double away=.10*tall;away<.27*tall;away+=2) {
		double distance[2]={INFINITY,INFINITY}; bool seen[2]={false,false};
		for(int side=0;side<2;side++) {
			int x=(int)nearbyint(axis+(side?away:-away));
			if(x<box.left||x>=box.right) continue;
			int top=-1;
			for(int y=box.top;y<box.bottom;y++) if(model.depth[(size_t)y*model.width+x]>-INFINITY) { top=y; break; }
			if(top<0) continue;
			bool drawn=false; for(int y=box.top;y<box.bottom;y++) if(drawing->sheet->figure[(size_t)y*model.width+x]) { drawn=true; break; }
			if(!drawn) continue;
			seen[side]=true;
			for(int e=0;e<edges;e++) { double dx=edge_x[e]-x,dy=edge_y[e]-top,d=sqrt(dx*dx+dy*dy); if(d<distance[side]) distance[side]=d; }
		}
		if(seen[0]&&seen[1]) worst=fmax(worst,fmin(distance[0],distance[1]));
	}
	checks_image_free(&model);
	return nearbyint(worst/scale*1000);
}

static bool checks_review_page(const char *path, const char *outline_path, const char *walk_path) {
	int ow=0,oh=0,ww=0,wh=0;
	uint8_t *outline=load_image(outline_path,&ow,&oh), *walk=load_image(walk_path,&ww,&wh);
	if(!outline || !walk) { image_free(outline); image_free(walk); return false; }
	int width=ow>ww?ow:ww, height=oh+wh;
	check_image_t page={0};
	if(!checks_image_take(&page,width,height)) { image_free(outline); image_free(walk); return false; }
	for(int y=0;y<oh;y++) memcpy(page.rgba+4*(size_t)y*width,outline+4*(size_t)y*ow,4*(size_t)ow);
	for(int y=0;y<wh;y++) memcpy(page.rgba+4*(size_t)(oh+y)*width,walk+4*(size_t)y*ww,4*(size_t)ww);
	bool good=save_image_png(path,page.rgba,page.width,page.height);
	checks_image_free(&page); image_free(outline); image_free(walk); return good;
}

static bool checks_arm_joint(const rig_t *rig, int joint) {
	if (joint < 0 || joint >= rig->joints) return false;
	const char *name = rig->names[joint];
	return !strncmp(name, "Left", 4) || !strncmp(name, "Right", 5) ?
		strstr(name, "Arm") || strstr(name, "ForeArm") || strstr(name, "Hand") : false;
}

static bool checks_limb_face(const body_t *body, const rig_t *rig, const int face[3]) {
	int limbs = 0;
	for (int k = 0; k < 3; k++) {
		const vertex_t *v = &body->mesh.vertex[face[k]];
		int most = 0;
		for (int h = 1; h < v->holds; h++) if (v->hold[h].weight > v->hold[most].weight) most = h;
		limbs += checks_arm_joint(rig, v->hold[most].joint);
	}
	return limbs >= 2;
}

typedef struct { check_span_t whole, trunk, limbs, trunk_left, trunk_right, arm_left, arm_right; } check_rows_t;

static void checks_model_row(const body_t *body, const vec_t *posed, double y, view_t view, check_rows_t *rows) {
	const int axis = view == VIEW_SIDE ? 2 : 0;
	for (int g = 0; g < GROUPS; g++) {
		for (int f = 0; f < body->mesh.faces[g]; f++) {
			bool arm = view != VIEW_SIDE && checks_limb_face(body, &body->rig, body->mesh.face[g][f]);
			vec_t tri[3];
			for (int k = 0; k < 3; k++) tri[k] = posed[body->mesh.face[g][f][k]];
			check_span_t cut = {0};
			checks_cut_triangle(tri, y, axis, &cut);
			if (cut.found) {
				checks_span_add(&rows->whole, cut.low); checks_span_add(&rows->whole, cut.high);
				check_span_t *part = arm ? &rows->limbs : &rows->trunk;
				checks_span_add(part, cut.low); checks_span_add(part, cut.high);
				double across = (tri[0].at[axis] + tri[1].at[axis] + tri[2].at[axis]) / 3;
				check_span_t *side = arm ? (across < 0 ? &rows->arm_left : &rows->arm_right) :
					(across < 0 ? &rows->trunk_left : &rows->trunk_right);
				checks_span_add(side, cut.low); checks_span_add(side, cut.high);
			}
		}
	}
	for (int w = 0; w < body->worn; w++) {
		const wear_t *wear = &body->wear[w];
		for (int f = 0; f < wear->faces; f++) {
			const bone_t *standing=rig_standing(&body->rig);
			vec_t tri[3] = {checks_wear_point(body,wear,wear->face[f][0],standing),
				checks_wear_point(body,wear,wear->face[f][1],standing),
				checks_wear_point(body,wear,wear->face[f][2],standing)};
			checks_cut_triangle(tri, y, axis, &rows->whole);
			if (view == VIEW_SIDE) checks_cut_triangle(tri, y, axis, &rows->trunk);
		}
	}
}

typedef struct { check_image_t body, arms; outline_crop_t crop; double ankle, axis; } checks_masks_t;

static bool checks_mask_fill(check_image_t *image,const body_t *body,const vec_t *posed,const drawing_t *drawing,
			     const outline_crop_t *crop,view_t view,bool limb,double side_axis) {
	if(!checks_image_take(image,crop->cols,crop->floor)) return false;
	double low=INFINITY; for(int i=0;i<body->mesh.vertices;i++) if(posed[i].y<low) low=posed[i].y;
	const bone_t *standing=rig_standing(&body->rig);
	if(checks_outline_wear(drawing->spec)) for(int w=0;w<body->worn;w++) for(int i=0;i<body->wear[w].points;i++) {
		vec_t p=checks_wear_point(body,&body->wear[w],i,standing);
		if(p.y<low) low=p.y;
	}
	double scale=(crop->floor-(crop->top-crop->y0))/drawing->stature;
	double ox=view==VIEW_SIDE?(isfinite(side_axis)?side_axis:crop->cols*.5):drawing->spec->axes[view]-crop->x0;
	double oy=crop->floor+low*scale;
	for(int g=0;g<GROUPS;g++) for(int f=0;f<body->mesh.faces[g];f++) {
		const int *face=body->mesh.face[g][f];
		bool arm=checks_limb_face(body,&body->rig,face);
		if(arm!=limb) continue;
		vec_t tri[3]; double uv[3][2]={{0}};
		for(int k=0;k<3;k++) tri[k]=checks_projection(posed[face[k]],view);
		checks_raster(image,tri,uv,NULL,scale,ox,oy,0,0);
	}
	if(checks_outline_wear(drawing->spec)) for(int w=0;w<body->worn;w++) {
		const wear_t *wear=&body->wear[w];
		const bool arm=checks_arm_joint(&body->rig,wear->joint);
		if(arm!=limb) continue;
		for(int f=0;f<wear->faces;f++) {
			vec_t tri[3]; double uv[3][2]={{0}};
			for(int k=0;k<3;k++) {
				vec_t p=checks_wear_point(body,wear,wear->face[f][k],standing);
				tri[k]=checks_projection(p,view);
			}
			checks_raster(image,tri,uv,NULL,scale,ox,oy,0,0);
		}
	}
	return true;
}

static int checks_mask_runs(const checks_masks_t *m,int row,int kind,run_t *runs,int max) {
	const int width=m->crop.cols; int count=0,x=0;
	if(row<0||row>=m->body.height||(kind==1&&!m->arms.depth)) return 0;
	while(x<width) {
		bool on=false;
		while(x<width) {
			size_t at=(size_t)row*width+x;
				on=kind==0?m->body.depth[at]>-INFINITY:kind==1?m->arms.depth[at]>-INFINITY:
				(m->body.depth[at]>-INFINITY||(m->arms.depth&&m->arms.depth[at]>-INFINITY));
			if(on) break; x++;
		}
		if(x>=width) break;
		int start=x;
		while(x<width) {
			size_t at=(size_t)row*width+x;
			bool set=kind==0?m->body.depth[at]>-INFINITY:kind==1?m->arms.depth[at]>-INFINITY:
				(m->body.depth[at]>-INFINITY||(m->arms.depth&&m->arms.depth[at]>-INFINITY));
			if(!set) break; x++;
		}
		if(x-start>OUTLINE_MIN_RUN&&count<max) runs[count++]=(run_t){start,x};
	}
	return count;
}

static double checks_mask_ankle(const checks_masks_t *m) {
	const double tall=m->crop.floor-(m->crop.top-m->crop.y0), floor=m->crop.floor;
	const int max=m->crop.cols/2+2; run_t *runs=malloc(sizeof *runs*max); if(!runs) return m->crop.cols*.5;
	double middle=m->crop.cols*.5; int best=INT_MAX;
	for(int step=0;step<16;step++) {
		double share=.04+.005*step; int row=(int)(floor-share*tall),n=checks_mask_runs(m,row,2,runs,max);
		if(n) { int width=runs[n-1].to-runs[0].from; if(width<best) best=width,middle=(runs[0].from+runs[n-1].to)*.5; }
	}
	free(runs); return middle;
}

static double checks_drawn_ankle(const outline_crop_t *crop) {
	const int max=crop->cap; run_t *runs=malloc(sizeof *runs*max); if(!runs) return crop->cols*.5;
	double middle=crop->cols*.5; int best=INT_MAX;
	for(int step=0;step<16;step++) {
		double share=.04+.005*step; int row=outline_height_row(crop,share),n=outline_runs(crop,row,runs);
		if(n) { int width=runs[n-1].to-runs[0].from; if(width<best) best=width,middle=(runs[0].from+runs[n-1].to)*.5; }
	}
	free(runs); return middle;
}

static bool checks_masks_take(checks_masks_t *m,const body_t *body,const vec_t *posed,const drawing_t *drawing,view_t view) {
	*m=(checks_masks_t){0}; outline_crop(drawing,view,&m->crop);
	if(!checks_mask_fill(&m->body,body,posed,drawing,&m->crop,view,false,NAN)) return false;
	if(view!=VIEW_SIDE&&!checks_mask_fill(&m->arms,body,posed,drawing,&m->crop,view,true,NAN)) { checks_image_free(&m->body); return false; }
	if(view==VIEW_SIDE) {
		const double model_axis=checks_mask_ankle(m), drawn_axis=checks_drawn_ankle(&m->crop);
		m->axis=m->crop.cols*.5+drawn_axis-model_axis;
		checks_image_free(&m->body);
		if(!checks_mask_fill(&m->body,body,posed,drawing,&m->crop,view,false,m->axis)) return false;
		m->ankle=drawn_axis;
	} else m->axis=drawing->spec->axes[view]-m->crop.x0;
	return true;
}

static void checks_masks_free(checks_masks_t *m) { checks_image_free(&m->body); checks_image_free(&m->arms); }

static outline_row_t checks_mask_row(const checks_masks_t *m,view_t view,double share) {
	outline_row_t out={NAN,NAN,NAN,NAN,NAN,NAN,NAN,NAN,NAN};
	int row=(int)(m->crop.floor-share*(m->crop.floor-(m->crop.top-m->crop.y0)));
	int max=m->crop.cols/2+2; run_t *body=malloc(sizeof *body*max),*arms=malloc(sizeof *arms*max),*whole=malloc(sizeof *whole*max);
	if(!body||!arms||!whole) { free(body);free(arms);free(whole);return out; }
	int nb=checks_mask_runs(m,row,0,body,max),na=checks_mask_runs(m,row,1,arms,max),nw=checks_mask_runs(m,row,2,whole,max);
	double axis=view==VIEW_SIDE?m->ankle:m->axis;
	if(view==VIEW_SIDE) {
		if(nw) { out.depth=whole[nw-1].to-whole[0].from; out.front=axis-whole[0].from; out.back=whole[nw-1].to-axis; }
	} else {
		if(nb) { out.width=body[nb-1].to-body[0].from; out.left=axis-body[0].from; out.right=body[nb-1].to-axis; }
		if(nw) out.total=whole[nw-1].to-whole[0].from;
		if(nb==2&&body[0].to<=axis+OUTLINE_NEAR&&body[1].from>=axis-OUTLINE_NEAR) out.leg=((body[0].to-body[0].from)+(body[1].to-body[1].from))*.5;
		if(nb&&na) {
			int al=-1,ar=-1;
			for(int k=0;k<na;k++) { if((arms[k].from+arms[k].to)*.5<axis) al=k; else if(ar<0) ar=k; }
			if(al>=0&&ar>=0) out.gap=(body[0].from-arms[al].to+arms[ar].from-body[nb-1].to)*.5;
		}
	}
	free(body);free(arms);free(whole);return out;
}

static double checks_peak_hips(const body_t *body, const drawing_t *drawing, const vec_t *posed) {
	double worst=0,scale;
	checks_masks_t masks; if(!checks_masks_take(&masks,body,posed,drawing,VIEW_FRONT)) return 0;
	scale=(masks.crop.floor-(masks.crop.top-masks.crop.y0))/drawing->stature;
	for(double share=.38;share<.505;share+=.005) {
		outline_row_t drawn=outline_row(drawing,VIEW_FRONT,drawing->spec->axes[VIEW_FRONT],share);
		outline_row_t model=checks_mask_row(&masks,VIEW_FRONT,share);
		if(isfinite(drawn.width)&&isfinite(model.width)) {
			double difference=(model.width-drawn.width)*.5/scale*1000;
			worst=fmax(worst,difference);
		}
	}
	checks_masks_free(&masks);
	return nearbyint(worst);
}

static double checks_peak_shoulder(const body_t *body, const drawing_t *drawing, const vec_t *posed);
static double checks_peak_hips(const body_t *body, const drawing_t *drawing, const vec_t *posed);

static bool checks_silhouette(FILE *out, const body_t *body, const drawing_t *drawing, char error[CHARACTER_ERROR]) {
	vec_t posed[MESH_VERTICES];
	mesh_pose(&body->mesh, rig_standing(&body->rig), posed, NULL);
	if (!body->mesh.vertices) return character_fail(error, "The posed body has no points");
	double peaks[2] = {0, 0};
	fputc('{', out);
	for (int v = 0; v < 3; v++) {
		view_t view = (view_t)v;
		double axis;
		if (!outline_axis(drawing, view, &axis, error)) return false;
		if (v) fputc(',', out);
		fprintf(out, "\"%s\":{", VIEW_NAMES[v]);
		checks_masks_t masks;
		if(!checks_masks_take(&masks,body,posed,drawing,view)) return character_fail(error,"The sheet does not fit in memory");
		outline_row_t drawn_rows[CHECK_HEIGHTS],model_rows[CHECK_HEIGHTS];
		for (int i = 0; i < CHECK_HEIGHTS; i++) {
			double share = (50 + 25 * i) / 1000.0;
			drawn_rows[i] = outline_row(drawing, view, axis, share);
			model_rows[i] = checks_mask_row(&masks,view,share);
		}
		const char *const front_keys[] = {"width", "left", "right", "leg", "total", "gap"};
		const char *const side_keys[] = {"depth", "front", "back"};
		const char *const *keys = view == VIEW_SIDE ? side_keys : front_keys;
		const int key_count = view == VIEW_SIDE ? 3 : view == VIEW_FRONT ? 6 : 4;
		for (int k = 0; k < key_count; k++) {
			if (k) fputc(',', out);
			fprintf(out, "\"%s\":{", keys[k]);
			for (int i = 0; i < CHECK_HEIGHTS; i++) {
				outline_row_t drawn = drawn_rows[i];
				outline_row_t model = model_rows[i];
				double a = NAN, b = NAN;
				if (view == VIEW_SIDE) {
					if (k == 0) a = drawn.depth, b = model.depth;
					if (k == 1) a = drawn.front, b = model.front;
					if (k == 2) a = drawn.back, b = model.back;
				} else {
					switch (k) {
					case 0: a = drawn.width; b = model.width; break;
					case 1: a = drawn.left; b = model.left; break;
					case 2: a = drawn.right; b = model.right; break;
					case 3: a = drawn.leg; b = model.leg; break;
					case 4: a = drawn.total; b = model.total; break;
					case 5: a = drawn.gap; b = model.gap; break;
					}
				}
				if(isfinite(b)) b *= drawing->scale[view];
				char share[24]; snprintf(share, sizeof share, "%.3f", .05 + .025 * i);
				if (i) fputc(',', out);
				fprintf(out, "\"%s\":{", share);
				if (isfinite(a)) fprintf(out, "\"drawn\":%.1f", a * drawing->scale[view] * 1000); else fputs("\"drawn\":null", out);
				if (isfinite(b)) fprintf(out, ",\"model\":%.1f", b * 1000); else fputs(",\"model\":null", out);
				if (isfinite(a) && isfinite(b)) fprintf(out, ",\"difference\":%.1f", (b - a * drawing->scale[view]) * 1000);
				else fputs(",\"difference\":null", out);
				fputc('}', out);
		}
		checks_masks_free(&masks);
		fputc('}', out);
		}
		fputc('}', out);
	}
	peaks[0] = checks_peak_shoulder(body,drawing,posed);
	peaks[1] = checks_peak_hips(body,drawing,posed);
	fprintf(out, ",\"peaks\":{\"shoulder\":%.0f,\"hips\":%.0f}}\n", peaks[0], peaks[1]);
	return !ferror(out);
}

static bool character_check(const body_t *body, const sources_t *sources, const atlas_t *atlas, const char *out_dir, char error[CHARACTER_ERROR]) {
	char path[4096];
	if (snprintf(path, sizeof path, "%s/Outline.json", out_dir) >= (int)sizeof path)
		return character_fail(error, "The report path is too long");
	FILE *file = fopen(path, "wb");
	if (!file) { snprintf(error, CHARACTER_ERROR, "Cannot write %s", path); return false; }
	bool good = checks_silhouette(file, body, &sources->drawn, error);
	if (fclose(file) && good) { snprintf(error, CHARACTER_ERROR, "Cannot finish %s", path); good = false; }
	if (good && snprintf(path, sizeof path, "%s/Points.json", out_dir) < (int)sizeof path) {
		file = fopen(path, "wb");
		if (!file) { snprintf(error, CHARACTER_ERROR, "Cannot write %s", path); good = false; }
		else { good = checks_points(file, body, sources, error); if (fclose(file) && good) { snprintf(error, CHARACTER_ERROR, "Cannot finish %s", path); good = false; } }
	}
	if (good && snprintf(path, sizeof path, "%s/Outline.png", out_dir) < (int)sizeof path)
		good = checks_views_picture(path, body, &sources->drawn, atlas, 1, false);
	if (good && snprintf(path, sizeof path, "%s/Closeup.png", out_dir) < (int)sizeof path)
		good = checks_views_picture(path, body, &sources->drawn, atlas, 2.6, true);
	char outline_image[4096], walk_image[4096];
	if (good && snprintf(walk_image, sizeof walk_image, "%s/Walk.png", out_dir) < (int)sizeof walk_image)
		good = checks_walk_picture(walk_image, body, atlas);
	if (good && snprintf(outline_image, sizeof outline_image, "%s/Outline.png", out_dir) < (int)sizeof outline_image &&
	    snprintf(path, sizeof path, "%s/Review.png", out_dir) < (int)sizeof path)
		good = checks_review_page(path, outline_image, walk_image);
	if (good && snprintf(path, sizeof path, "%s/Review.json", out_dir) < (int)sizeof path) {
		file = fopen(path, "wb");
		if (!file) { snprintf(error, CHARACTER_ERROR, "Cannot write %s", path); good = false; }
		else { good = checks_review_report(file, body, sources, atlas, out_dir, error); if (fclose(file) && good) { snprintf(error, CHARACTER_ERROR, "Cannot finish %s", path); good = false; } }
		if(good) {
			json_t *report=checks_json_file(path,error);
			const json_t *passed=report?json_get(report,"passed"):NULL;
			if(!passed||passed->kind!=JSON_BOOL) good=character_fail(error,"The review report has no pass/fail result");
			else if(!passed->number) {
				const json_t *problems=json_get(report,"problems"),*first=problems?json_at(problems,0):NULL;
				snprintf(error,CHARACTER_ERROR,"Review failed: %s",first&&first->kind==JSON_STRING?first->string:"one or more checks failed");
				good=false;
			}
			json_free(report);
		}
	}
	if (!good && !error[0]) snprintf(error, CHARACTER_ERROR, "Could not write a character review picture");
	return good;
}
#endif
