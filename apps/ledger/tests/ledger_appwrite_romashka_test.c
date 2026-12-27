// Real native provider serialization, production Lua storage and mocked HTTP.
// This native test never enables cloud networking or opens a user's book.
#include "test_framework.h"
#include "apps/ledger/ledger.h"
#include "apps/ledger/cloud_native.h"
#include <math.h>
#include <platform/platform.h>
#ifdef LEDGER_NATIVE_APPWRITE
#include <lua.h>
#include <lualib.h>
#include <lauxlib.h>
#define LEDGER_NATIVE_APPWRITE_TEST_TRANSPORT 1

// The Ledger test unity build includes cloud_native.c after this source.
static int aw_sha(lua_State *L);
static int aw_id(lua_State *L);
static int aw_parse_xml(lua_State *L);
static int aw_make_xml(lua_State *L);
static lua_State *rom_mock;
static const char *rom_client_path;
static bool rom_wrapper_client;
static bool rom_paged_client;
static bool rom_draft_client;
static bool rom_fixture_mode;
static bool rom_de_fixture;
static const db_schema_def_t *rom_schema(void) {return ledger_cloud_book_schema();}
static ledger_t rom_book;
static char *rom_last_xml;
static size_t rom_last_size;

// Only this test unity opts into the compile-time native HTTP seam. Actual
// app account/execution/auth code calls it instead of libcurl, never network.
int ledger_native_appwrite_test_http(lua_State *L) {
  const char *method=luaL_checkstring(L,1),*path=luaL_checkstring(L,2);
  size_t size=0;const char *body=lua_isnoneornil(L,3)?NULL:luaL_checklstring(L,3,&size);
  lua_getglobal(L,"json");lua_getfield(L,-1,"encode");lua_newtable(L);
  lua_pushliteral(L,"__http");lua_setfield(L,-2,"operation");lua_newtable(L);
  lua_pushliteral(L,"native-core");lua_setfield(L,-2,"session");
  lua_pushstring(L,method);lua_setfield(L,-2,"method");lua_pushstring(L,path);lua_setfield(L,-2,"path");
  if(body){lua_pushlstring(L,body,size);lua_setfield(L,-2,"body");}
  lua_setfield(L,-2,"request");lua_call(L,1,1);
  printf("ROMASHKA_RPC %s\n",lua_tostring(L,-1));fflush(stdout);lua_pop(L,1);
  char *line=NULL;size_t cap=0;ssize_t n=getline(&line,&cap,stdin);
  if(n<0){free(line);return luaL_error(L,"Native test HTTP disconnected");}
  lua_getfield(L,-1,"decode");lua_pushlstring(L,line,(size_t)n);free(line);lua_call(L,1,1);
  lua_getfield(L,-1,"ok");bool ok=lua_toboolean(L,-1);lua_pop(L,1);
  if(!ok){lua_getfield(L,-1,"error");return lua_error(L);}
  lua_getfield(L,-1,"value");lua_getfield(L,-1,"code");lua_getfield(L,-2,"raw");lua_getfield(L,-3,"retry");
  return 3;
}
static bool rom_call(const char *fn,const char *argument,int returns) {
  lua_getglobal(rom_mock,fn);
  if(argument)lua_pushstring(rom_mock,argument);
  if(lua_pcall(rom_mock,argument?1:0,returns,0)==LUA_OK)return true;
  fprintf(stderr,"[Romashka mock] %s: %s\n",fn,lua_tostring(rom_mock,-1));lua_pop(rom_mock,1);return false;
}
static int rom_counter(const char *name) {
  if(!rom_call(name,NULL,1))return -1;
  int result=(int)lua_tointeger(rom_mock,-1);lua_pop(rom_mock,1);return result;
}
static bool rom_write(void *unused,const void *bytes,size_t size) {
  (void)unused;
  char *copy=malloc(size+1);if(!copy)return false;
  memcpy(copy,bytes,size);copy[size]=0;
  if(rom_wrapper_client){
    char error[256]="";
    if(!ledger_cloud_native_save(copy,size,error,sizeof(error))){fprintf(stderr,"[Romashka mock save] %s\n",error);free(copy);return false;}
  } else {
  lua_getglobal(rom_mock,"rom_mock_save");lua_pushlstring(rom_mock,copy,size);
  if(lua_pcall(rom_mock,1,0,0)!=LUA_OK) {
    fprintf(stderr,"[Romashka mock save] %s\n",lua_tostring(rom_mock,-1));lua_pop(rom_mock,1);free(copy);return false;
  }
  }
  free(rom_last_xml);rom_last_xml=copy;rom_last_size=size;return true;
}
static bool rom_refuse(void *unused,const void *bytes,size_t length){(void)unused;(void)bytes;(void)length;return false;}
static char *rom_seed(size_t *size) {
  const char *materialized=!rom_fixture_mode?getenv("LEDGER_ROMASHKA_TEST_MATERIALIZED"):NULL;
  FILE *fp=fopen(materialized?materialized:rom_de_fixture?"apps/ledger/tests/fixtures/de-reviewed-demo.xml":"apps/ledger/share/configurations/ru-2026/demo.xml","rb");if(!fp)return NULL;
  if(fseek(fp,0,SEEK_END)){fclose(fp);return NULL;}long length=ftell(fp);
  if(length<=0||fseek(fp,0,SEEK_SET)){fclose(fp);return NULL;}
  char *p=malloc((size_t)length+1);if(!p){fclose(fp);return NULL;}
  bool ok=fread(p,1,(size_t)length,fp)==(size_t)length;fclose(fp);if(!ok){free(p);return NULL;}
  p[length]=0;*size=(size_t)length;return p;
}
static int rom_rows(database_t *db,int table){
  result_node_t *list=(void *)send_db_message(db,dbFetch,MAKEDWORD(table,0),NULL);int n=count_result_list(list);free_result_list(list);return n;
}
static long long rom_report(database_t *ib) {
  ledger_build_reports(ib,rom_book.cfg);long long debit=0,credit=0;
  result_node_t *r=(void *)send_db_message(ib,dbFetch,MAKEDWORD(TABLE_BALANCES,0),NULL);
  for(result_node_t *n=r;n;n=n->next){db_balance_t *b=*(db_balance_t **)n->data;if(!b->subaccount){debit+=llround(b->debit_turnover*100);credit+=llround(b->credit_turnover*100);}}
  free_result_list(r);return debit==credit?debit:-1;
}
static bool rom_name(database_t *ib,const char *name) {
  const db_counterparty_t *old=(void *)send_db_message(ib,dbFind,TABLE_COUNTERPARTIES,(void *)(intptr_t)1);
  if(!old)return false;
  db_counterparty_t copy=*old;snprintf(copy.name,sizeof(copy.name),"%s",name);
  return send_db_message(ib,dbUpdate,TABLE_COUNTERPARTIES,&copy)!=0;
}
// Create exactly one new goods purchase from the existing native Romashka
// purchase scenario, reusing its actual supplier and product. Historic stock
// is legacy, so an exact outgoing cost posting correctly refuses this seed.
static bool rom_append_invoice(int *document_id,bool post_now) {
  database_t *ib=rom_book.ib;
  const db_document_t *source=(void *)send_db_message(ib,dbFind,TABLE_DOCUMENTS,(void *)(intptr_t)3);
  if(!source || !source->posted || source->doc_type_id!=1)return false;
  db_document_t d=*source;d.id=0;d.number[0]=0;d.posted=false;
  d.amount=d.vat=d.total=0;d.amount_minor=d.vat_minor=d.total_minor=0;
  snprintf(d.date,sizeof(d.date),"2026-04-01");snprintf(d.supply_date,sizeof(d.supply_date),"2026-04-01");
  snprintf(d.tax_date,sizeof(d.tax_date),"2026-04-01");snprintf(d.due_date,sizeof(d.due_date),"2026-04-30");
  snprintf(d.comment,sizeof(d.comment),"QA Romashka actual appended purchase");
  snprintf(d.shipment_reference,sizeof(d.shipment_reference),"QA shipment 2026-04-01");
  const db_document_t *created=(void *)send_db_message(ib,dbInsert,TABLE_DOCUMENTS,&d);
  if(!created)return false;
  int id=created->id;
  db_doc_line_t line={.document_id=id,.item_id=1,.vat_rate_id=1,.quantity=1,.price=600};
  if(!send_db_message(ib,dbInsert,TABLE_DOC_LINES,&line))return false;
  ledger_recalc_document(ib,rom_book.cfg,id);
  if(post_now&&!ledger_post(ib,rom_book.cfg,id))return false;
  const db_document_t *posted=(void *)send_db_message(ib,dbFind,TABLE_DOCUMENTS,(void *)(intptr_t)id);
  if(!posted||posted->posted!=post_now||!posted->exact_money||posted->amount_minor!=60000||
      posted->vat_minor!=13200||posted->total_minor!=73200)return false;
  *document_id=id;return true;
}
static bool rom_check_open(int expected_documents,int expected_entries,long long expected_sum,const char *name) {
  if(!rom_call("rom_mock_open",NULL,1))return false;
  size_t size=0;const char *bytes=lua_tolstring(rom_mock,-1,&size);
  database_t *reopened=create_database_with_schema("ib","ledger_ib",rom_schema(),"");
  if(!reopened||!db_schema_xml_open_provider(reopened,bytes,size,rom_refuse,NULL)){if(reopened)destroy_database(reopened);lua_pop(rom_mock,1);return false;}
  lua_pop(rom_mock,1);register_database("ib",reopened);
  const db_counterparty_t *party=(void *)send_db_message(reopened,dbFind,TABLE_COUNTERPARTIES,(void *)(intptr_t)1);
  bool ok=party&&!strcmp(party->name,name)&&rom_rows(reopened,TABLE_DOCUMENTS)==expected_documents&&
    rom_rows(reopened,TABLE_ENTRIES)==expected_entries&&rom_report(reopened)==expected_sum;
  database_discard_on_destroy(reopened);destroy_database(reopened);register_database("ib",rom_book.ib);return ok;
}
static bool rom_reopen_for_write(void) {
  if(rom_wrapper_client){
    ledger_cloud_native_close();void *bytes=NULL;size_t size=0;char error[256]="";
    if(!ledger_cloud_native_login(rom_client_path,"ru-2026","Romashka native fixture","native@example.invalid","qa-only-password",LEDGER_BOOK_OPEN,&bytes,&size,error,sizeof(error)))return false;
    database_t *reopened=create_database_with_schema("ib","ledger_ib",rom_schema(),"");
    bool ok=reopened&&db_schema_xml_open_provider(reopened,bytes,size,rom_write,NULL);free(bytes);
    if(!ok||reopened->source_path[0]){if(reopened)destroy_database(reopened);return false;}
    database_t *old=rom_book.ib;rom_book.ib=reopened;register_database("ib",reopened);
    database_discard_on_destroy(old);destroy_database(old);return true;
  }
  if(!rom_call("rom_mock_reopen_live",NULL,1))return false;
  size_t size=0;const char *bytes=lua_tolstring(rom_mock,-1,&size);
  database_t *reopened=create_database_with_schema("ib","ledger_ib",rom_schema(),"");
  if(!reopened||!db_schema_xml_open_provider(reopened,bytes,size,rom_write,NULL)){if(reopened)destroy_database(reopened);lua_pop(rom_mock,1);return false;}
  lua_pop(rom_mock,1);
  database_t *old=rom_book.ib;rom_book.ib=reopened;register_database("ib",reopened);
  database_discard_on_destroy(old);destroy_database(old);
  return true;
}
static bool rom_demo_clock(const char *operation){
  printf("ROMASHKA_RPC {\"operation\":\"%s\",\"request\":{}}\n",operation);fflush(stdout);
  char *line=NULL;size_t cap=0;ssize_t n=getline(&line,&cap,stdin);
  bool ok=n>0&&strstr(line,"\"ok\":true");free(line);return ok;
}
#include "ledger_guest_save_check.h"

static bool rom_await_guest_save_slot(void){
  return rom_demo_clock("__demo_advance");
}

static void rom_demo_current_test(const char *share,bool german){
  const char *profile=german?"de-2026":"ru-2026",*other=german?"ru-2026":"de-2026";
  const int documents=german?10:16,entries=german?48:58;
  const long long turn=german?7320849LL:703666400LL;
  TEST("Actual anonymous online-only reviewed guest demo, private role, rate and expiry, no local data");
  const char *disabled=getenv("LEDGER_ROMASHKA_TEST_DISABLED_SHARE");ASSERT_NOT_NULL(disabled);
  ledger_cloud_options_t options=ledger_cloud_native_options(disabled);
  ASSERT(!options.accounts && !options.demo_profile[0],"disabled build offers no cloud actions");
  options=ledger_cloud_native_options(share);
  ASSERT_FALSE(options.accounts);
  ASSERT_STR_EQUAL(options.demo_profile,profile);
  ASSERT_STR_EQUAL(options.demo_name,german?"Musterfirma GmbH (DEMO)":"ООО \"Ромашка\"");
  void *xml=NULL;size_t n=0;char error[256]="",owner[128]="";
  ASSERT_FALSE(ledger_cloud_native_guest_auth(disabled,profile,error,sizeof(error)));ASSERT_FALSE(ledger_cloud_native_active());
  ASSERT_FALSE(ledger_cloud_native_guest_auth(share,other,error,sizeof(error)));ASSERT_FALSE(ledger_cloud_native_active());
  ASSERT_FALSE(ledger_cloud_native_login(share,profile,"","","",LEDGER_BOOK_DEMO,&xml,&n,error,sizeof(error)));
  ASSERT(!xml&&!n&&!ledger_cloud_native_active(),"guest demo requires verified anonymous session");
  DB_CLASS(db_schema_xml);DB_CLASS(ledger_ib);g_ledger=&rom_book;
  snprintf(rom_book.configuration,sizeof(rom_book.configuration),"%s",profile);
  snprintf(rom_book.config_dir,sizeof(rom_book.config_dir),"apps/ledger/share/configurations/%s",profile);
  char cfg_path[512];snprintf(cfg_path,sizeof(cfg_path),"%s/configuration.lua",rom_book.config_dir);
  rom_book.cfg=ledger_open_configuration("cfg",cfg_path);ASSERT_NOT_NULL(rom_book.cfg);
  register_database("cfg",rom_book.cfg);ASSERT_TRUE(ledger_script_open(rom_book.config_dir,NULL));
  ASSERT_TRUE(rom_demo_clock("__demo_bad_session"));
  ASSERT_FALSE(ledger_cloud_native_guest_auth(share,profile,error,sizeof(error)));ASSERT_FALSE(ledger_cloud_native_active());
  ASSERT_TRUE(rom_demo_clock("__demo_good_session"));
  ASSERT_TRUE(ledger_cloud_native_guest_auth(share,profile,error,sizeof(error)));
  ASSERT_TRUE(ledger_cloud_native_owner(owner,sizeof(owner)));ASSERT_STR_EQUAL(owner,"appwrite:native-anon-2");
  ASSERT_FALSE(ledger_cloud_native_demo_active());
  ASSERT_FALSE(ledger_cloud_native_login(share,profile,"QA private name","","",LEDGER_BOOK_OPEN,&xml,&n,error,sizeof(error)));
  ASSERT(!xml&&!n&&!ledger_cloud_native_demo_active(),"anonymous demo cannot open a personal book");
  ASSERT_FALSE(ledger_cloud_native_login(share,profile,"QA private name","","",LEDGER_BOOK_CREATE,&xml,&n,error,sizeof(error)));
  ASSERT(!xml&&!n&&!ledger_cloud_native_demo_active(),"anonymous demo cannot create a personal book");
  ASSERT_TRUE(ledger_cloud_native_login(share,profile,"","","",LEDGER_BOOK_DEMO,&xml,&n,error,sizeof(error)));
  ASSERT_TRUE(ledger_cloud_native_demo_active());
  rom_book.ib=create_database_with_schema("ib","ledger_ib",ledger_cloud_book_schema(),"");ASSERT_NOT_NULL(rom_book.ib);
  ASSERT_TRUE(db_schema_xml_open_provider(rom_book.ib,xml,n,rom_write,NULL));free(xml);xml=NULL;
  ASSERT(!rom_book.ib->source_path[0],"reviewed demo is server only");register_database("ib",rom_book.ib);
  ASSERT_EQUAL(rom_rows(rom_book.ib,TABLE_DOCUMENTS),documents);ASSERT_EQUAL(rom_rows(rom_book.ib,TABLE_ENTRIES),entries);ASSERT_EQUAL(rom_report(rom_book.ib),turn);
  ASSERT_TRUE(rom_name(rom_book.ib,"QA Romashka demo edit"));ASSERT_TRUE(send_db_message(rom_book.ib,dbSave,0,NULL));
  ASSERT_TRUE(rom_demo_clock("__demo_freeze"));
  ASSERT_TRUE(rom_name(rom_book.ib,"QA Romashka demo retry"));ASSERT_FALSE(send_db_message(rom_book.ib,dbSave,0,NULL));
  ASSERT_TRUE(send_db_message(rom_book.ib,dbGetDirty,0,NULL));
  ASSERT_TRUE(rom_demo_clock("__demo_advance"));ASSERT_TRUE(send_db_message(rom_book.ib,dbSave,0,NULL));
  database_discard_on_destroy(rom_book.ib);destroy_database(rom_book.ib);ASSERT_TRUE(ledger_cloud_native_active());
  ASSERT_TRUE(ledger_cloud_native_login(share,profile,"","","",LEDGER_BOOK_DEMO,&xml,&n,error,sizeof(error)));
  ASSERT_TRUE(ledger_cloud_native_demo_active());
  rom_book.ib=create_database_with_schema("ib","ledger_ib",ledger_cloud_book_schema(),"");ASSERT_NOT_NULL(rom_book.ib);
  ASSERT_TRUE(db_schema_xml_open_provider(rom_book.ib,xml,n,rom_write,NULL));free(xml);xml=NULL;
  ASSERT(!rom_book.ib->source_path[0],"reopened demo has no writable file");register_database("ib",rom_book.ib);
  const db_counterparty_t *party=(const void*)send_db_message(rom_book.ib,dbFind,TABLE_COUNTERPARTIES,(void*)(intptr_t)1);ASSERT_NOT_NULL(party);
  ASSERT_STR_EQUAL(party->name,"QA Romashka demo retry");ASSERT_EQUAL(rom_report(rom_book.ib),turn);
  if(german){
    rom_book.demo_mode=true;
    snprintf(rom_book.share_dir,sizeof(rom_book.share_dir),"%s",share);
    ASSERT_TRUE(guest_save_check(&rom_book,profile,rom_await_guest_save_slot));
    rom_book.demo_mode=false;
  }
  ASSERT_TRUE(rom_demo_clock("__demo_stale"));
  ASSERT_TRUE(rom_name(rom_book.ib,"QA demo stale refused"));ASSERT_FALSE(send_db_message(rom_book.ib,dbSave,0,NULL));
  ASSERT_TRUE(send_db_message(rom_book.ib,dbGetDirty,0,NULL));
  database_discard_on_destroy(rom_book.ib);destroy_database(rom_book.ib);
  ASSERT_TRUE(ledger_cloud_native_login(share,profile,"","","",LEDGER_BOOK_DEMO,&xml,&n,error,sizeof(error)));
  rom_book.ib=create_database_with_schema("ib","ledger_ib",ledger_cloud_book_schema(),"");ASSERT_NOT_NULL(rom_book.ib);
  ASSERT_TRUE(db_schema_xml_open_provider(rom_book.ib,xml,n,rom_write,NULL));free(xml);xml=NULL;register_database("ib",rom_book.ib);
  party=(const void*)send_db_message(rom_book.ib,dbFind,TABLE_COUNTERPARTIES,(void*)(intptr_t)1);ASSERT_NOT_NULL(party);
  ASSERT_STR_EQUAL(party->name,"QA demo concurrent winner");
  ASSERT_TRUE(rom_demo_clock("__demo_expire"));
  ASSERT_TRUE(rom_name(rom_book.ib,"QA demo expired refused"));ASSERT_FALSE(send_db_message(rom_book.ib,dbSave,0,NULL));
  ASSERT_TRUE(send_db_message(rom_book.ib,dbGetDirty,0,NULL));ASSERT(!rom_book.ib->source_path[0],"no fallback when demo expires");
  database_discard_on_destroy(rom_book.ib);destroy_database(rom_book.ib);
  ASSERT_FALSE(ledger_cloud_native_login(share,profile,"","","",LEDGER_BOOK_DEMO,&xml,&n,error,sizeof(error)));
  ASSERT(strstr(error,"new demo company") && !strstr(error,"Sign in"),"expired guests need a fresh demo, not an account");
  ASSERT(!xml&&!n&&!ledger_cloud_native_demo_active(),"expired demo cannot be reopened");ledger_cloud_native_close();ASSERT_FALSE(ledger_cloud_native_active());
  free(rom_last_xml);rom_last_xml=NULL;ledger_script_close();destroy_database(rom_book.cfg);g_ledger=NULL;
  PASS();
}
static void rom_empty_current_test(const char *share) {
  TEST("Actual native cloud empty current-v11 book, sign out and fresh reopen, no local file");
  ledger_cloud_options_t options=ledger_cloud_native_options(share);
  ASSERT(options.accounts && !options.demo_profile[0],"private example does not advertise an anonymous demo");
  DB_CLASS(db_schema_xml);DB_CLASS(ledger_ib);g_ledger=&rom_book;
  snprintf(rom_book.configuration,sizeof(rom_book.configuration),"de-2026");
  snprintf(rom_book.config_dir,sizeof(rom_book.config_dir),"apps/ledger/share/configurations/de-2026");
  rom_book.cfg=ledger_open_configuration("cfg","apps/ledger/share/configurations/de-2026/configuration.lua");ASSERT_NOT_NULL(rom_book.cfg);
  register_database("cfg",rom_book.cfg);ASSERT_TRUE(ledger_script_open(rom_book.config_dir,NULL));
  void *xml=NULL;size_t n=0;char error[256]="",owner[128]="";
  ASSERT_TRUE(ledger_cloud_native_login(share,"de-2026","Empty current native QA","native@example.invalid","qa-only-password",LEDGER_BOOK_CREATE,&xml,&n,error,sizeof(error)));
  ASSERT_TRUE(ledger_cloud_native_active());ASSERT_TRUE(ledger_cloud_native_owner(owner,sizeof(owner)));
  ASSERT_STR_EQUAL(owner,"appwrite:native-test-owner");
  ASSERT(ledger_command_allowed(ID_DOC_NEW) && ledger_command_allowed(ID_DOC_POST),
         "cloud service invoices remain available");
  for (int id=1; id<=16; id++) {
    const db_doc_type_t *kind=(const db_doc_type_t *)send_db_message(rom_book.cfg,dbFind,TABLE_DOC_TYPES,(void *)(intptr_t)id);
    ASSERT_NOT_NULL(kind);
    ASSERT(ledger_document_type_allowed(kind)==(id==1 || id==2 || id==16),
           "cloud forms require exact invoice types even when payments share the document form");
  }
  const uint16_t local_only[]={ID_DOC_NEW_BANK_PAYMENT,ID_DOC_NEW_OPERATION,ID_DOC_NEW_ASSETS,
    ID_DOC_NEW_PAYROLL,ID_DOC_CLOSE_MONTH,ID_DOC_LOCK_PERIOD,ID_DOC_REVERSE,ID_DOC_UNPOST,ID_REPORT_RECALC};
  for(size_t i=0;i<ARRAY_LEN(local_only);i++)
    ASSERT(!ledger_command_allowed(local_only[i]),"unsupported cloud accounting action must be refused before editing");
  rom_book.ib=create_database_with_schema("ib","ledger_ib",ledger_cloud_book_schema(),"");ASSERT_NOT_NULL(rom_book.ib);
  ASSERT_TRUE(db_schema_xml_open_provider(rom_book.ib,xml,n,rom_write,NULL));free(xml);xml=NULL;
  ASSERT(!rom_book.ib->source_path[0],"new online book has no writable local infobase");
  ASSERT_TRUE(ledger_command_allowed(ID_DOC_LOCK_PERIOD));
  rom_book.demo_mode=true;
  ASSERT_FALSE(ledger_command_allowed(ID_DOC_LOCK_PERIOD));
  rom_book.demo_mode=false;
  register_database("ib",rom_book.ib);ASSERT_TRUE(ledger_apply_extensions(rom_book.ib,rom_book.cfg));
  ASSERT_EQUAL(rom_rows(rom_book.ib,TABLE_DOCUMENTS),0);ASSERT_EQUAL(rom_rows(rom_book.ib,TABLE_ENTRIES),0);
  ASSERT_EQUAL(rom_rows(rom_book.ib,TABLE_ORGANIZATIONS),1);
  rom_book.ib->dirty=true;ASSERT_TRUE(send_db_message(rom_book.ib,dbSave,0,NULL));
  ASSERT(rom_last_xml&&strstr(rom_last_xml,"orion-version=\"11\"")&&!strstr(rom_last_xml,"orion-history"),"fresh v11 root without migration history");
  database_discard_on_destroy(rom_book.ib);destroy_database(rom_book.ib);ledger_cloud_native_close();ASSERT_FALSE(ledger_cloud_native_active());
  ASSERT_TRUE(ledger_cloud_native_login(share,"de-2026","Empty current native QA","native@example.invalid","qa-only-password",LEDGER_BOOK_OPEN,&xml,&n,error,sizeof(error)));
  rom_book.ib=create_database_with_schema("ib","ledger_ib",ledger_cloud_book_schema(),"");ASSERT_NOT_NULL(rom_book.ib);
  ASSERT_TRUE(db_schema_xml_open_provider(rom_book.ib,xml,n,rom_refuse,NULL));free(xml);
  ASSERT(!rom_book.ib->source_path[0],"fresh online re-open has no local writable duplicate");
  ASSERT_EQUAL(rom_rows(rom_book.ib,TABLE_ORGANIZATIONS),1);ASSERT_EQUAL(rom_rows(rom_book.ib,TABLE_DOCUMENTS),0);ASSERT_EQUAL(rom_rows(rom_book.ib,TABLE_ENTRIES),0);
  database_discard_on_destroy(rom_book.ib);destroy_database(rom_book.ib);ledger_cloud_native_close();ASSERT_FALSE(ledger_cloud_native_active());
  free(rom_last_xml);rom_last_xml=NULL;ledger_script_close();destroy_database(rom_book.cfg);g_ledger=NULL;
  PASS();
}
static bool rom_draft_qa_reopen(const char *share,const char *profile,const char *name,int mode) {
  void *xml=NULL;size_t n=0;char error[512]="";
  if(rom_book.ib){database_discard_on_destroy(rom_book.ib);destroy_database(rom_book.ib);rom_book.ib=NULL;}
  ledger_cloud_native_close();
  if(!ledger_cloud_native_login(share,profile,name,"native@example.invalid","qa-only-password",mode,&xml,&n,error,sizeof(error))){fprintf(stderr,"Draft QA login: %s\n",error);return false;}
  rom_book.ib=create_database_with_schema("ib","ledger_ib",ledger_cloud_book_schema(),"");
  bool ok=rom_book.ib&&db_schema_xml_open_provider(rom_book.ib,xml,n,rom_write,NULL);free(xml);
  if(!ok||rom_book.ib->source_path[0])return false;
  register_database("ib",rom_book.ib);return ledger_apply_extensions(rom_book.ib,rom_book.cfg)&&ledger_report_session_start(rom_book.ib,rom_book.cfg);
}
static int rom_draft_qa_invoice(int party,int item,const char *date,bool two,bool post,int *last_line){
  db_document_t d={.doc_type_id=2,.counterparty_id=party,.rate=1};
  snprintf(d.date,sizeof(d.date),"%s",date);snprintf(d.supply_date,sizeof(d.supply_date),"%s",date);snprintf(d.tax_date,sizeof(d.tax_date),"%s",date);
  snprintf(d.supply_kind,sizeof(d.supply_kind),"services");snprintf(d.tax_scheme,sizeof(d.tax_scheme),"ordinary");
  const db_document_t *stored=(void*)send_db_message(rom_book.ib,dbInsert,TABLE_DOCUMENTS,&d);
  if(!stored)return 0;int id=stored->id;
  db_doc_line_t line={.document_id=id,.item_id=item,.vat_rate_id=1,.quantity=1,.price=22.56};
  const db_doc_line_t *l=(void*)send_db_message(rom_book.ib,dbInsert,TABLE_DOC_LINES,&line);if(!l)return 0;
  if(two){line.price=10.01;l=(void*)send_db_message(rom_book.ib,dbInsert,TABLE_DOC_LINES,&line);if(!l)return 0;}
  if(last_line)*last_line=l->id;
  if(post&&!ledger_post(rom_book.ib,rom_book.cfg,id))return 0;
  return id;
}
static void rom_draft_current_test(const char *share,bool german){
  TEST(german?"Actual reviewed Musterfirma online draft deletion with unrelated posted/payroll history":"Actual online native GB exact draft line removal and complete never-posted draft deletion, fresh sign-in/reopen");
  const char *profile=german?"de-2026":"gb-2026",*name=german?"Musterfirma draft native QA":"Draft deletion native QA";
  DB_CLASS(db_schema_xml);DB_CLASS(ledger_ib);g_ledger=&rom_book;
  snprintf(rom_book.configuration,sizeof(rom_book.configuration),"%s",profile);
  snprintf(rom_book.config_dir,sizeof(rom_book.config_dir),"apps/ledger/share/configurations/%s",profile);
  char cfg_path[512];snprintf(cfg_path,sizeof(cfg_path),"%s/configuration.lua",rom_book.config_dir);
  rom_book.cfg=ledger_open_configuration("cfg",cfg_path);ASSERT_NOT_NULL(rom_book.cfg);
  register_database("cfg",rom_book.cfg);ASSERT_TRUE(ledger_script_open(rom_book.config_dir,NULL));
  ASSERT_TRUE(rom_draft_qa_reopen(share,profile,name,german?LEDGER_BOOK_EXAMPLE:LEDGER_BOOK_CREATE));
  if(!german){rom_book.ib->dirty=true;ASSERT_TRUE(send_db_message(rom_book.ib,dbSave,0,NULL));}
  int party=2,posted=1;
  if(!german){
    db_organization_t org=*(db_organization_t*)send_db_message(rom_book.ib,dbFind,TABLE_ORGANIZATIONS,(void*)(intptr_t)1);
    snprintf(org.name,sizeof(org.name),"Synthetic QA company");snprintf(org.address,sizeof(org.address),"Synthetic QA address");snprintf(org.vat_id,sizeof(org.vat_id),"QA-VAT");
    ASSERT_TRUE(send_db_message(rom_book.ib,dbUpdate,TABLE_ORGANIZATIONS,&org));
    db_counterparty_t buyer={0};snprintf(buyer.name,sizeof(buyer.name),"QA customer");snprintf(buyer.address,sizeof(buyer.address),"QA buyer address");snprintf(buyer.country_code,sizeof(buyer.country_code),"GB");
    const db_counterparty_t *p=(void*)send_db_message(rom_book.ib,dbInsert,TABLE_COUNTERPARTIES,&buyer);ASSERT_NOT_NULL(p);party=p->id;
  }
  db_item_t service={.unit_id=1,.vat_rate_id=1,.price=22.56};
  snprintf(service.name,sizeof(service.name),"QA consultancy");snprintf(service.kind,sizeof(service.kind),"service");
  const db_item_t *item=(void*)send_db_message(rom_book.ib,dbInsert,TABLE_ITEMS,&service);ASSERT_NOT_NULL(item);int item_id=item->id;
  if(!german){posted=rom_draft_qa_invoice(party,item_id,"2026-04-01",false,true,NULL);ASSERT_TRUE(posted);}
  ASSERT_TRUE(send_db_message(rom_book.ib,dbSave,0,NULL));
  int docs=rom_rows(rom_book.ib,TABLE_DOCUMENTS),lines=rom_rows(rom_book.ib,TABLE_DOC_LINES);
  int revs=rom_rows(rom_book.ib,TABLE_POSTING_REVISIONS),captured=rom_rows(rom_book.ib,TABLE_REVISION_LINES),entries=rom_rows(rom_book.ib,TABLE_ENTRIES);
  long long report=rom_report(rom_book.ib);
  ASSERT_EQUAL(docs,german?10:1);ASSERT_EQUAL(entries,german?48:2);ASSERT_EQUAL(report,german?7320849:2707);
  int last=0,draft=rom_draft_qa_invoice(party,item_id,"2026-04-02",true,false,&last);ASSERT(draft&&last,"two-line editable draft");
  const db_document_t *d=(void*)send_db_message(rom_book.ib,dbFind,TABLE_DOCUMENTS,(void*)(intptr_t)draft);
  ASSERT(d&&!d->posted&&d->exact_money&&d->total_minor==(german?3876:3908),"exact two-line independently computed total");
  ASSERT_TRUE(send_db_message(rom_book.ib,dbSave,0,NULL));
  const char *capture=german?NULL:getenv("LEDGER_DRAFT_UI_FIXTURE");
  if(capture){FILE *f=fopen(capture,"wbx");ASSERT_NOT_NULL(f);ASSERT_EQUAL(fwrite(rom_last_xml,1,rom_last_size,f),rom_last_size);ASSERT_EQUAL(fclose(f),0);}
  ASSERT_TRUE(rom_draft_qa_reopen(share,profile,name,LEDGER_BOOK_OPEN));
  ASSERT_EQUAL(rom_rows(rom_book.ib,TABLE_DOCUMENTS),docs+1);ASSERT_EQUAL(rom_rows(rom_book.ib,TABLE_DOC_LINES),lines+2);
  ASSERT_TRUE(send_db_message(rom_book.ib,dbDelete,TABLE_DOC_LINES,(void*)(intptr_t)last));
  d=(void*)send_db_message(rom_book.ib,dbFind,TABLE_DOCUMENTS,(void*)(intptr_t)draft);ASSERT(d&&d->total_minor==(german?2685:2707),"native line removal recomputes exact total");
  ASSERT_TRUE(send_db_message(rom_book.ib,dbSave,0,NULL));ASSERT_TRUE(rom_draft_qa_reopen(share,profile,name,LEDGER_BOOK_OPEN));
  ASSERT_EQUAL(rom_rows(rom_book.ib,TABLE_DOC_LINES),lines+1);
  d=(void*)send_db_message(rom_book.ib,dbFind,TABLE_DOCUMENTS,(void*)(intptr_t)draft);ASSERT(d&&d->total_minor==(german?2685:2707)&&!d->posted,"fresh cloud reopen exact draft");
  if(!german)ASSERT_FALSE(send_db_message(rom_book.ib,dbDelete,TABLE_DOCUMENTS,(void*)(intptr_t)posted));
  ASSERT_TRUE(send_db_message(rom_book.ib,dbDelete,TABLE_DOCUMENTS,(void*)(intptr_t)draft));
  ASSERT_TRUE(send_db_message(rom_book.ib,dbSave,0,NULL));ASSERT_TRUE(rom_draft_qa_reopen(share,profile,name,LEDGER_BOOK_OPEN));
  ASSERT_EQUAL(rom_rows(rom_book.ib,TABLE_DOCUMENTS),docs);ASSERT_EQUAL(rom_rows(rom_book.ib,TABLE_DOC_LINES),lines);
  ASSERT_EQUAL(rom_rows(rom_book.ib,TABLE_POSTING_REVISIONS),revs);ASSERT_EQUAL(rom_rows(rom_book.ib,TABLE_REVISION_LINES),captured);ASSERT_EQUAL(rom_rows(rom_book.ib,TABLE_ENTRIES),entries);ASSERT_EQUAL(rom_report(rom_book.ib),report);
  d=(void*)send_db_message(rom_book.ib,dbFind,TABLE_DOCUMENTS,(void*)(intptr_t)posted);ASSERT(d&&d->posted,"unrelated actual posted evidence intact");
  int reused=rom_draft_qa_invoice(party,item_id,"2026-04-03",false,false,&last);ASSERT_EQUAL(reused,draft);
  ASSERT_TRUE(send_db_message(rom_book.ib,dbSave,0,NULL));ASSERT_TRUE(rom_draft_qa_reopen(share,profile,name,LEDGER_BOOK_OPEN));
  d=(void*)send_db_message(rom_book.ib,dbFind,TABLE_DOCUMENTS,(void*)(intptr_t)reused);ASSERT(d&&!d->posted&&!strcmp(d->date,"2026-04-03"),"deleted never-posted identity may be reused only at later revision");
  database_discard_on_destroy(rom_book.ib);destroy_database(rom_book.ib);ledger_cloud_native_close();
  free(rom_last_xml);rom_last_xml=NULL;ledger_script_close();destroy_database(rom_book.cfg);g_ledger=NULL;
  PASS();
}

static void romashka_mock_test(void) {
  TEST("Romashka native provider, changed save, failed publish, stale and lost acknowledgement");
  DB_CLASS(db_schema_xml);DB_CLASS(ledger_ib);
  const char *profile=rom_de_fixture?"de-2026":"ru-2026";
  g_ledger=&rom_book;snprintf(rom_book.configuration,sizeof(rom_book.configuration),"%s",profile);
  snprintf(rom_book.config_dir,sizeof(rom_book.config_dir),"apps/ledger/share/configurations/%s",profile);
  char cfg_path[512];snprintf(cfg_path,sizeof(cfg_path),"%s/configuration.lua",rom_book.config_dir);
  rom_book.cfg=ledger_open_configuration("cfg",cfg_path);
  rom_book.ib=create_database_with_schema("ib","ledger_ib",rom_schema(),"");
  ASSERT(rom_book.cfg&&rom_book.ib,"open native configuration and current v11 provider schema");
  register_database("cfg",rom_book.cfg);register_database("ib",rom_book.ib);
  size_t seed_size=0;char *seed=rom_seed(&seed_size);ASSERT_NOT_NULL(seed);
  rom_mock=luaL_newstate();ASSERT_NOT_NULL(rom_mock);luaL_openlibs(rom_mock);
  lua_newtable(rom_mock);const luaL_Reg regs[]={{"sha",aw_sha},{"id",aw_id},{"xmlParse",aw_parse_xml},{"xmlMake",aw_make_xml},{NULL,NULL}};
  luaL_setfuncs(rom_mock,regs,0);lua_setglobal(rom_mock,"transport");
  ASSERT(luaL_dofile(rom_mock,"share/lua/orion/json.lua")==LUA_OK,"load shipping JSON");lua_setglobal(rom_mock,"json");
  if(rom_client_path){lua_pushstring(rom_mock,rom_client_path);lua_setglobal(rom_mock,"rom_client_path");}
  const char *mock=rom_wrapper_client?"apps/ledger/tests/appwrite_romashka_wrapper.lua":rom_fixture_mode?"apps/ledger/tests/appwrite_romashka_fixture.lua":"apps/ledger/tests/appwrite_romashka_rpc.lua";
  ASSERT(luaL_dofile(rom_mock,mock)==LUA_OK,"load offline mock");lua_pop(rom_mock,1);
  if(rom_fixture_mode){
    // The checked-in demo is authored synthetic input, not a cloud book or an
    // old-provider migration. Build fresh current-schema XML before opening.
    ASSERT_TRUE(rom_call("rom_fixture_authored_seed",seed,1));
    size_t n=0;const char *fresh=lua_tolstring(rom_mock,-1,&n);ASSERT(fresh&&n,"current v11 authored fixture");
    char *copy=malloc(n+1);ASSERT_NOT_NULL(copy);memcpy(copy,fresh,n);copy[n]=0;lua_pop(rom_mock,1);free(seed);seed=copy;seed_size=n;
  }
  if(rom_wrapper_client){
    char error[256]="",owner[128]="";const char *disabled=getenv("LEDGER_ROMASHKA_TEST_DISABLED_SHARE");ASSERT_NOT_NULL(disabled);
    ASSERT_FALSE(ledger_cloud_native_auth(disabled,"native@example.invalid","qa-only-password",false,error,sizeof(error)));
    ASSERT_FALSE(ledger_cloud_native_active());ASSERT_FALSE(ledger_cloud_native_owner(owner,sizeof(owner)));
    ASSERT_EQUAL(rom_counter("rom_mock_http_total"),0);
    ASSERT_FALSE(ledger_cloud_native_auth(rom_client_path,"native@example.invalid","qa-invalid",false,error,sizeof(error)));
    ASSERT_FALSE(ledger_cloud_native_active());ASSERT_FALSE(ledger_cloud_native_owner(owner,sizeof(owner)));
    ASSERT_TRUE(ledger_cloud_native_auth(rom_client_path,"native@example.invalid","qa-only-password",false,error,sizeof(error)));
    ASSERT_TRUE(ledger_cloud_native_active());ledger_cloud_native_close();ASSERT_FALSE(ledger_cloud_native_active());
    ASSERT_EQUAL(rom_counter("rom_mock_revisions"),0);
    ASSERT_TRUE(ledger_cloud_native_auth(rom_client_path,"signup-native@example.invalid","qa-only-password",true,error,sizeof(error)));
    ASSERT_TRUE(ledger_cloud_native_owner(owner,sizeof(owner)));ASSERT(!strcmp(owner,"appwrite:native-signup-owner"),"verified signup owner");
    ledger_cloud_native_close();ASSERT_FALSE(ledger_cloud_native_active());ASSERT_EQUAL(rom_counter("rom_mock_revisions"),0);
    ASSERT_TRUE(rom_call("rom_mock_start",NULL,0));
    ASSERT_TRUE(ledger_cloud_native_auth(rom_client_path,"native@example.invalid","qa-only-password",false,error,sizeof(error)));
    ASSERT_TRUE(ledger_cloud_native_owner(owner,sizeof(owner)));ASSERT(!strcmp(owner,"appwrite:native-test-owner"),"verified owner");
    ASSERT_TRUE(ledger_cloud_native_example_available("ru-2026"));ASSERT_FALSE(ledger_cloud_native_example_available("de-2026"));
    void *cloud_xml=NULL;size_t cloud_size=0;
    ASSERT_FALSE(ledger_cloud_native_login(rom_client_path,"ru-2026","Unknown QA book","","",LEDGER_BOOK_OPEN,&cloud_xml,&cloud_size,error,sizeof(error)));
    ASSERT_EQUAL(rom_counter("rom_mock_revisions"),0);ASSERT_TRUE(ledger_cloud_native_active());ASSERT(!cloud_xml&&!cloud_size,"missing cloud book has no writable substitute");
    ASSERT_TRUE(ledger_cloud_native_login(rom_client_path,"ru-2026","Romashka native fixture","","",LEDGER_BOOK_EXAMPLE,&cloud_xml,&cloud_size,error,sizeof(error)));
    free(seed);seed=cloud_xml;seed_size=cloud_size;ASSERT_NOT_NULL(seed);
  } else {ASSERT_TRUE(rom_call("rom_mock_start",NULL,0));}
  ASSERT_TRUE(db_schema_xml_open_provider(rom_book.ib,seed,seed_size,rom_write,NULL));free(seed);
  ASSERT(!rom_book.ib->source_path[0],"cloud-backed native book has no local writable duplicate");
  ASSERT_TRUE(ledger_script_open(rom_book.config_dir,NULL));ASSERT_TRUE(ledger_apply_extensions(rom_book.ib,rom_book.cfg));
  rom_book.ib->dirty=true;
  if(rom_fixture_mode) {ASSERT_TRUE(ledger_repost_all(rom_book.ib,rom_book.cfg));}
  ASSERT_TRUE(send_db_message(rom_book.ib,dbSave,0,NULL));
  ASSERT_TRUE(rom_call("rom_mock_summary","native canonical initial",0));
  ASSERT_EQUAL(rom_counter("rom_mock_revisions"),1);
  ASSERT_NOT_NULL(rom_last_xml);
  if(rom_fixture_mode) {ASSERT(rom_last_size>seed_size,"actual native posting snapshots retained");}
  ASSERT(strstr(rom_last_xml,"orion-version=\"11\""),"only current v11 native snapshots");
  ASSERT_TRUE(rom_call("rom_mock_digest",rom_last_xml,0));
  int entries=rom_rows(rom_book.ib,TABLE_ENTRIES);long long total=rom_report(rom_book.ib);
  if(rom_de_fixture){
    printf("native reviewed DE fixture: %d documents, %d entries, debit=credit=%lld minor units\n",rom_rows(rom_book.ib,TABLE_DOCUMENTS),entries,total);
    ASSERT_EQUAL(rom_rows(rom_book.ib,TABLE_DOCUMENTS),10);ASSERT_EQUAL(entries,48);ASSERT_EQUAL(total,7320849LL);
    ASSERT_EQUAL(rom_rows(rom_book.ib,TABLE_ISSUED_ORIGINALS),0);ASSERT_EQUAL(rom_rows(rom_book.ib,TABLE_SUPPLIER_ORIGINALS),0);
    const db_counterparty_t *party=(void*)send_db_message(rom_book.ib,dbFind,TABLE_COUNTERPARTIES,(void*)(intptr_t)1);ASSERT_NOT_NULL(party);
    ASSERT_TRUE(rom_check_open(10,entries,total,party->name));ASSERT_TRUE(rom_call("rom_mock_compare",rom_last_xml,0));
    free(rom_last_xml);rom_last_xml=NULL;lua_close(rom_mock);ledger_script_close();database_discard_on_destroy(rom_book.ib);destroy_database(rom_book.ib);destroy_database(rom_book.cfg);g_ledger=NULL;
    PASS();return;
  }
  ASSERT_EQUAL(rom_rows(rom_book.ib,TABLE_DOCUMENTS),16);ASSERT_EQUAL(entries,58);ASSERT_EQUAL(total,703666400LL);
  const db_counterparty_t *party=(void *)send_db_message(rom_book.ib,dbFind,TABLE_COUNTERPARTIES,(void *)(intptr_t)1);ASSERT_NOT_NULL(party);
  char original[sizeof(party->name)];snprintf(original,sizeof(original),"%s",party->name);
  ASSERT_TRUE(rom_check_open(16,entries,total,original));ASSERT_TRUE(rom_call("rom_mock_compare",rom_last_xml,0));
  if(rom_fixture_mode){
    // Independent current-schema accounting oracle. No local book, old
    // provider, network or simulated offline storage is required.
    ASSERT_TRUE(rom_name(rom_book.ib,"QA Romashka lost acknowledgement"));
    int id=0;ASSERT_TRUE(rom_append_invoice(&id,true));ASSERT_EQUAL(id,17);
    ASSERT_EQUAL(rom_rows(rom_book.ib,TABLE_DOCUMENTS),17);ASSERT_EQUAL(rom_rows(rom_book.ib,TABLE_ENTRIES),60);
    ASSERT_EQUAL(rom_report(rom_book.ib),703739600LL);
    ASSERT_TRUE(send_db_message(rom_book.ib,dbSave,0,NULL));ASSERT_TRUE(rom_call("rom_mock_digest",rom_last_xml,0));
    ASSERT_TRUE(rom_check_open(17,60,703739600LL,"QA Romashka lost acknowledgement"));
    ASSERT_TRUE(rom_call("rom_mock_compare",rom_last_xml,0));
    printf("native fresh v11 Romashka fixture: 16 documents, 58 entries, debit=credit=703666400; purchase 17/60/703739600 minor units\n");
    free(rom_last_xml);rom_last_xml=NULL;lua_close(rom_mock);ledger_script_close();database_discard_on_destroy(rom_book.ib);destroy_database(rom_book.ib);destroy_database(rom_book.cfg);g_ledger=NULL;
    PASS();return;
  }
  ASSERT_TRUE(rom_call("rom_mock_capture_stale",NULL,0));
  ASSERT_TRUE(rom_name(rom_book.ib,"QA Romashka ordinary edit"));
  ASSERT_TRUE(rom_call("rom_mock_reset",NULL,0));
  ASSERT_TRUE(send_db_message(rom_book.ib,dbSave,0,NULL));
  ASSERT_TRUE(rom_call("rom_mock_summary","native changed-row save",0));
  ASSERT_EQUAL(rom_counter("rom_mock_revisions"),2);
  ASSERT_TRUE(rom_check_open(16,entries,total,"QA Romashka ordinary edit"));
  ASSERT_TRUE(rom_call("rom_mock_compare",rom_last_xml,0));
  ASSERT_TRUE(rom_name(rom_book.ib,"QA Romashka changed supplier"));
  ASSERT_TRUE(rom_call("rom_mock_reset",NULL,0));ASSERT_TRUE(rom_call("rom_mock_fault","publish-failure",0));
  ASSERT_FALSE(send_db_message(rom_book.ib,dbSave,0,NULL));ASSERT_TRUE(send_db_message(rom_book.ib,dbGetDirty,0,NULL));
  ASSERT_TRUE(rom_check_open(16,entries,total,"QA Romashka ordinary edit"));ASSERT_TRUE(rom_call("rom_mock_compare",rom_last_xml,0));
  ASSERT_EQUAL(rom_counter("rom_mock_revisions"),2);
  ASSERT_TRUE(rom_call("rom_mock_fault",NULL,0));ASSERT_TRUE(rom_call("rom_mock_reset",NULL,0));
  ASSERT_TRUE(send_db_message(rom_book.ib,dbSave,0,NULL));ASSERT_TRUE(rom_call("rom_mock_summary","native changed-row retry",0));
  ASSERT_EQUAL(rom_counter("rom_mock_revisions"),3);ASSERT_TRUE(rom_check_open(16,entries,total,"QA Romashka changed supplier"));
  ASSERT_TRUE(rom_call("rom_mock_compare",rom_last_xml,0));
  ASSERT_TRUE(rom_call("rom_mock_stale",rom_last_xml,0));
  ASSERT_TRUE(rom_name(rom_book.ib,"QA Romashka lost acknowledgement"));
  ASSERT_TRUE(rom_call("rom_mock_fault","lost-publish",0));ASSERT_FALSE(send_db_message(rom_book.ib,dbSave,0,NULL));
  ASSERT_EQUAL(rom_counter("rom_mock_revisions"),4);ASSERT_TRUE(rom_check_open(16,entries,total,"QA Romashka lost acknowledgement"));
  ASSERT_TRUE(rom_call("rom_mock_reset",NULL,0));ASSERT_TRUE(send_db_message(rom_book.ib,dbSave,0,NULL));
  ASSERT_EQUAL(rom_counter("rom_mock_posts"),0);ASSERT_EQUAL(rom_counter("rom_mock_revisions"),4);
  ASSERT_TRUE(rom_call("rom_mock_summary","native lost-ack retry",0));
  ASSERT_TRUE(rom_call("rom_mock_compare",rom_last_xml,0));
  rom_book.ib->dirty=true;ASSERT_TRUE(rom_call("rom_mock_reset",NULL,0));ASSERT_TRUE(send_db_message(rom_book.ib,dbSave,0,NULL));
  ASSERT_EQUAL(rom_counter("rom_mock_posts"),0);ASSERT_EQUAL(rom_counter("rom_mock_revisions"),4);
  ASSERT_TRUE(rom_call("rom_mock_summary","native no-op save",0));
  int appended_id=0;ASSERT_TRUE(rom_append_invoice(&appended_id,!rom_draft_client));ASSERT_TRUE(appended_id>16);
  if(rom_draft_client){
    ASSERT_TRUE(rom_call("rom_mock_reset",NULL,0));ASSERT_TRUE(send_db_message(rom_book.ib,dbSave,0,NULL));
    ASSERT_TRUE(rom_call("rom_mock_summary","native draft save",0));
    ASSERT_EQUAL(rom_counter("rom_mock_revisions"),5);
    ASSERT_TRUE(rom_check_open(17,entries,total,"QA Romashka lost acknowledgement"));
    ASSERT_TRUE(rom_call("rom_mock_compare",rom_last_xml,0));
    ASSERT_TRUE(rom_reopen_for_write());
    const db_document_t *draft=(void *)send_db_message(rom_book.ib,dbFind,TABLE_DOCUMENTS,(void *)(intptr_t)appended_id);
    ASSERT(draft&&!draft->posted&&draft->exact_money,"fresh native draft was not posted prematurely");
    ASSERT_TRUE(ledger_post(rom_book.ib,rom_book.cfg,appended_id));
  }
  ASSERT_EQUAL(rom_rows(rom_book.ib,TABLE_DOCUMENTS),17);
  int appended_entries=rom_rows(rom_book.ib,TABLE_ENTRIES);
  long long appended_total=rom_report(rom_book.ib);
  ASSERT_EQUAL(appended_entries,60);ASSERT_EQUAL(appended_total,703739600LL);
  ASSERT_EQUAL(appended_total-total,73200LL);
  ASSERT_TRUE(rom_call("rom_mock_reset",NULL,0));ASSERT_TRUE(send_db_message(rom_book.ib,dbSave,0,NULL));
  ASSERT_TRUE(rom_call("rom_mock_summary","native invoice append",0));
  ASSERT_EQUAL(rom_counter("rom_mock_revisions"),rom_draft_client?6:5);
  ASSERT_TRUE(rom_check_open(17,appended_entries,appended_total,"QA Romashka lost acknowledgement"));
  ASSERT_TRUE(rom_call("rom_mock_compare",rom_last_xml,0));ASSERT_TRUE(rom_call("rom_mock_digest",rom_last_xml,0));
  printf("native appended invoice: ID=%d documents=17 entries=%d debit=credit=%lld minor units; gross=73200 minor\n",appended_id,appended_entries,appended_total);
  if(rom_paged_client){
    ASSERT_TRUE(rom_call("rom_mock_torn",NULL,0));
    ASSERT_EQUAL(rom_counter("rom_mock_revisions"),rom_draft_client?7:6);
    ASSERT_TRUE(rom_check_open(17,appended_entries,appended_total,"QA Romashka torn read winner"));
  }
  printf("native Romashka: 16 documents, %d entries, debit=credit=%lld minor units\n",entries,total);
  if(rom_wrapper_client){ledger_cloud_native_close();ASSERT_FALSE(ledger_cloud_native_active());
    ASSERT_TRUE(rom_call("rom_mock_shutdown",NULL,0));}
  free(rom_last_xml);rom_last_xml=NULL;lua_close(rom_mock);ledger_script_close();database_discard_on_destroy(rom_book.ib);destroy_database(rom_book.ib);destroy_database(rom_book.cfg);g_ledger=NULL;
  PASS();
}
#endif
int main(int argc,char **argv) {
#ifdef LEDGER_NATIVE_APPWRITE
  if(argc==5&&!strcmp(argv[1],"--wrapper-account-export")){
    char error[512]="";bool guest=!strcmp(argv[4],"guest");
    bool auth=guest?ledger_cloud_native_guest_auth(argv[2],"ru-2026",error,sizeof(error)):
      ledger_cloud_native_auth(argv[2],"native@example.invalid","qa-only-password",false,error,sizeof(error));
    if(!auth){fprintf(stderr,"[account export auth] %s\n",error);return 3;}
    port_result_t result=ledger_cloud_native_export_account(argv[3],error,sizeof(error));ledger_cloud_native_close();
    if(result!=PORT_COMPLETE)fprintf(stderr,"[account export] %s\n",error);
    return result==PORT_COMPLETE?0:result==PORT_PUBLISH_UNCONFIRMED?4:3;
  }
#endif
  TEST_START("Ledger native Romashka cloud save");
#ifdef LEDGER_NATIVE_APPWRITE
  if(argc==3&&(!strcmp(argv[1],"--wrapper-demo-client")||!strcmp(argv[1],"--wrapper-de-demo-client"))){
    rom_wrapper_client=true;rom_demo_current_test(argv[2],!strcmp(argv[1],"--wrapper-de-demo-client"));
  } else if(argc==3&&(!strcmp(argv[1],"--wrapper-draft-delete-client")||!strcmp(argv[1],"--wrapper-de-draft-delete-client"))){
    rom_wrapper_client=true;rom_draft_current_test(argv[2],!strcmp(argv[1],"--wrapper-de-draft-delete-client"));
  } else if(argc==3&&!strcmp(argv[1],"--wrapper-empty-client")){
    rom_wrapper_client=true;rom_empty_current_test(argv[2]);
  } else {
  if(argc==3&&(!strcmp(argv[1],"--normalized-client")||!strcmp(argv[1],"--normalized-paged-client")||!strcmp(argv[1],"--normalized-draft-client")||!strcmp(argv[1],"--normalized-paged-draft-client")||!strcmp(argv[1],"--wrapper-client")||!strcmp(argv[1],"--wrapper-draft-client"))){
    rom_client_path=argv[2];rom_paged_client=!strcmp(argv[1],"--normalized-paged-client")||!strcmp(argv[1],"--normalized-paged-draft-client");
    rom_wrapper_client=!strcmp(argv[1],"--wrapper-client")||!strcmp(argv[1],"--wrapper-draft-client");
    rom_draft_client=!strcmp(argv[1],"--normalized-draft-client")||!strcmp(argv[1],"--normalized-paged-draft-client")||!strcmp(argv[1],"--wrapper-draft-client");
  }
  else if(argc==1||(argc==2&&(!strcmp(argv[1],"--materialize-reviewed-fixture")||!strcmp(argv[1],"--materialize-de-demo")))){rom_fixture_mode=true;rom_de_fixture=argc==2&&!strcmp(argv[1],"--materialize-de-demo");}
  else return 2;
  romashka_mock_test();
  }
#else
  TEST("native cloud bridge");SKIP("not built on this platform");
#endif
  TEST_END();
}
