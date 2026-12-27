#define LEDGER_TRUSTED_INTENT_PROTOTYPE 1
#define main uncalled_native_cli_main
#include "tools/ledger-run.c"
#undef main
#include "headless_resources.h"
#define BOOK_CAP (128*1024)
static unsigned char inbook[BOOK_CAP],outbook[BOOK_CAP];static size_t outsize;static unsigned save_calls;static char errbuf[256];
static bool collect_result(void *ctx,const void *bytes,size_t n){(void)ctx;if(!n||n>sizeof(outbook))return false;memcpy(outbook,bytes,n);outsize=n;save_calls++;return true;}
void *input_ptr(void){return inbook;}void *output_ptr(void){return outbook;}void *error_ptr(void){return errbuf;}
int intent_run(int count,int op,int doc,int form,int64_t utc,int64_t seed){
 outsize=0;save_calls=0;errbuf[0]=0;if(count<=0||count>sizeof(inbook)||doc<=0||op<1||op>3)return -1;
 headless_utc=utc;headless_seed=(uint64_t)seed;
 ledger_t state={0};g_ledger=&state;snprintf(state.configuration,sizeof(state.configuration),"nz-2026");snprintf(state.config_dir,sizeof(state.config_dir),"/ledger/share/configurations/nz-2026");snprintf(state.archive_actor,sizeof(state.archive_actor),"appwrite:synthetic-a");state.trusted_transient_intent=true;
 DB_CLASS(db_schema_xml);DB_CLASS(ledger_ib);
 state.cfg=ledger_open_configuration("cfg","/ledger/share/configurations/nz-2026/configuration.lua");if(!state.cfg)return -2;
 state.ib=create_database_with_schema("ib","ledger_ib",ledger_cloud_book_schema(),"");if(!state.ib){destroy_database(state.cfg);return -3;}
 if(!db_schema_xml_open_provider(state.ib,inbook,count,collect_result,NULL)||!ledger_supplier_profile_ok(state.ib,"nz-2026")||!ledger_originals_validate(state.ib)){database_discard_on_destroy(state.ib);destroy_database(state.ib);destroy_database(state.cfg);return -4;}
 register_database("cfg",state.cfg);register_database("ib",state.ib);
 bool ok=ledger_script_open(state.config_dir,NULL);
 if(!ok){snprintf(errbuf,sizeof(errbuf),"Pinned Lua policy could not initialize");}
 if(ok){db_issued_original_t evidence;if(op==1){ledger_recalc_document(state.ib,state.cfg,doc);ok=ledger_post(state.ib,state.cfg,doc);}else if(op==2){ok=ledger_original_issue(doc,form,&evidence,errbuf,sizeof(errbuf));}else{ok=issue_full_supply_correction(&nz_correction,doc,"2027-01-18","Synthetic documented full cancellation",&evidence,errbuf,sizeof(errbuf),true);}}
 if(ok&&state.ib->dirty)ok=send_db_message(state.ib,dbSave,0,NULL)!=0;
 if(ok&&outsize==0){state.ib->dirty=true;ok=send_db_message(state.ib,dbSave,0,NULL)!=0;}
 state.ib->dirty=false;state.cfg->dirty=false;ledger_script_close();unregister_database("ib");unregister_database("cfg");destroy_database(state.ib);destroy_database(state.cfg);g_ledger=NULL;
 return ok&&outsize>0?(int)outsize:-5;
}
