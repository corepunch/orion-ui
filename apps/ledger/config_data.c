// Configuration is immutable, typed and never read as executable code.
// The same restricted literal parser is used by native builds and authoring tools.
#include "ledger.h"
#include <lauxlib.h>
#include <lualib.h>
#include <stdint.h>
#include "build/generated/apps/ledger/config_data.h"
static const char *cfg_type_name(db_field_type_t type){
  switch(type){case DB_TYPE_INT:return "integer";case DB_TYPE_INT64:return "int64";
    case DB_TYPE_BOOL:return "boolean";case DB_TYPE_STRING:return "string";case DB_TYPE_DATE:return "date";
    case DB_TYPE_FLOAT:return "float";case DB_TYPE_DOUBLE:return "double";}
  return "unknown";
}
static void cfg_schema_arg(lua_State *L){
  lua_newtable(L);
  for(int i=0;i<ledger_cfg_schema.table_count;i++){
    const db_table_schema_t *t=&ledger_cfg_schema.tables[i];lua_newtable(L);
    for(int j=0;j<t->meta_count;j++){
      const db_field_meta_t *f=&t->meta[j];lua_createtable(L,0,2);
      lua_pushstring(L,cfg_type_name(f->type));lua_setfield(L,-2,"kind");
      lua_pushinteger(L,f->length);lua_setfield(L,-2,"length");
      lua_setfield(L,-2,f->name);
    }
    lua_setfield(L,-2,t->name);
  }
}
static void cfg_set(const db_field_meta_t *f,void *row,lua_State *L){
  char *dst=(char *)row+f->offset;
  switch(f->type){
    case DB_TYPE_INT:*(int *)dst=(int)lua_tointeger(L,-1);break;
    case DB_TYPE_INT64:*(int64_t *)dst=(int64_t)lua_tointeger(L,-1);break;
    case DB_TYPE_BOOL:*(bool *)dst=lua_toboolean(L,-1)!=0;break;
    case DB_TYPE_FLOAT:*(float *)dst=(float)lua_tonumber(L,-1);break;
    case DB_TYPE_DOUBLE:*(double *)dst=(double)lua_tonumber(L,-1);break;
    case DB_TYPE_STRING:case DB_TYPE_DATE:{
      size_t n;const char *v=lua_tolstring(L,-1,&n);memcpy(dst,v,n);dst[n]=0;break;
    }
  }
}
static database_t *cfg_read_data(const char *name,const char *path,bool chart_only){
  FILE *fp=fopen(path,"rb");unsigned char *src=NULL;size_t n=0;database_t *db=NULL;lua_State *L=NULL;
  if(!fp)goto done;
  if(fseek(fp,0,SEEK_END))goto done;
  long len=ftell(fp);if(len<1 || len>2*1024*1024 || fseek(fp,0,SEEK_SET))goto done;
  src=malloc((size_t)len);if(!src || (n=fread(src,1,(size_t)len,fp))!=(size_t)len)goto done;
  L=luaL_newstate();if(!L)goto done;
  // Only embedded trusted parser code runs, in a state with no io, os, package or debug library.
  luaL_requiref(L,"_G",luaopen_base,1);lua_pop(L,1);
  const char *remove[]={"load","loadfile","dofile","collectgarbage","print",NULL};
  for(int i=0;remove[i];i++){lua_pushnil(L);lua_setglobal(L,remove[i]);}
  luaL_requiref(L,LUA_STRLIBNAME,luaopen_string,1);lua_pop(L,1);
  luaL_requiref(L,LUA_TABLIBNAME,luaopen_table,1);lua_pop(L,1);
  luaL_requiref(L,LUA_MATHLIBNAME,luaopen_math,1);lua_pop(L,1);
  luaL_requiref(L,LUA_UTF8LIBNAME,luaopen_utf8,1);lua_pop(L,1);
  if(luaL_loadbufferx(L,ledger_config_data_parser,sizeof(ledger_config_data_parser)-1,"embedded-country-data-reader","t")!=LUA_OK ||
     lua_pcall(L,0,1,0)!=LUA_OK)goto fail;
  lua_getfield(L,-1,"read");lua_pushlstring(L,(const char*)src,n);cfg_schema_arg(L);lua_pushboolean(L,chart_only);
  if(lua_pcall(L,3,1,0)!=LUA_OK)goto fail;
  db=create_database_with_schema_readonly(name,"db_schema_xml",&ledger_cfg_schema,"");
  if(!db)goto done;
  for(int i=0;i<ledger_cfg_schema.table_count;i++){
    const db_table_schema_t *t=&ledger_cfg_schema.tables[i];lua_getfield(L,-1,t->name);
    size_t nr=lua_istable(L,-1)?lua_rawlen(L,-1):0;void *row=nr?malloc(t->record_size):NULL;
    if(nr&&!row)goto discard;
    for(size_t j=1;j<=nr;j++){
      memset(row,0,t->record_size);lua_rawgeti(L,-1,(lua_Integer)j);
      for(int k=0;k<t->meta_count;k++){
        const db_field_meta_t *f=&t->meta[k];lua_getfield(L,-1,f->name);if(!lua_isnil(L,-1))cfg_set(f,row,L);lua_pop(L,1);
      }
      lua_pop(L,1);
      if(!db_schema_xml_overlay_insert(db,t->table_id,row)){free(row);goto discard;}
    }
    free(row);lua_pop(L,1);
  }
  goto done;
discard:destroy_database(db);db=NULL;goto done;
fail:fprintf(stderr,"[ledger] invalid configuration %s: %s\n",path,lua_tostring(L,-1));
done:if(fp)fclose(fp);free(src);if(L)lua_close(L);return db;
}

database_t *ledger_open_configuration(const char *name,const char *path){
  return cfg_read_data(name,path,false);
}
database_t *ledger_open_archived_chart(const char *path){
  return cfg_read_data("cfg",path,true);
}
