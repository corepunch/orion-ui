#include "apps/ledger/ledger.h"
#include <stdint.h>
#include <string.h>
#define MAX_INPUT (128*1024)
static unsigned char in[MAX_INPUT],out[MAX_INPUT];
static size_t out_len;static int writes;static db_schema_def_t schema;
static bool collect(void *ctx,const void *bytes,size_t n){(void)ctx;if(!n||n>sizeof(out))return false;memcpy(out,bytes,n);out_len=n;writes++;return true;}
void *input_ptr(void){return in;}
void *output_ptr(void){return out;}
int output_len(void){return (int)out_len;}
int db_roundtrip(int count){
  out_len=0;writes=0;
  if(count<=0||count>sizeof(in))return -1;
  schema=ledger_ib_schema;schema.baseline_version=schema.version;schema.migrate_xml=NULL;
  DB_CLASS(db_schema_xml);
  database_t *db=create_database_with_schema("ib","db_schema_xml",&schema,"");if(!db)return -2;
  if(!db_schema_xml_open_provider(db,in,count,collect,NULL)){database_discard_on_destroy(db);destroy_database(db);return -3;}
  if(db->source_path[0])return -4;
  db->dirty=true;bool ok=send_db_message(db,dbSave,0,NULL)!=0;
  database_discard_on_destroy(db);destroy_database(db);
  return ok&&writes==1 ? (int)out_len : -5;
}
int db_i64_filter_mode(int64_t value,int typed){
  schema=ledger_ib_schema;schema.baseline_version=schema.version;schema.migrate_xml=NULL;
  DB_CLASS(db_schema_xml);database_t *db=create_database_with_schema("ib","db_schema_xml",&schema,"");if(!db)return -1;
  db_entry_t row={0};row.id=1;row.amount_minor=value;
  if(!send_db_message(db,dbInsert,TABLE_ENTRIES,&row))return -2;
  const db_table_schema_t *t=NULL;for(int i=0;i<schema.table_count;i++)if(schema.tables[i].table_id==TABLE_ENTRIES)t=&schema.tables[i];if(!t)return -3;int f=db_schema_field_index(t,"amount_minor");
  result_node_t *r=(void*)send_db_message(db,typed?dbFetchExactInt64:dbFetch,MAKEDWORD(TABLE_ENTRIES,f),typed?(void*)&value:(void*)(intptr_t)value);int n=0;for(result_node_t *p=r;p;p=p->next)n++;free_result_list(r);
  database_discard_on_destroy(db);destroy_database(db);return n;
}

int db_i64_filter_legacy(int64_t value){return db_i64_filter_mode(value,0);}
int db_i64_filter_typed(int64_t value){return db_i64_filter_mode(value,1);}
