#include "scener.h"
#include "reel.h"
#include "exporter_registry.h"
#include <errno.h>
#include <sys/stat.h>
#include <orion/gem.h>
#include <orion/ui.h>
#include <orion/user/gl_compat.h>
#include <orion/user/image.h>
#include <orion/user/bmp_icon_loader.h>
#include <platform/platform.h>
#include <ctype.h>

#define DEFAULT_FOV   60.0f
#define SCENER_VERSION "1.1 Book CLI"
#define CLI_MAX_SIZE 8192
#define CLI_JPEG_QUALITY 95
#define LAYOUT_PADDING 1.08f
#define LAYOUT_CUT_FRACTION 0.85f
#define LAYOUT_EYE_OFFSET 10.0f
#define CLI_DEFAULT_SUPERSAMPLE 2
#define CLI_MAX_SUPERSAMPLE 4
#define CLI_BYTE_MAX 255.0f
#define CLI_COLOR_GAMMA 2.2f
#define CLI_MAX_FRAMES 100000
#define CLI_MAX_OPTS 16
#define CLI_FRAME_EPSILON 0.0001f

typedef struct {
	bool screenshot_mode;
	bool batch, layout, list_cameras, list_joints, help, version, invalid;
	float time, frame_start, frame_end, fps;
	bool frames, time_set, check, output_dir_set, query, json, strict, all_cameras;
	char prefab_source[1024];
	bool list_exporters;
	char export_path[1024], exporter_id[32];
	int nopts; char opt_keys[CLI_MAX_OPTS][32], opt_values[CLI_MAX_OPTS][128];
	char reel_path[1024], poster_path[1024], sheet_path[1024];
	int sheet_columns, nsheet_times; float sheet_times[64];
	char output_dir[1024], format[8];
	float layout_scale;
	bool debug_flags_set;
	char scene_path[512];
	char output_path[1024];
	char panel[64];            /* --panel: the plugin page the editor opens at */
	char ui_shot_path[1024];   /* --ui-shot: the whole editor window after its first frame */
	char camera_name[MAX_CAMERA_NAME];
	int width, height, supersample;
	bool transparent;   /* --transparent: the background is alpha 0 in PNG output */
	int debug_flags;
} scener_cli_t;

app_state_t *g_app = NULL;
static scener_cli_t g_cli;

// Navigation uses a reduced context-specific table while the viewport is
// being dragged. The default command accelerators are generated from the
// menu declarations in scener.orion below.
static const accel_t kNavigationAccelEntries[] = {
  { FCONTROL|FVIRTKEY, AX_KEY_Z, ID_EDIT_UNDO },
  { FCONTROL|FVIRTKEY, AX_KEY_Y, ID_EDIT_REDO },
  { FCONTROL|FVIRTKEY, AX_KEY_N, ID_FILE_NEW  },
  { FCONTROL|FVIRTKEY, AX_KEY_O, ID_FILE_OPEN },
  { FCONTROL|FVIRTKEY, AX_KEY_S, ID_FILE_SAVE },
  { FCONTROL|FVIRTKEY, AX_KEY_W, ID_FILE_CLOSE},
  { FCONTROL|FVIRTKEY, AX_KEY_D, ID_EDIT_DUPLICATE },
};
#define kNavigationAccelCount (int)(sizeof(kNavigationAccelEntries)/sizeof(kNavigationAccelEntries[0]))

accel_table_t *scener_active_accelerators(void) {
  if (!g_app) return NULL;
  return g_app->viewport_navigating ? g_app->navigation_accel : g_app->accel;
}

#ifndef BUILD_AS_GEM
static void cli_usage(void) {
	puts("scener [SCENE] [--cam NAME] [--ssao]\n"
	     "scener --render SCENE [--camera NAME] [--size WIDTHxHEIGHT] [--format jpg|png] [--output-dir DIR] [--ssao]\n"
	     "scener --layout SCENE [--scale PIXELS_PER_CM] [--format jpg|png] [--output-dir DIR]\n"
	     "scener --list-cameras SCENE\n"
	     "scener SCENE --screenshot FILE [--cam NAME] [--size WIDTHxHEIGHT] [--ssao]\n"
	     "scener SCENE --ui-shot FILE.png|FILE.jpg [--cam NAME] [--size WIDTHxHEIGHT] [--panel ID]   the editor window, menus and panels included\n"
	     "scener SCENE --panel ID                    opens the editor at the command panel page of that plugin\n"
	     "scener --list-joints SCENE [--camera NAME] [--time SECONDS]\n"
	     "scener --convert-mocap INPUT.fbx --output OUTPUT.bvh [--fps RATE] [--scale UNITS_PER_METRE]\n"
	     "scener --check SCENE [--camera NAME | --all-cameras] [--time SECONDS] [--json] [--strict]\n"
	     "                                            load diagnostics plus floating, intersecting and z-fighting geometry in that camera's view\n"
	     "scener --query SCENE [--camera NAME] [--time SECONDS]  JSON: cameras, lights, prefabs, every node with world bounds and attach points\n"
	     "scener --export FILE.ext SCENE [--exporter ID] [--opt KEY=VALUE]... [--camera NAME] [--time SECONDS]\n"
	     "                                            write the built scene through an exporter plugin chosen by extension\n"
	     "scener --list-exporters                    installed exporter plugins and their options (SCENER_EXPORTER_PATH adds directories)\n"
	     "scener --prefab-info SOURCE|FILE.blk        JSON for one prefab: bounds, attach points, up, front, description\n"
	     "scener --reel REEL (--output FILE.mp4|FILE.png | --output-dir DIR) [--time SECONDS] [--poster FILE.png] [--ssao]\n"
	     "scener --reel REEL --check\n"
	     "scener --reel REEL --sheet FILE.png [--columns N] [--sheet-times T1,T2,...] [--ssao]   one thumbnail per shot (or 12 across the reel)\n"
	     "scener --render SCENE --camera NAME --frames START:END:FPS --output FILE.mp4 [--size WIDTHxHEIGHT] [--ssao]\n"
	     "Options: --time SECONDS, --frames START:END:FPS (with --render), --supersample 1..4 (default 2),\n"
	     "  --transparent (PNG background alpha 0), -no-shadows, -wireframe, -d FLAGS, --help, --version");
	printf("  --ssao  %s\n          %s\n",
	       ui_tr("Enable screen-space ambient occlusion for filled 3D views (off by default)."),
	       ui_tr("Darkens ambient light at visible contacts in the editor, renders, and reel scene layers."));
	puts("A camera with size=\"W H\" renders at that size in --render; ortho=\"HEIGHT_CM\" makes it orthographic.\n"
	     "Scenes default to Y up; <scene up=\"z\"> selects Z-up views without changing primitive axes.");
}
#endif

static void cli_parse(int argc, char *argv[]) {
	memset(&g_cli,0,sizeof(g_cli));
	g_cli.width=1280; g_cli.height=800; g_cli.layout_scale=2;g_cli.supersample=CLI_DEFAULT_SUPERSAMPLE;
	strcpy(g_cli.format,"jpg"); strcpy(g_cli.output_dir,".");
	g_cli.debug_flags=DBG_HIDE_CHARS|DBG_HIDE_LIGHTS;
	bool ssao=false;
	for(int i=1;i<argc;i++){
		const char *arg=argv[i], *value=NULL;
		if(!strcmp(arg,"--help")||!strcmp(arg,"-h")){g_cli.help=true;continue;}
		if(!strcmp(arg,"--version")||!strcmp(arg,"-V")){g_cli.version=true;continue;}
		if(!strcmp(arg,"--render")){g_cli.batch=g_cli.screenshot_mode=true;continue;}
		if(!strcmp(arg,"--layout")){g_cli.layout=g_cli.screenshot_mode=true;continue;}
		if(!strcmp(arg,"--list-cameras")||!strcmp(arg,"-list-cameras")){g_cli.list_cameras=true;continue;}
		if(!strcmp(arg,"--list-joints")){g_cli.list_joints=true;continue;}
		if(!strcmp(arg,"--ssao")){ssao=true;continue;}
		if(!strcmp(arg,"-no-shadows")){g_cli.debug_flags|=DBG_NO_SHADOWS;continue;}
		if(!strcmp(arg,"-wireframe")){g_cli.debug_flags|=DBG_WIREFRAME;continue;}
		if(!strcmp(arg,"--transparent")){g_cli.transparent=true;continue;}
		if(!strcmp(arg,"--check")){g_cli.check=true;continue;}
		if(!strcmp(arg,"--query")){g_cli.query=true;continue;}
		if(!strcmp(arg,"--list-exporters")){g_cli.list_exporters=true;continue;}
		if(!strcmp(arg,"--json")){g_cli.json=true;continue;}
		if(!strcmp(arg,"--strict")){g_cli.strict=true;continue;}
		if(!strcmp(arg,"--all-cameras")){g_cli.all_cameras=true;continue;}
		if(arg[0]!='-'){
			if(g_cli.scene_path[0]){fprintf(stderr,"unexpected argument: %s\n",arg);g_cli.invalid=true;}
			else snprintf(g_cli.scene_path,sizeof(g_cli.scene_path),"%s",arg);
			continue;
		}
		bool output=!strcmp(arg,"--screenshot")||!strcmp(arg,"--output")||!strcmp(arg,"-o");
		bool output_dir=!strcmp(arg,"--output-dir")||(!strcmp(arg,"-o")&&(g_cli.batch||g_cli.layout));
		if(output_dir)output=false;
		bool camera=!strcmp(arg,"--camera")||!strcmp(arg,"--cam")||!strcmp(arg,"-cam");
		bool known=output||output_dir||camera||!strcmp(arg,"--reel")||!strcmp(arg,"--prefab-info")||!strcmp(arg,"--poster")||!strcmp(arg,"--sheet")||!strcmp(arg,"--columns")||!strcmp(arg,"--sheet-times")||!strcmp(arg,"--size")||!strcmp(arg,"--format")||!strcmp(arg,"--output-dir")||!strcmp(arg,"--scale")||!strcmp(arg,"--supersample")||!strcmp(arg,"-d")||!strcmp(arg,"--time")||!strcmp(arg,"--frames")||!strcmp(arg,"--export")||!strcmp(arg,"--exporter")||!strcmp(arg,"--opt")||!strcmp(arg,"--ui-shot")||!strcmp(arg,"--panel");
		if(!known){fprintf(stderr,"unsupported option: %s\n",arg);g_cli.invalid=true;continue;}
		if(i+1>=argc){fprintf(stderr,"missing value for %s\n",arg);g_cli.invalid=true;continue;}
		value=argv[++i];
		if(!strcmp(arg,"--panel")){snprintf(g_cli.panel,sizeof(g_cli.panel),"%s",value);continue;}
		if(!strcmp(arg,"--ui-shot")){snprintf(g_cli.ui_shot_path,sizeof(g_cli.ui_shot_path),"%s",value);continue;}
		if(!strcmp(arg,"--reel")){snprintf(g_cli.reel_path,sizeof(g_cli.reel_path),"%s",value);continue;}
		if(!strcmp(arg,"--prefab-info")){snprintf(g_cli.prefab_source,sizeof(g_cli.prefab_source),"%s",value);continue;}
		if(!strcmp(arg,"--export")){snprintf(g_cli.export_path,sizeof(g_cli.export_path),"%s",value);continue;}
		if(!strcmp(arg,"--exporter")){snprintf(g_cli.exporter_id,sizeof(g_cli.exporter_id),"%s",value);continue;}
		if(!strcmp(arg,"--opt")){
			const char *eq=strchr(value,'=');
			if(!eq||eq==value||eq-value>=(int)sizeof(g_cli.opt_keys[0])||strlen(eq+1)>=sizeof(g_cli.opt_values[0])||!eq[1]){fprintf(stderr,"invalid option (KEY=VALUE): %s\n",value);g_cli.invalid=true;}
			else if(g_cli.nopts>=CLI_MAX_OPTS){fprintf(stderr,"at most %d --opt options\n",CLI_MAX_OPTS);g_cli.invalid=true;}
			else{snprintf(g_cli.opt_keys[g_cli.nopts],sizeof(g_cli.opt_keys[0]),"%.*s",(int)(eq-value),value);snprintf(g_cli.opt_values[g_cli.nopts],sizeof(g_cli.opt_values[0]),"%s",eq+1);g_cli.nopts++;}
			continue;
		}
		if(!strcmp(arg,"--poster")){snprintf(g_cli.poster_path,sizeof(g_cli.poster_path),"%s",value);continue;}
		if(!strcmp(arg,"--sheet")){snprintf(g_cli.sheet_path,sizeof(g_cli.sheet_path),"%s",value);continue;}
		if(!strcmp(arg,"--columns")){g_cli.sheet_columns=atoi(value);if(g_cli.sheet_columns<1||g_cli.sheet_columns>16){fprintf(stderr,"invalid columns: %s\n",value);g_cli.invalid=true;}continue;}
		if(!strcmp(arg,"--sheet-times")){
			for(char *save=NULL,*tok=strtok_r(strdup(value),", ",&save);tok&&g_cli.nsheet_times<64;tok=strtok_r(NULL,", ",&save)){
				char *end;float t=strtof(tok,&end);
				if(*end||!isfinite(t)){fprintf(stderr,"invalid sheet time: %s\n",tok);g_cli.invalid=true;break;}
				g_cli.sheet_times[g_cli.nsheet_times++]=t;
			}
			continue;
		}
		if(output){g_cli.screenshot_mode=true;snprintf(g_cli.output_path,sizeof(g_cli.output_path),"%s",value);}
		else if(camera) snprintf(g_cli.camera_name,sizeof(g_cli.camera_name),"%s",value);
		else if(output_dir){g_cli.output_dir_set=true;snprintf(g_cli.output_dir,sizeof(g_cli.output_dir),"%s",value);}
		else if(!strcmp(arg,"--format")){
			if(strcasecmp(value,"jpg")&&strcasecmp(value,"jpeg")&&strcasecmp(value,"png")){fprintf(stderr,"unsupported format: %s\n",value);g_cli.invalid=true;}
			else snprintf(g_cli.format,sizeof(g_cli.format),"%s",!strcasecmp(value,"png")?"png":"jpg");
		}else if(!strcmp(arg,"--size")){
			char tail; int w,h;
			if(sscanf(value,"%dx%d%c",&w,&h,&tail)!=2||w<=0||h<=0||w>CLI_MAX_SIZE||h>CLI_MAX_SIZE){fprintf(stderr,"invalid size: %s\n",value);g_cli.invalid=true;}
			else{g_cli.width=w;g_cli.height=h;}
		}else if(!strcmp(arg,"--scale")){
			char *end; float scale=strtof(value,&end);
			if(*end||!isfinite(scale)||scale<=0){fprintf(stderr,"invalid scale: %s\n",value);g_cli.invalid=true;}else g_cli.layout_scale=scale;
		}else if(!strcmp(arg,"--supersample")){
			char *end;long n=strtol(value,&end,10);
			if(*end||n<1||n>CLI_MAX_SUPERSAMPLE){fprintf(stderr,"invalid supersampling: %s\n",value);g_cli.invalid=true;}else g_cli.supersample=(int)n;
		}else if(!strcmp(arg,"--time")){
			char *end; float t=strtof(value,&end);
			if(*end||!isfinite(t)){fprintf(stderr,"invalid time: %s\n",value);g_cli.invalid=true;}else{g_cli.time=t;g_cli.time_set=true;}
		}else if(!strcmp(arg,"--frames")){
			char tail; float a,b,f;
			if(sscanf(value,"%f:%f:%f%c",&a,&b,&f,&tail)!=3||!isfinite(a)||!isfinite(b)||b<a||f<=0||(b-a)*f>CLI_MAX_FRAMES){fprintf(stderr,"invalid frames (START:END:FPS): %s\n",value);g_cli.invalid=true;}
			else{g_cli.frames=true;g_cli.frame_start=a;g_cli.frame_end=b;g_cli.fps=f;}
		}else if(!strcmp(arg,"-d")) g_cli.debug_flags=atoi(value);
	}
	if(ssao) g_cli.debug_flags|=DBG_SSAO;
	if(g_cli.json&&!g_cli.check){fprintf(stderr,"--json applies to --check\n");g_cli.invalid=true;}
	if(g_cli.strict&&(!g_cli.check||g_cli.reel_path[0])){fprintf(stderr,"--strict applies to a scene --check\n");g_cli.invalid=true;}
	if(g_cli.all_cameras&&(!g_cli.check||g_cli.reel_path[0]||g_cli.camera_name[0])){fprintf(stderr,"--all-cameras applies to a scene --check without --camera\n");g_cli.invalid=true;}
	if(g_cli.reel_path[0]&&(g_cli.query||g_cli.prefab_source[0])){fprintf(stderr,"--reel takes no scene or other mode\n");g_cli.invalid=true;}
	if(g_cli.reel_path[0]){
		bool output=g_cli.output_path[0]||g_cli.output_dir_set||g_cli.sheet_path[0];
		if(g_cli.scene_path[0]||g_cli.batch||g_cli.layout||g_cli.list_cameras||g_cli.list_joints||g_cli.frames){fprintf(stderr,"--reel takes no scene or other mode\n");g_cli.invalid=true;}
		else if(g_cli.check==output){fprintf(stderr,"--reel needs --output FILE, --output-dir DIR, --sheet FILE or --check\n");g_cli.invalid=true;}
		else if(g_cli.output_path[0]&&g_cli.output_dir_set){fprintf(stderr,"--reel takes --output or --output-dir, not both\n");g_cli.invalid=true;}
		g_cli.screenshot_mode=!g_cli.check;
		return;
	}
	if(g_cli.poster_path[0]||g_cli.sheet_path[0]){fprintf(stderr,"--poster and --sheet require --reel\n");g_cli.invalid=true;}
	if(g_cli.list_exporters||g_cli.export_path[0]||g_cli.exporter_id[0]||g_cli.nopts){
		if(g_cli.list_exporters&&(g_cli.export_path[0]||g_cli.scene_path[0]||g_cli.check||g_cli.query||g_cli.screenshot_mode)){fprintf(stderr,"--list-exporters takes no scene or other mode\n");g_cli.invalid=true;}
		else if(!g_cli.list_exporters&&!g_cli.export_path[0]){fprintf(stderr,"--exporter and --opt apply to --export\n");g_cli.invalid=true;}
		else if(!g_cli.list_exporters&&(!g_cli.scene_path[0]||g_cli.check||g_cli.query||g_cli.prefab_source[0]||g_cli.screenshot_mode||g_cli.list_cameras||g_cli.list_joints||g_cli.frames)){fprintf(stderr,"--export takes a scene and no other mode\n");g_cli.invalid=true;}
		return;
	}
	int inspections=g_cli.check+g_cli.query+(g_cli.prefab_source[0]!=0);
	if(inspections){
		if(inspections>1||g_cli.screenshot_mode||g_cli.list_cameras||g_cli.list_joints||g_cli.frames){fprintf(stderr,"select one CLI mode\n");g_cli.invalid=true;}
		else if(g_cli.prefab_source[0]&&g_cli.scene_path[0]){fprintf(stderr,"--prefab-info takes a prefab source or file, not a scene\n");g_cli.invalid=true;}
		else if(!g_cli.prefab_source[0]&&!g_cli.scene_path[0]){fprintf(stderr,"%s requires a scene\n",g_cli.check?"--check":"--query");g_cli.invalid=true;}
		return;
	}
	if(g_cli.screenshot_mode&&!g_cli.scene_path[0]){fprintf(stderr,"rendering requires a scene\n");g_cli.invalid=true;}
	if(g_cli.list_cameras&&!g_cli.scene_path[0]){fprintf(stderr,"camera listing requires a scene\n");g_cli.invalid=true;}
	if(g_cli.list_joints&&(!g_cli.scene_path[0]||g_cli.screenshot_mode||g_cli.list_cameras)){fprintf(stderr,"joint listing requires a scene and no other mode\n");g_cli.invalid=true;}
	if(g_cli.frames&&!g_cli.batch){fprintf(stderr,"--frames requires --render\n");g_cli.invalid=true;}
	if(g_cli.batch&&g_cli.output_path[0]&&(!g_cli.frames||!g_cli.camera_name[0]||strcasecmp(strrchr(g_cli.output_path,'.')?strrchr(g_cli.output_path,'.'):"",".mp4"))){
		fprintf(stderr,"--render --output takes FILE.mp4 with --frames and --camera; images go to --output-dir\n");g_cli.invalid=true;
	}
	if((g_cli.layout&&g_cli.batch)||(g_cli.list_cameras&&g_cli.screenshot_mode)){fprintf(stderr,"select one CLI mode\n");g_cli.invalid=true;}
	if(g_cli.screenshot_mode&&!g_cli.batch&&!g_cli.layout&&!g_cli.output_path[0]) strcpy(g_cli.output_path,"screenshot.png");
}

static bool cli_make_dirs(const char *path) {
	char buf[1024];
	if(strlen(path)>=sizeof(buf)){fprintf(stderr,"output directory too long\n");return false;}
	strcpy(buf,path);
	for(char *p=buf+1;;p++){
		if(*p!='/'&&*p) continue;
		char saved=*p;*p=0;
		if(!axMkDir(buf)&&!axPathExists(buf)){fprintf(stderr,"cannot create %s: %s\n",buf,strerror(errno));return false;}
		*p=saved;if(!saved)break;
	}
	return true;
}

static bool cli_select_camera(Scene *scene,const char *name) {
	for(int i=0;i<scene->ncameras;i++) if(!strcmp(scene->cameras[i].name,name)){scene_select_camera(scene,name);return true;}
	fprintf(stderr,"unknown camera: %s\n",name);return false;
}

static bool cli_has_extension(const char *path,const char *ext){
	const char *dot=strrchr(path,'.');
	return dot&&!strcasecmp(dot,ext);
}

#ifndef BUILD_AS_GEM
static int cli_convert_mocap(int argc, char **argv) {
  double fps = 0, scale = CM_PER_METRE;
  const char *dst = NULL;
  if (argc < 5 || argc % 2 == 0 || !cli_has_extension(argv[2], ".fbx")) goto usage;
  for (int i = 3; i < argc; i += 2) {
    if (!strcmp(argv[i], "--output") && !dst) {
      dst = argv[i+1];
      continue;
    }
    char *end;
    double value = strtod(argv[i+1], &end);
    if (*end || !isfinite(value) || value <= 0) goto usage;
    if (!strcmp(argv[i], "--fps")) fps = value;
    else if (!strcmp(argv[i], "--scale")) scale = value;
    else goto usage;
  }
  if (!dst || !cli_has_extension(dst, ".bvh")) goto usage;
  return mixamo_convert(argv[2], dst, fps, scale) ? 0 : 1;
usage:
  fprintf(stderr, "usage: scener --convert-mocap INPUT.fbx --output OUTPUT.bvh [--fps RATE] [--scale UNITS_PER_METRE]\n");
  fflush(stderr);
  return 2;
}
#endif

static bool cli_save_image(const char *path,const uint8_t *pixels,int w,int h){
	bool ok=cli_has_extension(path,".png")?save_image_png(path,pixels,w,h):
	        (cli_has_extension(path,".jpg")||cli_has_extension(path,".jpeg"))?save_image_jpg(path,pixels,w,h,CLI_JPEG_QUALITY):false;
	if(!ok)fprintf(stderr,"cannot write %s (use .png or .jpg)\n",path);
	return ok;
}

/* Contact sheet: box-filtered thumbnails of chosen frames in a grid, for reviewing a whole reel in one image.
   Times default to the middle of each <shot>, or twelve evenly spaced frames when a reel has no shots. */
enum{CLI_SHEET_THUMB=480,CLI_SHEET_MAX=64,CLI_SHEET_DEFAULT_COLUMNS=4,CLI_SHEET_DEFAULT_FRAMES=12};
static bool cli_contact_sheet(reel_t *r,uint8_t *pixels){
	float times[CLI_SHEET_MAX];int n=0;
	if(g_cli.nsheet_times)for(;n<g_cli.nsheet_times;n++)times[n]=g_cli.sheet_times[n];
	else if(r->nshot_marks)for(;n<r->nshot_marks&&n<CLI_SHEET_MAX;n++)times[n]=r->shot_marks[n].start+r->shot_marks[n].duration*0.6f;
	else for(;n<CLI_SHEET_DEFAULT_FRAMES;n++)times[n]=r->duration*(n+0.5f)/CLI_SHEET_DEFAULT_FRAMES;
	int cols=g_cli.sheet_columns?g_cli.sheet_columns:n<CLI_SHEET_DEFAULT_COLUMNS?n:CLI_SHEET_DEFAULT_COLUMNS,rows=(n+cols-1)/cols;
	int tw=CLI_SHEET_THUMB,th=tw*r->height/r->width;
	uint8_t *sheet=calloc((size_t)cols*tw*rows*th,4);
	if(!sheet)return false;
	for(int i=0;i<cols*tw*rows*th;i++)sheet[i*4+3]=255;
	float sx=(float)r->width/tw,sy=(float)r->height/th;
	for(int k=0;k<n;k++){
		if(!reel_gl_render(r,fminf(fmaxf(times[k],0),r->duration-1.0f/r->fps),pixels)){free(sheet);return false;}
		int ox=(k%cols)*tw,oy=(k/cols)*th;
		for(int y=0;y<th;y++)for(int x=0;x<tw;x++){
			int x0=(int)(x*sx),x1=(int)ceilf((x+1)*sx),y0=(int)(y*sy),y1=(int)ceilf((y+1)*sy);
			if(x1>r->width)x1=r->width;if(y1>r->height)y1=r->height;
			unsigned sum[3]={0,0,0},count=0;
			for(int yy=y0;yy<y1;yy++)for(int xx=x0;xx<x1;xx++,count++){const uint8_t *p=pixels+((size_t)yy*r->width+xx)*4;sum[0]+=p[0];sum[1]+=p[1];sum[2]+=p[2];}
			uint8_t *d=sheet+((size_t)(oy+y)*cols*tw+ox+x)*4;
			for(int c=0;c<3;c++)d[c]=count?(uint8_t)(sum[c]/count):0;
		}
		fprintf(stderr,"[reel] sheet row %d col %d: t=%.2f s\n",k/cols+1,k%cols+1,times[k]);
	}
	bool ok=cli_save_image(g_cli.sheet_path,sheet,cols*tw,rows*th);
	free(sheet);return ok;
}

/* Renders a reel: a still (--time or .png/.jpg output), an MP4, or a PNG sequence. */
static bool cli_run_reel(void){
	reel_t *r=reel_load(g_cli.reel_path);
	if(!r)return false;
	bool ok=reel_sample(r,stderr);
	bool video=g_cli.output_path[0]&&cli_has_extension(g_cli.output_path,".mp4");
	if(ok&&g_cli.output_dir_set)ok=cli_make_dirs(g_cli.output_dir);
	ok=ok&&reel_gl_init(r,(g_cli.debug_flags&(DBG_NO_SHADOWS|DBG_WIREFRAME|DBG_SSAO))|DBG_HIDE_CHARS|DBG_HIDE_LIGHTS|DBG_HIDE_GIZMOS);
	uint8_t *pixels=ok?malloc((size_t)r->width*r->height*4):NULL;
	ok=ok&&pixels;
	double start=axGetMilliseconds();
	int frames=0;
	if(ok&&g_cli.sheet_path[0]){
		ok=cli_contact_sheet(r,pixels);
		if(ok&&!g_cli.output_path[0]&&!g_cli.output_dir_set){reel_gl_free(r);reel_free(r);free(pixels);return true;}
	}
	if(ok&&g_cli.output_path[0]&&!video){
		ok=reel_gl_render(r,g_cli.time_set?g_cli.time:r->poster,pixels)&&cli_save_image(g_cli.output_path,pixels,r->width,r->height);
		frames=1;
	}else if(ok){
		reel_video_t *v=video?reel_video_open(g_cli.output_path,r->width,r->height,r->fps):NULL;
		ok=!video||v;
		for(int f=0;ok&&f<reel_frame_count(r);f++,frames++){
			ok=reel_gl_render(r,f/r->fps,pixels);
			if(ok&&v)ok=reel_video_write(v,pixels);
			else if(ok){
				char path[2048];snprintf(path,sizeof(path),"%s/frame_%04d.png",g_cli.output_dir,f);
				ok=cli_save_image(path,pixels,r->width,r->height);
			}
		}
		if(v&&!reel_video_close(v))ok=false;
	}
	double elapsed=axGetMilliseconds()-start;
	if(ok&&g_cli.poster_path[0])ok=reel_gl_render(r,r->poster,pixels)&&cli_save_image(g_cli.poster_path,pixels,r->width,r->height);
	if(ok)fprintf(stderr,"[reel] %s: %d frame%s %dx%d in %.2f s (%.1f ms/frame)%s%s\n",g_cli.reel_path,frames,frames==1?"":"s",
	              r->width,r->height,elapsed/1000,frames?elapsed/frames:0,g_cli.output_path[0]?" -> ":"",g_cli.output_path);
	free(pixels);
	reel_gl_free(r);reel_free(r);
	return ok;
}

#ifndef BUILD_AS_GEM
/* A prefab source such as furniture/chair resolves under ./prefabs, like a scene's <prefab source>. */
static bool cli_prefab_path(char *path,size_t size){
	const char *source=g_cli.prefab_source;
	if(cli_has_extension(source,".blk")){snprintf(path,size,"%s",source);return true;}
	snprintf(path,size,"prefabs/%s.blk",source);
	if(axPathExists(path))return true;
	fprintf(stderr,"prefab not found: %s (looked for %s; pass the .blk path)\n",source,path);
	return false;
}

/* --check, --query and --prefab-info load the scene without a graphics context. */
static int cli_inspect(void){
	char path[1024];
	if(g_cli.prefab_source[0]){if(!cli_prefab_path(path,sizeof(path)))return 1;}
	else snprintf(path,sizeof(path),"%s",g_cli.scene_path);
	Scene scene={0};
	if(!load_scene(path,&scene))return 1;
	if(g_cli.camera_name[0]&&!cli_select_camera(&scene,g_cli.camera_name)){scene_free(&scene);return 1;}
	if(g_cli.time_set)scene_set_time(&scene,g_cli.time);
	int status=0;
	if(g_cli.check){
		/* Each camera's transforms and poses build a different view, so each is checked in turn. */
		if(g_cli.all_cameras&&scene.ncameras) for(int i=0;i<scene.ncameras;i++){
			scene_select_camera(&scene,scene.cameras[i].name);
			if(g_cli.time_set)scene_set_time(&scene,g_cli.time);
			scene_check_geometry(&scene,scene.cameras[i].name);
		}
		else scene_check_geometry(&scene,g_cli.camera_name[0]?g_cli.camera_name:NULL);
		SceneCheckResult result=scene_check_report(&scene,stdout,g_cli.json);
		status=result.errors||(g_cli.strict&&result.warnings)?1:0;
	}else scene_query(&scene,stdout);
	scene_free(&scene);
	return status;
}
#endif

#ifndef BUILD_AS_GEM
static int cli_export(void){
	Scene scene={0};
	if(!load_scene(g_cli.scene_path,&scene))return 1;
	if(g_cli.camera_name[0]&&!cli_select_camera(&scene,g_cli.camera_name)){scene_free(&scene);return 1;}
	if(g_cli.time_set)scene_set_time(&scene,g_cli.time);
	const char *keys[CLI_MAX_OPTS],*values[CLI_MAX_OPTS];
	for(int i=0;i<g_cli.nopts;i++){keys[i]=g_cli.opt_keys[i];values[i]=g_cli.opt_values[i];}
	bool ok=scene_export_file(&scene,g_cli.export_path,g_cli.exporter_id,keys,values,g_cli.nopts,g_cli.time_set?g_cli.time:0);
	scene_free(&scene);
	return ok?0:1;
}
#endif

static void create_app_windows(hinstance_t hinstance) {
#if !defined(BUILD_AS_GEM) && !defined(ORION_THEME)
  set_theme(THEME_METRO);
#endif
  ui_set_instance_stylesheet(hinstance, scener_command_panel_form.stylesheet,
                             scener_command_panel_form.stylesheet_origin);
#ifndef BUILD_AS_GEM
  theme_css_apply_palette();
#endif
#ifdef BUILD_AS_GEM
  g_app->menubar_win = set_app_menu(scener_menubar_proc, kMenus, kNumMenus,
                                    handle_menu_command, hinstance);
  g_app->chrome_win = create_application_chrome("SimpleSketch3D Chrome", NULL, NULL, 0,
      scener_toolbar_proc, &scener_application_toolbar, hinstance);
#else
  g_app->chrome_win = create_application_chrome("SimpleSketch3D Chrome", scener_menubar_proc,
      kMenus, kNumMenus, scener_toolbar_proc, &scener_application_toolbar, hinstance);
  g_app->menubar_win = app_chrome_menubar(g_app->chrome_win);
#endif

  g_app->main_toolbar_win = app_chrome_toolbar(g_app->chrome_win);
  g_app->command_panel_win = create_command_panel_window();
  property_browser_refresh();
  scener_sync_command_state();
}

static const char *scener_file_types[] = { ".blks", NULL };

#ifndef BUILD_AS_GEM
static bool scener_open_file_handler(const char *path) {
  return scener_open_file_path(path);
}
#endif

static uint8_t *cli_downsample(const uint8_t *pixels,int width,int height,int factor) {
	int outW=width/factor,outH=height/factor;
	uint8_t *out=malloc((size_t)outW*outH*4);if(!out)return NULL;
	float linear[256];for(int i=0;i<256;i++)linear[i]=powf(i/CLI_BYTE_MAX,CLI_COLOR_GAMMA);
	for(int y=0;y<outH;y++)for(int x=0;x<outW;x++){
		float sum[3]={0},alpha=0;   /* colour weighted by coverage, so an edge over a transparent background keeps its colour */
		for(int dy=0;dy<factor;dy++)for(int dx=0;dx<factor;dx++){
			const uint8_t *src=pixels+((size_t)(y*factor+dy)*width+x*factor+dx)*4;
			float a=src[3]/CLI_BYTE_MAX;
			for(int c=0;c<3;c++)sum[c]+=linear[src[c]]*a;
			alpha+=a;
		}
		uint8_t *dst=out+((size_t)y*outW+x)*4;
		for(int c=0;c<3;c++)dst[c]=(uint8_t)fminf(CLI_BYTE_MAX,roundf(CLI_BYTE_MAX*powf(alpha>0?sum[c]/alpha:0,1/CLI_COLOR_GAMMA)));
		dst[3]=(uint8_t)roundf(CLI_BYTE_MAX*alpha/(factor*factor));
	}
	return out;
}

static bool scener_write_screenshot(scene_doc_t *doc, const char *path, reel_video_t *video) {
	if (!doc || !path || !path[0]) return false;
	int width = g_cli.width, height = g_cli.height;

	Scene *scene = &doc->scene;
	scene->camFov = scene->camFov > 0 ? scene->camFov : DEFAULT_FOV;
	if (g_cli.camera_name[0] && !g_cli.layout && !cli_select_camera(scene,g_cli.camera_name)) return false;
	if (g_cli.batch && !video) for (int i = 0; i < scene->ncameras; i++)   /* a camera may ask for its own image size */
		if (!strcmp(scene->cameras[i].name, scene->activeCamera) && scene->cameras[i].width > 0) { width = scene->cameras[i].width; height = scene->cameras[i].height; }

	vec3 dir = vsub(scene->camLook, scene->camPos);
	if (vlen(dir) < DIR_EPSILON) dir = v3(0, 0, -1);
	dir = vnorm(dir);
	mat4 proj = scene_camera_projection(scene->camFov, scene->camOrtho, (float)width / (float)height, SCENER_NEAR, SCENER_FAR);
	mat4 view = mat4_lookat(scene->camPos, scene->camLook, scene->worldUp);
	if(g_cli.layout){
		vec3 lo,hi;scene_get_bounds(scene,&lo,&hi);
		bool zup=scene->worldUp.z>0;float spanX=hi.x-lo.x,spanV=zup?hi.y-lo.y:hi.z-lo.z;
		if(!isfinite(spanX)||!isfinite(spanV)||spanX<=0||spanV<=0){fprintf(stderr,"empty layout bounds\n");return false;}
		width=(int)ceilf(spanX*100*g_cli.layout_scale*LAYOUT_PADDING);
		height=(int)ceilf(spanV*100*g_cli.layout_scale*LAYOUT_PADDING);
		if(width>CLI_MAX_SIZE||height>CLI_MAX_SIZE||width<=0||height<=0){fprintf(stderr,"layout dimensions exceed limit; reduce --scale\n");return false;}
		float minH=zup?lo.z:lo.y,maxH=zup?hi.z:hi.y;
		vec3 center=vscale(vadd(lo,hi),0.5f),eye=center;
		if(zup)eye.z=maxH+LAYOUT_EYE_OFFSET;else eye.y=maxH+LAYOUT_EYE_OFFSET;
		view=mat4_lookat(eye,center,zup?v3(0,1,0):v3(0,0,-1));
		float near_clip=LAYOUT_EYE_OFFSET+(maxH-minH)*(1-LAYOUT_CUT_FRACTION),far_clip=LAYOUT_EYE_OFFSET+maxH-minH+1;
		proj=mat4_identity();proj.m[0]=2/(spanX*LAYOUT_PADDING);proj.m[5]=2/(spanV*LAYOUT_PADDING);
		proj.m[10]=-2/(far_clip-near_clip);proj.m[14]=-(far_clip+near_clip)/(far_clip-near_clip);
		scene->camPos=eye;dir=vscale(scene->worldUp,-1);
	}

	int outW=width,outH=height;
	if(width>CLI_MAX_SIZE/g_cli.supersample||height>CLI_MAX_SIZE/g_cli.supersample){fprintf(stderr,"supersampled dimensions exceed %d; reduce --size, --scale or --supersample\n",CLI_MAX_SIZE);return false;}
	width*=g_cli.supersample;height*=g_cli.supersample;
	GLuint fbo = 0, color = 0, depth = 0;
	glGenFramebuffers(1, &fbo);
	glGenTextures(1, &color);
	glGenRenderbuffers(1, &depth);
	glBindTexture(GL_TEXTURE_2D, color);
	glTexImage2D(GL_TEXTURE_2D, 0, GL_SRGB8_ALPHA8, width, height, 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
	glBindRenderbuffer(GL_RENDERBUFFER, depth);
	glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH24_STENCIL8, width, height);
	glBindFramebuffer(GL_FRAMEBUFFER, fbo);
	glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, color, 0);
	glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_STENCIL_ATTACHMENT, GL_RENDERBUFFER, depth);
	glDrawBuffer(GL_COLOR_ATTACHMENT0);
	if(glCheckFramebufferStatus(GL_FRAMEBUFFER)!=GL_FRAMEBUFFER_COMPLETE){fprintf(stderr,"screenshot framebuffer is incomplete\n");glBindFramebuffer(GL_FRAMEBUFFER,0);glDeleteFramebuffers(1,&fbo);glDeleteTextures(1,&color);glDeleteRenderbuffers(1,&depth);return false;}

	ui_begin_frame();
	glBindFramebuffer(GL_FRAMEBUFFER,fbo);
	glViewport(0, 0, width, height);
	glScissor(0, 0, width, height);
	glEnable(GL_SCISSOR_TEST);
	render_frame(scene, width, height, proj, view, scene->camPos, dir, g_cli.debug_flags|DBG_HIDE_GIZMOS|(g_cli.layout?DBG_FLAT:0)|(g_cli.transparent?DBG_TRANSPARENT:0));

	size_t bytes = (size_t)width * (size_t)height * 4;
	uint8_t *pixels = malloc(bytes);
	bool ok=pixels&&capture_framebuffer_rgba(width,height,pixels);
	if(ok&&g_cli.supersample>1){uint8_t *reduced=cli_downsample(pixels,width,height,g_cli.supersample);free(pixels);pixels=reduced;ok=pixels!=NULL;}
	width=outW;height=outH;
	const char *ext=strrchr(path,'.');
	if(ok&&video)ok=reel_video_write(video,pixels);
	else if(ok){
		if(ext&&(!strcasecmp(ext,".jpg")||!strcasecmp(ext,".jpeg")))ok=save_image_jpg(path,pixels,width,height,CLI_JPEG_QUALITY);
		else if(ext&&!strcasecmp(ext,".png"))ok=save_image_png(path,pixels,width,height);
		else{fprintf(stderr,"unsupported screenshot format: %s\n",path);ok=false;}
	}
	if(!ok)fprintf(stderr,"cannot write screenshot: %s\n",path);
	else if(!video)fprintf(stderr,"rendered %s (%dx%d)\n",path,width,height);
	free(pixels);

	glBindFramebuffer(GL_FRAMEBUFFER, 0);
	glDeleteFramebuffers(1, &fbo);
	glDeleteTextures(1, &color);
	glDeleteRenderbuffers(1, &depth);
	return ok;
}

static bool cli_check_render_backend(void) {
	const char *vendor=(const char*)glGetString(GL_VENDOR);
	const char *renderer=(const char*)glGetString(GL_RENDERER);
	const char *version=(const char*)glGetString(GL_VERSION);
	fprintf(stderr,"[scener] OpenGL vendor=%s renderer=%s version=%s\n",vendor?vendor:"unknown",renderer?renderer:"unknown",version?version:"unknown");
	bool shadows=g_cli.screenshot_mode&&!g_cli.layout&&!(g_cli.debug_flags&(DBG_NO_SHADOWS|DBG_WIREFRAME));
	if(shadows&&render_is_apple_software()){
		fprintf(stderr,"[scener] shadow export rejected: Apple Software Renderer produces invalid stencil shadows. Run Scener with GPU access (outside the restricted sandbox). Use -no-shadows only for diagnostic exports. No image was written.\n");
		return false;
	}
	return true;
}

bool gem_init(int argc, char *argv[], hinstance_t hinstance) {
  cli_parse(argc, argv);
  if(g_cli.invalid || !cli_check_render_backend()) return false;

  g_app = calloc(1, sizeof(app_state_t));
  if (!g_app) return false;

  g_app->hinstance   = hinstance;
  g_app->debug_flags  = g_cli.debug_flags;

#ifndef BUILD_AS_GEM
  ui_register_open_file_handler(scener_open_file_handler);
#endif

  srand((unsigned int)time(NULL));
  register_commctl_classes();
  if (g_cli.screenshot_mode) ui_begin_frame();
  shader_init();

  {
    char icons_path[4096];
    int n = snprintf(icons_path, sizeof(icons_path), "%s/../share/scener/icons",
                     ui_get_exe_dir());
    if (n > 0 && (size_t)n < sizeof(icons_path))
      svg_add_icons_dir(hinstance, icons_path);
  }

  if (g_cli.reel_path[0]) {
    bool ok = cli_run_reel();
    ui_request_quit();
    return ok;
  }

  if (!g_cli.screenshot_mode)
    create_app_windows(hinstance);

  g_app->accel = load_accelerators(scener_default_accels, scener_default_accel_count);
  g_app->navigation_accel = load_accelerators(kNavigationAccelEntries, kNavigationAccelCount);
  if (g_app->menubar_win)
    send_message(g_app->menubar_win, kMenuBarMessageSetAccelerators, 0, g_app->accel);

  scene_doc_t *doc = create_document_ex(g_cli.scene_path[0] ? g_cli.scene_path : NULL,
                                        !g_cli.screenshot_mode);
  if (!doc) return false;

  if (g_cli.camera_name[0]) {
    if (!cli_select_camera(&doc->scene, g_cli.camera_name)) return false;
    if (doc->viewport_win) scener_sync_viewport_camera(doc);
  }
  if(g_cli.time!=0){scene_set_time(&doc->scene,g_cli.time);scener_panels_changed(true);}
  if(g_cli.panel[0]&&!scener_panels_select(g_cli.panel)){fprintf(stderr,"no panel plugin '%s' is installed\n",g_cli.panel);return false;}
  if(g_cli.screenshot_mode){
    if(g_cli.batch||g_cli.layout){
      if(!cli_make_dirs(g_cli.output_dir))return false;
      int count=g_cli.layout||g_cli.camera_name[0]?1:doc->scene.ncameras;
      char (*names)[MAX_CAMERA_NAME]=calloc((size_t)count,sizeof(*names));
      if(!names)return false;
      for(int i=0;i<count;i++)snprintf(names[i],sizeof(names[i]),"%s",g_cli.layout?"layout":g_cli.camera_name[0]?g_cli.camera_name:doc->scene.cameras[i].name);
      bool ok=true;
      for(int i=0;i<count&&ok;i++){
        if(strchr(names[i],'/')||strchr(names[i],'\\')||!names[i][0]){fprintf(stderr,"invalid output camera name: %s\n",names[i]);ok=false;break;}
        if(!g_cli.layout)ok=cli_select_camera(&doc->scene,names[i]);
        int frames=g_cli.frames?(int)floorf((g_cli.frame_end-g_cli.frame_start)*g_cli.fps+CLI_FRAME_EPSILON)+1:1;
        reel_video_t *video=NULL;
        if(g_cli.output_path[0]){
          video=reel_video_open(g_cli.output_path,g_cli.width,g_cli.height,g_cli.fps);
          ok=video!=NULL;
        }
        for(int f=0;f<frames&&ok;f++){
          char output[2048];
          if(g_cli.frames){
            scene_set_time(&doc->scene,g_cli.frame_start+f/g_cli.fps);
            snprintf(output,sizeof(output),"%s/%s_%04d.%s",g_cli.output_dir,names[i],f,g_cli.format);
          }else snprintf(output,sizeof(output),"%s/%s.%s",g_cli.output_dir,names[i],g_cli.format);
          ok=scener_write_screenshot(doc,video?g_cli.output_path:output,video);
        }
        if(video&&!reel_video_close(video))ok=false;
        if(video&&ok)fprintf(stderr,"rendered %s (%d frames %dx%d)\n",g_cli.output_path,frames,g_cli.width,g_cli.height);
      }
      free(names);if(!ok)return false;
    }else if(!scener_write_screenshot(doc,g_cli.output_path,NULL))return false;
    ui_request_quit();
  }

  return true;
}

void gem_shutdown(void) {
  if (!g_app) return;

  free_accelerators(g_app->accel);
  free_accelerators(g_app->navigation_accel);
  g_app->accel = NULL;
  g_app->navigation_accel = NULL;

  if (g_app->command_panel_win && is_window(g_app->command_panel_win))
    destroy_window(g_app->command_panel_win);
  g_app->command_panel_win = NULL;

  if (g_app->chrome_win && is_window(g_app->chrome_win))
    destroy_window(g_app->chrome_win);
  g_app->chrome_win = g_app->menubar_win = g_app->main_toolbar_win = NULL;

  while (g_app->docs)
    close_document(g_app->docs);

  if (!g_cli.screenshot_mode) ui_set_instance_stylesheet(g_app->hinstance, NULL, NULL);

  render_deinit();
  shader_deinit();

  free(g_app);
  g_app = NULL;
}

GEM_DEFINE("SimpleSketch3D", SCENER_VERSION, gem_init, gem_shutdown, scener_file_types)

#ifndef BUILD_AS_GEM
int main(int argc, char *argv[]) {
  if (argc > 1 && !strcmp(argv[1], "--convert-mocap")) return cli_convert_mocap(argc, argv);
  cli_parse(argc, argv);
  if(g_cli.invalid)return 2;
  if(g_cli.help){cli_usage();return 0;}
  if(g_cli.version){puts("scener " SCENER_VERSION);return 0;}
  if(g_cli.list_cameras){
    Scene scene={0};if(!load_scene(g_cli.scene_path,&scene))return 1;
    for(int i=0;i<scene.ncameras;i++)puts(scene.cameras[i].name);
    scene_free(&scene);return 0;
  }
  if(g_cli.reel_path[0]&&g_cli.check){
    reel_t *r=reel_load(g_cli.reel_path);
    bool ok=r&&reel_sample(r,stdout);
    reel_free(r);return ok?0:1;
  }
  if(g_cli.list_exporters){export_list(stdout);return 0;}
  if(g_cli.export_path[0])return cli_export();
  if(g_cli.check||g_cli.query||g_cli.prefab_source[0])return cli_inspect();
  if(g_cli.list_joints){
    Scene scene={0};if(!load_scene(g_cli.scene_path,&scene))return 1;
    if(g_cli.camera_name[0]&&!cli_select_camera(&scene,g_cli.camera_name)){scene_free(&scene);return 1;}
    scene_set_time(&scene,g_cli.time);
    scene_print_joints(&scene,stdout);
    scene_free(&scene);return 0;
  }
  bool capture_ui = g_cli.ui_shot_path[0] != '\0';
  int flags = g_cli.screenshot_mode ? UI_INIT_HIDDEN : UI_INIT_DESKTOP;
  if (capture_ui) flags |= UI_INIT_HIDDEN;
  int sample=g_cli.screenshot_mode?g_cli.supersample:1;
  if(g_cli.width>CLI_MAX_SIZE/sample||g_cli.height>CLI_MAX_SIZE/sample){fprintf(stderr,"supersampled dimensions exceed %d\n",CLI_MAX_SIZE);return 2;}
  // The platform drawable and screenshot target must share the working raster size.
  if (!ui_init_graphics(flags, "SimpleSketch3D", g_cli.width*sample, g_cli.height*sample)) return 1;
  if (!gem_init(argc, argv, 0)) {
    ui_shutdown_graphics();
    return 1;
  }
  if (!g_cli.screenshot_mode) {
    if (capture_ui && !ui_request_screenshot(g_cli.ui_shot_path, 92, true)) {
      fprintf(stderr, "Invalid editor screenshot path: %s\n", g_cli.ui_shot_path);
      gem_shutdown();
      ui_shutdown_graphics();
      return 2;
    }
    while (ui_is_running()) {
      ui_event_t e;
      while (!capture_ui && get_message(&e)) {
        if (!translate_accelerator(g_app ? g_app->menubar_win : NULL, &e, scener_active_accelerators()))
          dispatch_message(&e);
      }
      repost_messages();
    }
  }
  gem_shutdown();
  ui_shutdown_graphics();
  return 0;
}
#endif
