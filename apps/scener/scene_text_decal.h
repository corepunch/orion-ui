#ifndef SCENER_SCENE_TEXT_DECAL_H
#define SCENER_SCENE_TEXT_DECAL_H

#include <orion/user/font_sdf.h>

#define SCENE_DECAL_FONT_BASE 64.0f
#define SCENE_DECAL_FONT_SPREAD 8
#define SCENE_DECAL_FONT_ATLAS 1024
#define SCENE_DECAL_MAX_LABEL 256
#define SCENE_DECAL_MAX_VARIANTS 16
#define SCENE_DECAL_MAX_FONT_COUNT 8
#define SCENE_DECAL_MAX_TEXTURE_SIZE 2048
#define SCENE_DECAL_DEFAULT_TEXELS_HIGH 128
#define SCENE_DECAL_DEFAULT_EM_FRACTION .60f
#define SCENE_DECAL_PADDING_FRACTION .025f
#define SCENE_DECAL_SDF_EDGE 128.0f
#define SCENE_DECAL_TEXTURE_BUDGET (64u * 1024u * 1024u)

typedef struct {
	char path[1024];
	font_sdf_t *font;
} scene_decal_font_t;

struct SceneTextFonts {
	scene_decal_font_t fonts[SCENE_DECAL_MAX_FONT_COUNT];
	int count;
	size_t usedBytes;
};

typedef struct {
	font_sdf_t *font;
	const char *fontPath;
	int width, height, align;
	float em;
} scene_text_decal_t;

typedef struct {
	const font_sdf_glyph_t *glyph;
	float x;
} decal_glyph_t;

static void scene_text_font_free(struct SceneTextFonts *fonts){
	if(!fonts) return;
	for(int i=0;i<fonts->count;i++) font_sdf_destroy(fonts->fonts[i].font);
	free(fonts);
}

static scene_decal_font_t *scene_text_font(Scene *s,XmlNode *n,const char *name){
	static const struct { const char *alias,*file; } builtin[]={
		{"sans","DejaVuSans.ttf"},{"sans-medium","DejaVuSans-Bold.ttf"},{"mono","monoid.ttf"}
	};
	char path[sizeof(((scene_decal_font_t*)0)->path)];
	const char *file=node_file(s,n),*slash=strrchr(file,'/');
	const char *builtinFile=NULL;
	for(size_t i=0;i<sizeof(builtin)/sizeof(builtin[0]);i++)
		if(!strcmp(name,builtin[i].alias)){ builtinFile=builtin[i].file; break; }
	int len=builtinFile ? snprintf(path,sizeof(path),"%s/../share/orion/fonts/%s",ui_get_exe_dir(),builtinFile)
		: (name[0]=='/' || !slash) ? snprintf(path,sizeof(path),"%s",name)
		: snprintf(path,sizeof(path),"%.*s/%s",(int)(slash-file),file,name);
	if(len<=0 || len>=(int)sizeof(path)) return NULL;
	if(!s->textFonts) s->textFonts=calloc(1,sizeof(*s->textFonts));
	struct SceneTextFonts *fonts=s->textFonts;
	if(!fonts) return NULL;
	for(int i=0;i<fonts->count;i++) if(!strcmp(path,fonts->fonts[i].path)) return &fonts->fonts[i];
	if(fonts->count>=SCENE_DECAL_MAX_FONT_COUNT) return NULL;
	font_sdf_t *font=font_sdf_create(path,SCENE_DECAL_FONT_BASE,SCENE_DECAL_FONT_SPREAD,SCENE_DECAL_FONT_ATLAS);
	if(!font) return NULL;
	scene_decal_font_t *entry=&fonts->fonts[fonts->count++];
	entry->font=font;
	snprintf(entry->path,sizeof(entry->path),"%s",path);
	return entry;
}

static float scene_decal_sample_sdf(const unsigned char *atlas,int stride,const font_sdf_glyph_t *gl,float x,float y){
	if(x<0 || y<0 || x>=gl->w || y>=gl->h) return 0;
	int a=(int)x,b=(int)y;
	int c=a+1<gl->w?a+1:a,d=b+1<gl->h?b+1:b;
	float u=x-a,v=y-b;
	const unsigned char *base=atlas+(size_t)gl->y*stride+gl->x;
	float top=base[b*stride+a]*(1-u)+base[b*stride+c]*u;
	float bottom=base[d*stride+a]*(1-u)+base[d*stride+c]*u;
	return top*(1-v)+bottom*v;
}

static int scene_decal_text_valid(const char *text){
	if(!text || strlen(text)>SCENE_DECAL_MAX_LABEL) return 0;
	int ink=0;
	for(const char *p=text;*p;p++){
		if(*p=='\n' || *p=='\r' || *p=='\t') return 0;
		if(*p!=' ') ink=1;
	}
	return ink;
}

static unsigned char *scene_decal_text_pixels(const scene_text_decal_t *style,const char *text){
	decal_glyph_t placed[SCENE_DECAL_MAX_LABEL];
	int count=0,width=style->width,height=style->height;
	float scale=style->em/font_sdf_base_size(style->font);
	float advance=0,ascent,descent;
	font_sdf_vmetrics(style->font,&ascent,&descent,NULL);
	const font_sdf_glyph_t *prev=NULL;
	for(uint32_t cp;(cp=font_sdf_utf8_next(&text)) && count<SCENE_DECAL_MAX_LABEL;){
		const font_sdf_glyph_t *glyph=font_sdf_glyph(style->font,cp);
		if(!glyph) return NULL;
		if(prev) advance+=font_sdf_kern(style->font,prev,glyph);
		if(glyph->w && glyph->h) placed[count++]=(decal_glyph_t){glyph,advance};
		advance+=glyph->advance;
		prev=glyph;
	}
	if(!count) return NULL;
	int stride;
	const unsigned char *atlas=font_sdf_pixels(style->font,&stride,NULL);
	unsigned char *rgba=malloc((size_t)width*height*4);
	if(!rgba) return NULL;
	for(size_t i=0;i<(size_t)width*height;i++){
		rgba[i*4]=rgba[i*4+1]=rgba[i*4+2]=255;
		rgba[i*4+3]=0;
	}
	float pad=fmaxf(1,width*SCENE_DECAL_PADDING_FRACTION);
	float start=style->align<0 ? pad : style->align>0 ? width-pad-advance*scale : (width-advance*scale)*.5f;
	float baseline=(height+(ascent+descent)*scale)*.5f;
	float distanceToPixel=(float)font_sdf_padding(style->font)/SCENE_DECAL_SDF_EDGE*scale;
	for(int i=0;i<count;i++){
		const font_sdf_glyph_t *gl=placed[i].glyph;
		float x0=start+(placed[i].x+gl->x_offset)*scale, y0=baseline+gl->y_offset*scale;
		int l=(int)fmaxf(0,floorf(x0)), r=(int)fminf(width,ceilf(x0+gl->w*scale));
		int t=(int)fmaxf(0,floorf(y0)), b=(int)fminf(height,ceilf(y0+gl->h*scale));
		for(int y=t;y<b;y++) for(int x=l;x<r;x++){
			float sdf=scene_decal_sample_sdf(atlas,stride,gl,(x+.5f-x0)/scale-.5f,(y+.5f-y0)/scale-.5f);
			float alpha=fminf(1,fmaxf(0,.5f+(sdf-SCENE_DECAL_SDF_EDGE)*distanceToPixel));
			unsigned char *dst=rgba+((size_t)y*width+x)*4+3;
			*dst=(unsigned char)lroundf(alpha*255+(1-alpha)**dst);
		}
	}
	return rgba;
}

static int scene_decal_text_index(Scene *s,const scene_text_decal_t *style,const char *text){
	for(int i=0;i<s->nscreenTextures;i++){
		ScreenTexture *t=&s->screenTextures[i];
		if(t->label && t->width==style->width && t->height==style->height && t->labelEm==style->em
			&& t->labelAlign==style->align && !strcmp(t->path,style->fontPath) && !strcmp(t->label,text)) return i;
	}
	size_t bytes=(size_t)style->width*style->height*4;
	if(bytes>SCENE_DECAL_TEXTURE_BUDGET-s->textFonts->usedBytes) return -1;
	ScreenTexture t={.width=style->width,.height=style->height,.labelEm=style->em,.labelAlign=style->align};
	snprintf(t.path,sizeof(t.path),"%s",style->fontPath);
	t.label=strdup(text);
	t.pixels=t.label?scene_decal_text_pixels(style,text):NULL;
	if(!t.pixels){ free(t.label); return -1; }
	s->textFonts->usedBytes+=bytes;
	DA_PUSH(s->screenTextures,s->nscreenTextures,s->cscreenTextures,t);
	return s->nscreenTextures-1;
}

static int scene_decal_number(const char *value,float *out){
	if(!value) return 0;
	char *end;
	float v=strtof(value,&end);
	if(end==value || !isfinite(v)) return 0;
	while(isspace((unsigned char)*end)) end++;
	if(*end) return 0;
	*out=v;
	return 1;
}

static int scene_decal_resolution(const char *value,int *width,int *height){
	char *tail,*end;
	long w=strtol(value,&end,10), h=strtol(end,&tail,10);
	int valid=end!=value && isspace((unsigned char)*end) && tail!=end;
	while(isspace((unsigned char)*tail)) tail++;
	if(!valid || *tail || w<1 || h<1 || w>SCENE_DECAL_MAX_TEXTURE_SIZE || h>SCENE_DECAL_MAX_TEXTURE_SIZE) return 0;
	*width=(int)w; *height=(int)h;
	return 1;
}

static int scene_decal_text_source(Scene *s,XmlNode *n,vec3 size,const char *value){
	const char *fontName=xml_attr(n,"font","sans-medium"),*fontSize=xml_attr(n,"fontSize",NULL);
	const char *resolution=xml_attr(n,"resolution",NULL),*align=xml_attr(n,"align","center");
	scene_text_decal_t text={.height=SCENE_DECAL_DEFAULT_TEXELS_HIGH};
	if(resolution){
		if(!scene_decal_resolution(resolution,&text.width,&text.height)){
			scene_issue(s,SCENE_ISSUE_ERROR,"decal",node_file(s,n),n->line,"<decal text> resolution needs two integers in 1..%d",SCENE_DECAL_MAX_TEXTURE_SIZE);
			return -1;
		}
	}else text.width=(int)lroundf(fmaxf(1,fminf(SCENE_DECAL_MAX_TEXTURE_SIZE,text.height*size.x/size.y)));
	float emCm=size.y*CM_PER_METRE*SCENE_DECAL_DEFAULT_EM_FRACTION;
	if((fontSize && !scene_decal_number(fontSize,&emCm)) || emCm<=0 || emCm>size.y*CM_PER_METRE){
		scene_issue(s,SCENE_ISSUE_ERROR,"decal",node_file(s,n),n->line,"<decal text> fontSize in cm must be positive and no greater than decal height");
		return -1;
	}
	if(!strcmp(align,"left")) text.align=-1;
	else if(!strcmp(align,"right")) text.align=1;
	else if(strcmp(align,"center")){
		scene_issue(s,SCENE_ISSUE_ERROR,"decal",node_file(s,n),n->line,"<decal text> align is left, center or right");
		return -1;
	}
	if(!scene_decal_text_valid(value)){
		scene_issue(s,SCENE_ISSUE_ERROR,"decal",node_file(s,n),n->line,"<decal text> needs a nonempty single line of at most %d UTF-8 bytes",SCENE_DECAL_MAX_LABEL);
		return -1;
	}
	scene_decal_font_t *font=scene_text_font(s,n,fontName);
	if(!font){
		scene_issue(s,SCENE_ISSUE_ERROR,"decal",node_file(s,n),n->line,"<decal text> cannot load font '%s' or exceeds the scene font limit",fontName);
		return -1;
	}
	text.font=font->font; text.fontPath=font->path; text.em=emCm*text.height/(size.y*CM_PER_METRE);
	int chosen=scene_decal_text_index(s,&text,value);
	int ok=chosen>=0, count=0;
	float previous=0;
	for(int i=0;i<n->nkids;i++){
		XmlNode *key=n->kids[i];
		if(strcmp(key->tag,"variant")) continue;
		float at;
		const char *keyText=xml_attr(key,"text",NULL),*keyTime=xml_attr(key,"at",NULL);
		if(++count>SCENE_DECAL_MAX_VARIANTS || !scene_decal_number(keyTime,&at) || at<=previous || !scene_decal_text_valid(keyText)){
			scene_issue(s,SCENE_ISSUE_ERROR,"decal",node_file(s,key),key->line,"<variant> needs nonempty text and strictly increasing positive scene times (maximum %d)",SCENE_DECAL_MAX_VARIANTS);
			return -1;
		}
		previous=at;
		int idx=scene_decal_text_index(s,&text,keyText);
		ok=ok && idx>=0;
		if(scene_clock(s)>=at) chosen=idx;
	}
	if(!ok){
		scene_issue(s,SCENE_ISSUE_ERROR,"decal",node_file(s,n),n->line,"<decal text> could not rasterize label within the scene texture budget");
		return -1;
	}
	return chosen;
}

#endif
