/* <model src="Worker.glb"/>: a glTF or GLB file in its rest pose, one object per primitive, in metres with Y up.
   Included by scene.c. */

static void parse_model(Scene *s,XmlNode *n,mat4 M,mat4 R,mat4 parentM,vec3 pos,vec3 rot,vec3 color,float shin,int castsShadow,int renderable,int unlit){
	(void)parentM; (void)pos; (void)rot;
	const char *src=xml_attr(n,"src",""),*file=node_file(s,n),*slash=strrchr(file,'/');
	const char *material=xml_attr(n,"material",NULL);
	char path[1024];
	int length=src[0]=='/'||!slash?snprintf(path,sizeof(path),"%s",src):snprintf(path,sizeof(path),"%.*s/%s",(int)(slash-file),file,src);
	const model_file_t *model=src[0]&&length>0&&length<(int)sizeof(path)?model_file(s,path):NULL;
	if(!model||model->error[0]){
		scene_issue(s,SCENE_ISSUE_ERROR,"model",file,n->line,"<model src=\"%s\">: %s",src,model?model->error:"needs the path of a .glb or .gltf file");
		s->assetError=1; return;
	}
	if(model->warning[0]) scene_issue(s,SCENE_ISSUE_WARNING,"model",file,n->line,"<model src=\"%s\">: %s",src,model->warning);
	for(int i=0;i<n->nkids;i++) if(strcmp(n->kids[i]->tag,"gradient")&&strcmp(n->kids[i]->tag,"map"))
		scene_issue(s,SCENE_ISSUE_WARNING,"model",file,n->kids[i]->line,"<model> ignores <%s>; only <gradient> and <map> apply",n->kids[i]->tag);
	int tinted=material||xml_attr(n,"color",NULL)||(s->prefabTintActive&&xml_attr_i(n,"tint",0));
	float specular=s->activeSpecular,metallic=s->activeMetallic;
	for(int i=0;i<model->nparts;i++){
		const model_part_t *part=&model->parts[i];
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
		scene_add_obj(s,model_part_mesh(part),M,R,c,material||xml_attr(n,"shininess",NULL)?shin:part->shininess,shadow,renderable,unlit||part->unlit);
		SceneObj *o=&s->objs[s->nobjs-1];
		o->image=part->image>=0?&model->images[part->image]:NULL;
		if(part->shaded&&!o->gradient.on){   /* a grey vertex colour is a black to white gradient over Vertex.g */
			o->gradient=gradient_default();
			o->gradient.on=1; o->gradient.from=v3(0,0,0); o->gradient.to=v3(1,1,1);
		}
	}
	s->activeSpecular=specular; s->activeMetallic=metallic;
}
