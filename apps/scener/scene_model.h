/* <model src="Worker.glb"/>: a glTF or GLB file, one object per primitive, in metres with Y up,
   in its rest pose or moved by one of its clips.
   Included by scene.c. */

static void parse_model(Scene *s,XmlNode *n,mat4 M,mat4 R,mat4 parentM,vec3 pos,vec3 rot,vec3 color,float shin,int castsShadow,int renderable,int unlit){
	(void)parentM; (void)pos; (void)rot;
	const char *src=xml_attr(n,"src",""),*file=node_file(s,n),*slash=strrchr(file,'/');
	const char *material=xml_attr(n,"material",NULL);
	char path[1024];
	int length=src[0]=='/'||!slash?snprintf(path,sizeof(path),"%s",src):snprintf(path,sizeof(path),"%.*s/%s",(int)(slash-file),file,src);
	model_file_t *model=src[0]&&length>0&&length<(int)sizeof(path)?model_file(s,path):NULL;
	if(!model||model->error[0]){
		scene_issue(s,SCENE_ISSUE_ERROR,"model",file,n->line,"<model src=\"%s\">: %s",src,model?model->error:"needs the path of a .glb or .gltf file");
		s->assetError=1; return;
	}
	if(model->warning[0]) scene_issue(s,SCENE_ISSUE_WARNING,"model",file,n->line,"<model src=\"%s\">: %s",src,model->warning);
	for(int i=0;i<n->nkids;i++) if(strcmp(n->kids[i]->tag,"gradient")&&strcmp(n->kids[i]->tag,"map"))
		scene_issue(s,SCENE_ISSUE_WARNING,"model",file,n->kids[i]->line,"<model> ignores <%s>; only <gradient> and <map> apply",n->kids[i]->tag);
	const char *clipName=xml_attr(n,"clip",NULL);
	model_play_t play={model,-1,xml_attr_i(n,"loop",1),xml_attr_f(n,"speed",1),xml_attr_f(n,"offset",0)};
	if(clipName&&*clipName&&(play.clip=model_clip(model,clipName))<0){
		char names[256]="";
		for(int i=0;i<model->nclips;i++) snprintf(names+strlen(names),sizeof(names)-strlen(names),"%s%s",i?", ":"",model->clips[i].name);
		scene_issue(s,SCENE_ISSUE_ERROR,"model",file,n->line,"<model src=\"%s\"> has no clip '%s'; it has %s",src,clipName,names[0]?names:"none");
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
	int tinted=material||xml_attr(n,"color",NULL)||(s->prefabTintActive&&xml_attr_i(n,"tint",0));
	float specular=s->activeSpecular,metallic=s->activeMetallic;
	for(int i=0;i<model->nparts;i++){
		model_part_t *part=&model->parts[i];
		int shadow=castsShadow;
		if(shadow&&part->openEdges){
			scene_issue(s,SCENE_ISSUE_WARNING,"model",file,n->line,"<model src=\"%s\">: part %d has %d open edges and casts no shadow",src,i,part->openEdges);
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
		if(posed){ o->play=s->nmodelPlays; o->playPart=i; }
		o->image=part->image>=0?&model->images[part->image]:NULL;
		if(part->shaded&&!o->gradient.on){   /* a grey vertex colour is a black to white gradient over Vertex.g */
			o->gradient=gradient_default();
			o->gradient.on=1; o->gradient.from=v3(0,0,0); o->gradient.to=v3(1,1,1);
		}
	}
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
		scene_obj_update_bounds(o);
	}
	if(posed) s->poseRev++;
}
