/* <model src="Worker.glb"/> or <model plugin="ID"/>: a glTF or GLB file, or what a plugin builds, one object
   per primitive, in metres with Y up, in its rest pose or moved by one of its clips.
   Included by scene.c. */

#include "walker_proxy.h"

static const char *model_attribute(void *context, void *node, const char *key) {
    Scene *s = context;
    for (int i = 0; i < s->nmodelPreviews; i++) {
        scene_model_preview_t *preview = &s->modelPreviews[i];
        if (preview->node == node && !strcmp(preview->key, key)) return preview->value;
    }
    return xml_attr(node, key, NULL);
}

int scene_reload_model(Scene *s, void *node);
const struct model_file_s *scene_model_content(Scene *s, void *node);
static model_file_t *model_of_node(Scene *s, XmlNode *n);
static void scene_rebuild_view(Scene *s);

const char *scene_model_folder(Scene *s, void *node) {
    const char *file = node ? node_file(s, node) : NULL;
    const char *slash = file ? strrchr(file, '/') : NULL;
    static char folder[1024];
    if (!file || snprintf(folder, sizeof(folder), "%.*s", slash ? (int)(slash - file + 1) : 0, file) >= (int)sizeof(folder))
        return NULL;
    return folder;
}

typedef struct { char *key, *value; } saved_preview_t;

static void scene_preview_remove_node(Scene *s, void *node) {
    for (int i = 0; i < s->nmodelPreviews;) {
        scene_model_preview_t *preview = &s->modelPreviews[i];
        if (preview->node != node) { i++; continue; }
        free(preview->key);
        free(preview->value);
        memmove(preview, preview + 1, (size_t)(s->nmodelPreviews - i - 1) * sizeof(*preview));
        s->nmodelPreviews--;
    }
}

static bool scene_preview_add(Scene *s, void *node, const char *key, const char *value) {
    scene_model_preview_t *grown = realloc(s->modelPreviews, (size_t)(s->nmodelPreviews + 1) * sizeof(*grown));
    if (!grown) return false;
    s->modelPreviews = grown;
    char *key_copy = strdup(key), *value_copy = strdup(value);
    if (!key_copy || !value_copy) { free(key_copy); free(value_copy); return false; }
    s->modelPreviews[s->nmodelPreviews++] = (scene_model_preview_t){node, key_copy, value_copy};
    s->cmodelPreviews = s->nmodelPreviews;
    return true;
}

static void scene_preview_restore(Scene *s, void *node, const saved_preview_t *saved, int count) {
    for (int i = 0; i < count; i++) scene_preview_add(s, node, saved[i].key, saved[i].value);
}

int scene_model_preview_attributes(Scene *s, void *node, const char *const *keys, const char *const *values, int count) {
    if (!s || !node || count < 0 || count > 64 || (count && (!keys || !values))) return 0;
    int old_count = 0;
    for (int i = 0; i < s->nmodelPreviews; i++) if (s->modelPreviews[i].node == node) old_count++;
    if (!count && !old_count) return 1;

    saved_preview_t *before = old_count ? calloc((size_t)old_count, sizeof(*before)) : NULL;
    if (old_count && !before) return 0;
    int saved = 0;
    for (int i = 0; i < s->nmodelPreviews; i++) if (s->modelPreviews[i].node == node) {
        before[saved].key = strdup(s->modelPreviews[i].key);
        before[saved].value = strdup(s->modelPreviews[i].value);
        if (!before[saved].key || !before[saved].value) {
            free(before[saved].key);
            free(before[saved].value);
            before[saved].key = before[saved].value = NULL;
            goto rollback;
        }
        saved++;
    }
    for (int i = 0; i < count; i++) {
        if (!keys[i] || !values[i]) goto rollback;
        for (int j = 0; j < i; j++) if (!strcmp(keys[j], keys[i])) goto rollback;
    }

    model_file_t *old = (model_file_t *)scene_model_content(s, node);
    if (old) old->stale = 1;
    scene_preview_remove_node(s, node);
    for (int i = 0; i < count; i++) if (!scene_preview_add(s, node, keys[i], values[i])) goto rollback;
    scene_rebuild_view(s);
    if (scene_model_content(s, node)) {
        model_files_free_stale(s);
        for (int i = 0; i < saved; i++) { free(before[i].key); free(before[i].value); }
        free(before);
        return 1;
    }

rollback:
    {
        model_file_t *failed = (model_file_t *)model_of_node(s, node);
        if (failed) failed->stale = 1;
        scene_preview_remove_node(s, node);
        scene_preview_restore(s, node, before, saved);
        scene_rebuild_view(s);
        model_files_free_stale(s);
    }
    for (int i = 0; i < saved; i++) { free(before[i].key); free(before[i].value); }
    free(before);
    return 0;
}

/* The model an element names, read on first use; NULL for a path that is missing or too long. */
static model_file_t *model_of_node(Scene *s,XmlNode *n){
	const char *plugin=xml_attr(n,"plugin",NULL),*src=plugin?"":xml_attr(n,"src",""),*file=node_file(s,n),*slash=strrchr(file,'/');
	char path[1024],folder[1024];
	if(snprintf(folder,sizeof(folder),"%.*s",slash?(int)(slash-file+1):0,file)>=(int)sizeof(folder)) return NULL;
	if(plugin) return model_file(s,&(model_source_t){.plugin=plugin,.folder=folder,.node=n,.attribute_context=s,.attribute=model_attribute});
	if(!src[0]||snprintf(path,sizeof(path),"%s%s",src[0]=='/'?"":folder,src)>=(int)sizeof(path)) return NULL;
	return model_file(s,&(model_source_t){.path=path});
}

static void parse_model(Scene *s,XmlNode *n,mat4 M,mat4 R,mat4 parentM,vec3 pos,vec3 rot,vec3 color,float shin,int castsShadow,int renderable,int unlit){
	(void)parentM; (void)pos; (void)rot;
	const char *plugin=xml_attr(n,"plugin",NULL),*file=node_file(s,n),*material=xml_attr(n,"material",NULL);
	char label[256]; snprintf(label,sizeof(label),"<model %s=\"%s\">",plugin?"plugin":"src",plugin?plugin:xml_attr(n,"src",""));
	model_file_t *model=model_of_node(s,n);
	if(!model||model->error[0]){
		scene_issue(s,SCENE_ISSUE_ERROR,"model",file,n->line,"%s: %s",label,model?model->error:"needs the path of a .glb or .gltf file, or a plugin");
		s->assetError=1; return;
	}
	if(model->warning[0]) scene_issue(s,SCENE_ISSUE_WARNING,"model",file,n->line,"%s: %s",label,model->warning);
	for(int i=0;i<n->nkids;i++) if(strcmp(n->kids[i]->tag,"gradient")&&strcmp(n->kids[i]->tag,"map"))
		scene_issue(s,SCENE_ISSUE_WARNING,"model",file,n->kids[i]->line,"<model> ignores <%s>; only <gradient> and <map> apply",n->kids[i]->tag);
	const char *clipName=xml_attr(n,"clip",NULL),*proxyMode=xml_attr(n,"shadowProxy",NULL);
	model_play_t play={model,-1,xml_attr_i(n,"loop",1),xml_attr_f(n,"speed",1),xml_attr_f(n,"offset",0)};
	if(clipName&&*clipName&&(play.clip=model_clip(model,clipName))<0){
		char names[256]="";
		for(int i=0;i<model->nclips;i++) snprintf(names+strlen(names),sizeof(names)-strlen(names),"%s%s",i?", ":"",model->clips[i].name);
		scene_issue(s,SCENE_ISSUE_ERROR,"model",file,n->line,"%s has no clip '%s'; it has %s",label,clipName,names[0]?names:"none");
		s->assetError=1; return;
	}
	if(!isfinite(play.speed)||!isfinite(play.offset)){
		scene_issue(s,SCENE_ISSUE_ERROR,"model",file,n->line,"<model> speed and offset must be finite");
		s->assetError=1; return;
	}
	if(play.clip<0&&(xml_attr(n,"speed",NULL)||xml_attr(n,"offset",NULL)||xml_attr(n,"loop",NULL)))
		scene_issue(s,SCENE_ISSUE_WARNING,"model",file,n->line,"<model> speed, offset and loop need a clip");
	/* A bent group or an authored gradient is baked into the vertices, so such a model is made again at every time. */
	int baked=s->wrapRadius!=0||s->activeGradient.on;
	if(play.clip>=0){
		model_pose(model,play.clip,model_play_time(&play,baked?scene_clock(s):s->time));
		if(!baked) DA_PUSH(s->modelPlays,s->nmodelPlays,s->cmodelPlays,play);
	}
	int proxyRequested=proxyMode&&!strcmp(proxyMode,"walker")&&castsShadow;
	SceneShadowProxy *proxy=NULL;
	if(proxyMode&&strcmp(proxyMode,"walker"))
		scene_issue(s,SCENE_ISSUE_ERROR,"model",file,n->line,"<model> shadowProxy must be 'walker'");
	if(proxyRequested&&model->walkerProxySupported){
		if(play.clip<0) model_pose(model,-1,0); /* Another instance may have posed the shared file. */
		proxy=calloc(1,sizeof(*proxy));
		Mesh *proxyMesh=proxy?&proxy->mesh:NULL;
		if(!proxyMesh||!walker_proxy_build(proxyMesh)||!walker_proxy_pose(model,model->walkerProxyJoint,proxyMesh)){
			if(proxy){mesh_free(&proxy->mesh);free(proxy);proxy=NULL;}
			scene_issue(s,SCENE_ISSUE_WARNING,"model",file,n->line,"<model> walker shadow proxy could not be built; using model-part shadows");
		} else {
			if(s->wrapRadius!=0) mesh_wrap(proxyMesh,mat4_mul(s->wrapInv,M),s->wrapRadius,s->wrapStep);
			mesh_compute_face_normals(proxyMesh);
			mesh_build_edges(proxyMesh);
			proxyMesh->refs=1; proxyMesh->serial=mesh_next_serial();
			proxyMesh->moving=play.clip>=0&&!baked;
		}
	} else if(proxyRequested)
		scene_issue(s,SCENE_ISSUE_WARNING,"model",file,n->line,"<model> walker shadow proxy needs one skinned rig with all 24 named joints; using model-part shadows");
	int useProxy=proxy!=NULL;
	int tinted=material||xml_attr(n,"color",NULL)||(s->prefabTintActive&&xml_attr_i(n,"tint",0));
	float specular=s->activeSpecular,metallic=s->activeMetallic;
	for(int i=0;i<model->nparts;i++){
		model_part_t *part=&model->parts[i];
		int shadow=castsShadow&&!useProxy;
		if(shadow&&part->openEdges){
			scene_issue(s,SCENE_ISSUE_WARNING,"model",file,n->line,"%s: part %d has %d open edges and casts no shadow",label,i,part->openEdges);
			shadow=0;
		}
		vec3 c=v3(powf(part->color.x,1/2.2f),powf(part->color.y,1/2.2f),powf(part->color.z,1/2.2f));   /* the shader's sRGB curve */
		if(tinted) c=v3(c.x*color.x,c.y*color.y,c.z*color.z);
		/* the file's finish, unless the scene names its own */
		s->activeSpecular=material||xml_attr(n,"specular",NULL)?specular:part->specular;
		s->activeMetallic=material||xml_attr(n,"metallic",NULL)?metallic:part->metallic;
		float shine=material||xml_attr(n,"shininess",NULL)?shin:part->shininess;
		int flat=unlit||part->unlit,moving=play.clip>=0&&!baked;
		Mesh *posed=moving?model_part_lend(part):NULL;
		if(posed){
			model_deform(model,part,posed);
			mesh_compute_face_normals(posed);
			scene_place_mesh(s,posed,M,c,shine,shadow,renderable,flat);
		} else {
			Mesh mesh=model_part_mesh(part);
			if(play.clip>=0) model_deform(model,part,&mesh);
			scene_add_obj(s,mesh,M,R,c,shine,shadow,renderable,flat);
		}
		SceneObj *o=&s->objs[s->nobjs-1];
		if(i==0&&useProxy){ o->shadowProxy=proxy; proxy=NULL; o->castsShadow=1; scene_obj_update_bounds(o); }
		if(posed){ o->play=s->nmodelPlays; o->playPart=i; }
		o->image=part->image>=0?&model->images[part->image]:NULL;
		if(part->shaded&&!o->gradient.on){   /* a grey vertex colour is a black to white gradient over Vertex.g */
			o->gradient=gradient_default();
			o->gradient.on=1; o->gradient.from=v3(0,0,0); o->gradient.to=v3(1,1,1);
		}
	}
	if(proxy){mesh_free(&proxy->mesh);free(proxy);}
	s->activeSpecular=specular; s->activeMetallic=metallic;
}

/* Poses the models where they stand. The rest of the view stays as it is, with its shadows. */
static void models_set_time(Scene *s){
	int posed=0;
	for(int i=0;i<s->nobjs;i++){
		SceneObj *o=&s->objs[i];
		if(!o->play) continue;
		const model_play_t *play=&s->modelPlays[o->play-1];
		if(posed!=o->play){ model_pose(play->file,play->clip,model_play_time(play,s->time)); posed=o->play; }   /* a model's parts follow each other */
		model_deform(play->file,&play->file->parts[o->playPart],o->mesh);
		mesh_compute_face_normals(o->mesh);
		if(o->shadowProxy&&walker_proxy_pose(play->file,play->file->walkerProxyJoint,&o->shadowProxy->mesh)) mesh_compute_face_normals(&o->shadowProxy->mesh);
		scene_obj_update_bounds(o);
	}
	if(posed) s->poseRev++;
}

/* ---- For the editor: the document's <model> elements by index, in document order. ---- */

int scene_model_clear_previews(Scene *s) {
    if (!s || !s->nmodelPreviews) return 0;
    void **nodes = calloc((size_t)s->nmodelPreviews, sizeof(*nodes));
    if (!nodes) return 0;
    int count = 0;
    for (int i = 0; i < s->nmodelPreviews; i++) {
        void *node = s->modelPreviews[i].node;
        int found = 0;
        for (int j = 0; j < count; j++) if (nodes[j] == node) found = 1;
        if (!found) nodes[count++] = node;
    }
    for (int i = 0; i < count; i++) {
        model_file_t *file = (model_file_t *)model_of_node(s, nodes[i]);
        if (file) file->stale = 1;
    }
    for (int i = 0; i < s->nmodelPreviews; i++) { free(s->modelPreviews[i].key); free(s->modelPreviews[i].value); }
    free(s->modelPreviews);
    s->modelPreviews = NULL;
    s->nmodelPreviews = s->cmodelPreviews = 0;
    free(nodes);
    scene_rebuild_view(s);
    model_files_free_stale(s);
    return count;
}

static XmlNode *model_node_walk(XmlNode *n,int *index){
	if(!strcmp(n->tag,"model")&&(*index)--==0) return n;
	for(int i=0;i<n->nkids;i++){ XmlNode *found=model_node_walk(n->kids[i],index); if(found) return found; }
	return NULL;
}

void *scene_model_node(Scene *s,int index){
	XmlNode *root=s->editRoot;
	return root&&index>=0?model_node_walk(root,&index):NULL;
}

const struct model_file_s *scene_model_content(Scene *s,void *node){
	const model_file_t *model=node?model_of_node(s,node):NULL;
	return model&&!model->error[0]?model:NULL;
}

int scene_set_node_attr(Scene *s,void *node,const char *key,const char *value){
	XmlNode *n=node;
	if(!n||!key||!*key) return 0;
	for(const char *c=key;*c;c++) if(!isalnum((unsigned char)*c)&&!strchr("_-.",*c)) return 0;
	if(value) xml_set_attr(n,key,value);
	else for(int i=0;i<n->nattrs;i++) if(!strcmp(n->attrs[i].name,key)){
		free(n->attrs[i].name); free(n->attrs[i].value); free(n->attrs[i].resolved);
		memmove(n->attrs+i,n->attrs+i+1,(size_t)(--n->nattrs-i)*sizeof(*n->attrs));
		break;
	}
	scene_rebuild_view(s);
	return 1;
}

int scene_reload_model(Scene *s,void *node){
	model_file_t *old=node?model_of_node(s,node):NULL;
	if(!old) return 0;
	old->stale=1;
	scene_rebuild_view(s);   /* releases every mesh and image borrowed from the old one */
	model_files_free_stale(s);
	return scene_model_content(s,node)!=NULL;
}

void scene_select_node(Scene *s,void *node){
	s->createMode=0; s->selectedNode=node; s->selectedRigInstance=NULL; s->selectedRigJoint=NULL; s->selectedObj=-1;
	for(int i=0;i<s->nobjs;i++) if(s->objs[i].editNode==node){ s->selectedObj=i; break; }
}
