// Headless workload materialization and persistence/report benchmark.
#include "apps/ledger/ledger.h"
#include "apps/ledger/tests/fixtures/issued_original_fixture.h"
#include <platform/platform.h>
#include <math.h>
#include <time.h>
#include <libxml/tree.h>
#include <libxml/parser.h>

ledger_t *g_ledger;
#include "apps/ledger/config_data.c"
#include "apps/ledger/ledger_ib.c"
#include "apps/ledger/inventory.c"
#include "apps/ledger/ledger_script.c"
#include "apps/ledger/posting.c"
#include "apps/ledger/management_report.c"
#include "apps/ledger/print.c"
#include "apps/ledger/payload.c"
#include "apps/ledger/issued_original.c"
#include "apps/ledger/supplier_original.c"
#include "apps/ledger/bank_statement.c"
#include "apps/ledger/home.c"
#include "apps/ledger/account_archive_writer.c"
#include "apps/ledger/cloud_native.c"
#include "apps/ledger/storage_progress.c"
#include "apps/ledger/account_data_ui.c"
#include "apps/ledger/cloud_store.c"
#include "apps/ledger/import_1c.c"
#include "apps/ledger/import_stage.c"
#include "apps/ledger/import_publish.c"
#define LEDGER_FIXTURE_1C_TLS
#include "apps/ledger/one_c_odata.c"
#undef LEDGER_FIXTURE_1C_TLS

#define CHECK(x) do { if (!(x)) { fprintf(stderr, "fixture check failed: %s:%d: %s\n", __FILE__, __LINE__, #x); exit(1); } } while (0)
static double elapsed(clock_t start) { return (double)(clock() - start) / CLOCKS_PER_SEC; }
static int rows(database_t *db, int table) {
  result_node_t *list = (void *)send_db_message(db, dbFetch, MAKEDWORD(table, 0), NULL);
  int n = count_result_list(list);
  free_result_list(list);
  return n;
}
static void reports(void) {
  ledger_build_reports(g_ledger->ib, g_ledger->cfg);
  double debit = 0, credit = 0, opening = 0, closing = 0;
  result_node_t *list = (void *)send_db_message(g_ledger->ib, dbFetch, MAKEDWORD(TABLE_BALANCES, 0), NULL);
  for (result_node_t *n = list; n; n = n->next) {
    db_balance_t *b = *(db_balance_t **)n->data;
    if (b->subaccount) continue;
    debit += b->debit_turnover; credit += b->credit_turnover;
    opening += b->opening_dr - b->opening_cr;
    closing += b->balance_dr - b->balance_cr;
  }
  free_result_list(list);
  CHECK(debit > 0 && fabs(debit - credit) < .005);
  CHECK(fabs(opening) < .005 && fabs(closing) < .005);
  CHECK(rows(g_ledger->ib, TABLE_VAT_BOOK) > 0);
  CHECK(rows(g_ledger->ib, TABLE_VAT_SUMMARY) > 0);
  CHECK(rows(g_ledger->ib, TABLE_JOURNAL_ROWS) > 0 && rows(g_ledger->ib, TABLE_CARD) > 0);
  list = (void *)send_db_message(g_ledger->ib, dbFetch, MAKEDWORD(TABLE_PAYROLL_ROWS, 0), NULL);
  CHECK(count_result_list(list) > 0);
  for (result_node_t *n = list; n; n = n->next) CHECK(fabs((*(db_payroll_row_t **)n->data)->closing) < .005);
  free_result_list(list);
}
// Read-only validation of independently materialized, complete current v11
// native Romashka bytes. No cloud data import, migration or writable fallback.
static bool refused_write(void *unused, const void *data, size_t length) {(void)unused;(void)data;(void)length;return false;}
static bool fixture_write(void *path,const void *bytes,size_t n) {
  FILE *fp=fopen(path,"wb");if(!fp)return false; bool ok=fwrite(bytes,1,n,fp)==n;return !fclose(fp) && ok;
}
static int cloud_readback_v11(const char *path){
  ledger_t state={0};g_ledger=&state;
  snprintf(state.configuration,sizeof(state.configuration),"ru-2026");
  snprintf(state.config_dir,sizeof(state.config_dir),"apps/ledger/share/configurations/ru-2026");
  DB_CLASS(db_schema_xml);DB_CLASS(ledger_ib);
  state.cfg=ledger_open_configuration("cfg","apps/ledger/share/configurations/ru-2026/configuration.lua");
  CHECK(state.cfg);register_database("cfg",state.cfg);CHECK(ledger_script_open(state.config_dir,NULL));
  FILE *f=fopen(path,"rb");CHECK(f&&!fseek(f,0,SEEK_END));long n=ftell(f);CHECK(n>0&&n<2*1024*1024);rewind(f);
  char *bytes=malloc((size_t)n);CHECK(bytes&&fread(bytes,1,(size_t)n,f)==(size_t)n);fclose(f);
  xmlDocPtr xml=xmlReadMemory(bytes,(int)n,NULL,NULL,XML_PARSE_NONET);CHECK(xml&&!xml->intSubset&&!xml->extSubset);
  xmlNodePtr root=xmlDocGetRootElement(xml);CHECK(root&&!xmlStrcmp(root->name,BAD_CAST "ib")&&root->properties&&!root->properties->next);
  xmlChar *version=xmlGetProp(root,BAD_CAST "orion-version");CHECK(version&&!xmlStrcmp(version,BAD_CAST "11"));xmlFree(version);
  const db_schema_def_t *schema=ledger_cloud_book_schema();int expected=0,actual=0;
  for(int i=0;i<schema->table_count;i++)if(!schema->tables[i].transient){
    expected++;int found=0;for(xmlNodePtr node=root->children;node;node=node->next)if(node->type==XML_ELEMENT_NODE&&!xmlStrcmp(node->name,BAD_CAST schema->tables[i].name))found++;
    CHECK(found==1);
  }
  for(xmlNodePtr node=root->children;node;node=node->next)if(node->type==XML_ELEMENT_NODE)actual++;
  CHECK(actual==expected&&expected==41);xmlFreeDoc(xml);
  state.ib=create_database_with_schema("ib","ledger_ib",schema,"");
  CHECK(state.ib&&db_schema_xml_open_provider(state.ib,bytes,(size_t)n,refused_write,NULL));free(bytes);
  CHECK(!state.ib->source_path[0]);register_database("ib",state.ib);CHECK(ledger_originals_validate(state.ib));
  ledger_build_reports(state.ib,state.cfg);
  long long dr=0,cr=0;result_node_t *list=(void*)send_db_message(state.ib,dbFetch,MAKEDWORD(TABLE_BALANCES,0),NULL);
  for(result_node_t *it=list;it;it=it->next){db_balance_t *b=*(db_balance_t**)it->data;if(!b->subaccount){dr+=llround(b->debit_turnover*100);cr+=llround(b->credit_turnover*100);}}
  free_result_list(list);CHECK(dr>0&&dr==cr);
  printf("native v11 Romashka read-only documents=%d entries=%d debit_minor=%lld credit_minor=%lld\n",rows(state.ib,TABLE_DOCUMENTS),rows(state.ib,TABLE_ENTRIES),dr,cr);
  state.ib->dirty=true;CHECK(!send_db_message(state.ib,dbSave,0,NULL)&&state.ib->dirty&&!state.ib->source_path[0]);
  database_discard_on_destroy(state.ib);ledger_script_close();destroy_database(state.ib);destroy_database(state.cfg);return 0;
}
// Only fixed, repository-owned fictional fixtures: no customer-supplied 1C data.
static int check_import_fixture(const char *path){
  static const char *exchange="apps/ledger/tests/enterprisedata_sample.xml";
  static const char *stage="apps/ledger/tests/fixtures/onecd/stage_documents.xml";
  ledger_t state={0};g_ledger=&state;snprintf(state.configuration,sizeof(state.configuration),"ru-2026");
  snprintf(state.share_dir,sizeof(state.share_dir),"apps/ledger/share");
  snprintf(state.config_dir,sizeof(state.config_dir),"apps/ledger/share/configurations/ru-2026");
  DB_CLASS(db_schema_xml);DB_CLASS(ledger_ib);
  state.cfg=ledger_open_configuration("cfg","apps/ledger/share/configurations/ru-2026/configuration.lua");
  CHECK(state.cfg);register_database("cfg",state.cfg);CHECK(ledger_script_open(state.config_dir,NULL));
  // Explicit disposable 1C accounting fixture; never a product local book.
  FILE *f=fopen(path,"wx");CHECK(f);
  CHECK(fputs("<ib orion-version=\"11\"><organizations><row id=\"1\" name=\"My Organization\"/></organizations></ib>",f)>=0 && !fclose(f));
  state.ib=create_database_with_schema("ib","ledger_ib",ledger_cloud_book_schema(),path);CHECK(state.ib);
  register_database("ib",state.ib);CHECK(ledger_apply_extensions(state.ib,state.cfg));
  ledger_build_reports(state.ib,state.cfg);CHECK(send_db_message(state.ib,dbSave,0,NULL));
  ledger_import_t ex;ledger_stage_import_t *st=calloc(1,sizeof(*st));CHECK(st);
  CHECK(ledger_import_publish(state.ib,state.cfg,exchange,&ex,NULL));
  CHECK(ex.entries==6);
  CHECK(ledger_import_publish(state.ib,state.cfg,stage,NULL,st));CHECK(st->entries==5);
  int doc=rows(state.ib,TABLE_DOCUMENTS),entry=rows(state.ib,TABLE_ENTRIES),sources=rows(state.ib,TABLE_IMPORT_SOURCES);
  CHECK(doc>1 && entry>=11 && sources>0);
  CHECK(ledger_import_publish(state.ib,state.cfg,exchange,&ex,NULL));CHECK(ex.entries==0);
  CHECK(ledger_import_publish(state.ib,state.cfg,stage,NULL,st));
  CHECK(rows(state.ib,TABLE_DOCUMENTS)==doc && rows(state.ib,TABLE_ENTRIES)==entry && rows(state.ib,TABLE_IMPORT_SOURCES)==sources);
  CHECK(!ledger_import_publish(state.ib,state.cfg,"apps/ledger/tests/fixtures/unf/invalid-stage.xml",NULL,st));
  CHECK(rows(state.ib,TABLE_DOCUMENTS)==doc && rows(state.ib,TABLE_ENTRIES)==entry && rows(state.ib,TABLE_IMPORT_SOURCES)==sources);
  CHECK(ledger_close_through(state.ib,"1999-12-31") && send_db_message(state.ib,dbSave,0,NULL));
  printf("1C documents=%d entries=%d GUID mappings=%d locked=1999-12-31\n",doc,entry,sources);
  free(st);database_discard_on_destroy(state.ib);ledger_script_close();destroy_database(state.ib);destroy_database(state.cfg);return 0;
}
// Diagnostic for controlled synthetic boundary fixtures. The Python driver
// creates the temporary book and captures the actual posting and print results.
static int year_boundary_probe(const char *config,const char *xml,const char *dir,int original,int candidate,int form,const char *export_copy){
  ledger_t state={0};g_ledger=&state;snprintf(state.configuration,sizeof(state.configuration),"%s",config);
  snprintf(state.config_dir,sizeof(state.config_dir),"apps/ledger/share/configurations/%s",config);
  snprintf(state.share_dir,sizeof(state.share_dir),"apps/ledger/share");snprintf(state.data_dir,sizeof(state.data_dir),"%s",dir);
  DB_CLASS(db_schema_xml);DB_CLASS(ledger_ib);
  char cfg[2048];snprintf(cfg,sizeof(cfg),"%s/configuration.lua",state.config_dir);
  char committed[2048];snprintf(committed,sizeof(committed),"%s/original.xml",dir);
  state.cfg=ledger_open_configuration("cfg",cfg);
  state.ib=create_database_with_schema("ib","ledger_ib",&ledger_ib_schema,committed);
  database_t *proposed=create_database_with_schema_readonly("proposed","db_schema_xml",&ledger_ib_schema,xml);
  CHECK(state.cfg && state.ib && proposed);register_database("cfg",state.cfg);register_database("ib",state.ib);
  CHECK(ledger_script_open(state.config_dir,state.data_dir) && ledger_apply_extensions(state.ib,state.cfg));
  CHECK(ledger_repost_all(state.ib,state.cfg));
  char why[1024];CHECK(ledger_print_form(original,form,why,sizeof(why))==1);
  // Register the proposed catalog additions and draft only AFTER the original
  // entries exist. A failed edit is cancelled just as an operator can cancel it.
  CHECK(send_db_message(state.ib,dbBeginChanges,0,NULL));
  for (int i=0;i<2;i++){
    int t=i==0?TABLE_COUNTERPARTIES:TABLE_ITEMS;
    void *addition=find(proposed,t,1002);
    if(addition)CHECK(send_db_message(state.ib,dbInsert,t,addition));
  }
  const db_document_t *stock_receipt=find(proposed,TABLE_DOCUMENTS,1003);
  if(stock_receipt){
    CHECK(send_db_message(state.ib,dbInsert,TABLE_DOCUMENTS,(void*)stock_receipt));
    const db_doc_line_t *receipt_line=find(proposed,TABLE_DOC_LINES,3000);
    CHECK(receipt_line && send_db_message(state.ib,dbInsert,TABLE_DOC_LINES,(void*)receipt_line));
    CHECK(ledger_post(state.ib,state.cfg,stock_receipt->id));
  }
  const db_period_lock_t *requested_lock=find(proposed,TABLE_PERIOD_LOCKS,1002);
  if(requested_lock)CHECK(ledger_close_through(state.ib,requested_lock->closed_through));
  db_document_t *copy=find(proposed,TABLE_DOCUMENTS,candidate);CHECK(copy && !copy->posted);
  db_document_t *draft=(void*)send_db_message(state.ib,dbInsert,TABLE_DOCUMENTS,copy);
  CHECK(draft && draft->id==candidate);
  result_node_t *lines=fetch(proposed,TABLE_DOC_LINES,"document_id",candidate);
  bool accepted_lines=true;
  for(result_node_t *it=lines;it;it=it->next)if(!send_db_message(state.ib,dbInsert,TABLE_DOC_LINES,*(void**)it->data)){accepted_lines=false;break;}
  free_result_list(lines);char date[16];snprintf(date,sizeof(date),"%s",draft->date);
  if(!accepted_lines){
    CHECK(!export_copy); // a rejected input can never become a recoverable "success"
    CHECK(send_db_message(state.ib,dbRevertChanges,0,NULL) && !find(state.ib,TABLE_DOCUMENTS,candidate));
    result_node_t *residue=fetch(state.ib,TABLE_ENTRIES,"document_id",candidate);
    CHECK(count_result_list(residue)==0);free_result_list(residue);
    CHECK(ledger_print_form(original,form,why,sizeof(why))==1);
    printf("%s %s draft=1 line_refused=1 posted=0 entries=0 exact_entries=0 total_minor=0 selected_form=0 default_outputs=0 required_form=0 printed=0 historical_reprint=1\n",config,date);
    database_discard_on_destroy(state.ib);ledger_script_close();destroy_database(proposed);destroy_database(state.ib);destroy_database(state.cfg);return 0;
  }
  int posted=ledger_post(state.ib,state.cfg,candidate);draft=find(state.ib,TABLE_DOCUMENTS,candidate);
  CHECK(draft && draft->posted==!!posted);
  result_node_t *entries=fetch(state.ib,TABLE_ENTRIES,"document_id",candidate);
  int n=count_result_list(entries);
  int exact_entries=0;int64_t total_minor=0;for(result_node_t *it=entries;it;it=it->next){const db_entry_t *e=*(db_entry_t**)it->data;if(e->exact_money)++exact_entries;total_minor+=e->exact_money?e->amount_minor:(int64_t)llround(e->amount*100.0);}
  free_result_list(entries);CHECK(posted ? n>0 : n==0);
  // Exercise explicit and default routes separately: a rejected legacy form must not
  // become a silent fallback when the new policy chooses a structured original.
  int required=ledger_required_output(draft);
  int selected=ledger_print_form(candidate,form,why,sizeof(why));
  int issued=ledger_print_document(candidate,why,sizeof(why));
  int printed=required>0?issued:selected;
  if(required>0)CHECK(!selected && issued<=1);
  printf("selected_form=%d default_outputs=%d required_form=%d ",selected,issued,required);
  CHECK(send_db_message(state.ib,posted?dbCommitChanges:dbRevertChanges,0,NULL));
  const db_document_t *later=find(proposed,TABLE_DOCUMENTS,1004);
  if(later){
    CHECK(posted && send_db_message(state.ib,dbInsert,TABLE_DOCUMENTS,(void*)later));
    result_node_t *following=fetch(proposed,TABLE_DOC_LINES,"document_id",later->id);
    for(result_node_t *it=following;it;it=it->next)CHECK(send_db_message(state.ib,dbInsert,TABLE_DOC_LINES,*(void**)it->data));
    free_result_list(following);
    CHECK(ledger_post(state.ib,state.cfg,later->id) && ledger_print_form(later->id,form,why,sizeof(why)));
    CHECK(ledger_print_form(candidate,form,why,sizeof(why))==1);
  }
  // Calendar-quarter proof uses genuine report rows, not string inspection of the invoice.
  const db_document_t *gb=find(state.ib,TABLE_DOCUMENTS,candidate);
  if(posted && gb && !strcmp(config,"gb-2026") && !strcmp(gb->supply_kind,"gb_once_sent")){
    const char *from[]={"2027-01-01","2027-04-01","2027-07-01","2027-10-01"};
    const char *to[]={"2027-03-31","2027-06-30","2027-09-30","2027-12-31"};
    int tax_quarter=0,booking_quarter=0;
    for(int q=0;q<4;q++){
      db_report_setting_t *settings=ledger_report_settings(state.ib,state.cfg);CHECK(settings);
      snprintf(settings->date_from,sizeof(settings->date_from),"%s",from[q]);
      snprintf(settings->date_to,sizeof(settings->date_to),"%s",to[q]);
      ledger_build_reports(state.ib,state.cfg);
      result_node_t *vat=fetch(state.ib,TABLE_VAT_BOOK,"document_id",candidate);
      if(vat){const db_vat_book_t *v=*(db_vat_book_t**)vat->data;
        CHECK(!vat->next && !tax_quarter && v->book==1 && !strcmp(v->date,gb->tax_date));
        CHECK(llround(v->vat*100)==gb->vat_minor && llround(v->amount*100)==gb->amount_minor);tax_quarter=q+1;}
      free_result_list(vat);result_node_t *journal=fetch(state.ib,TABLE_JOURNAL_ROWS,"document_id",candidate);
      if(journal){CHECK(!booking_quarter && count_result_list(journal)==2);booking_quarter=q+1;}
      free_result_list(journal);
    }
    CHECK(tax_quarter>0 && booking_quarter>0);
    printf("vat_quarter=%d journal_quarter=%d ",tax_quarter,booking_quarter);
    // Later closure must not make an already-posted full invoice unprintable.
    CHECK(ledger_close_through(state.ib,gb->date) && ledger_print_form(candidate,form,why,sizeof(why))==1);
  }
  int after=ledger_print_form(original,form,why,sizeof(why));CHECK(after==1);
  printf("%s %s draft=1 posted=%d entries=%d exact_entries=%d total_minor=%lld printed=%d historical_reprint=%d\n",config,date,posted,n,exact_entries,(long long)total_minor,printed,after);
  if(export_copy){CHECK(posted && db_schema_xml_export_copy(state.ib,export_copy));}
  database_discard_on_destroy(state.ib);ledger_script_close();destroy_database(proposed);destroy_database(state.ib);destroy_database(state.cfg);return 0;
}
// A fresh process opens the explicit synthetic offline copy and reprints the
// existing posted document. It never reposts, inserts a row or changes a book.
static int verify_country_fixture(const char *config,const char *xml,const char *output,const char *expected_date,const char *expected_number,const char *service_side){
  CHECK(!strcmp(config,"gb-2026") || !strcmp(config,"ie-2026") || !strcmp(config,"nz-2026") || !strcmp(config,"mt-2026") || !strcmp(config,"de-2026"));
  ledger_t state={0};g_ledger=&state;snprintf(state.configuration,sizeof(state.configuration),"%s",config);
  snprintf(state.config_dir,sizeof(state.config_dir),"apps/ledger/share/configurations/%s",config);
  snprintf(state.share_dir,sizeof(state.share_dir),"apps/ledger/share");snprintf(state.data_dir,sizeof(state.data_dir),"%s",output);
  DB_CLASS(db_schema_xml);DB_CLASS(ledger_ib);
  char cfg[2048];snprintf(cfg,sizeof(cfg),"%s/configuration.lua",state.config_dir);
  state.cfg=ledger_open_configuration("cfg",cfg);state.ib=create_database_with_schema_readonly("ib","ledger_ib",&ledger_ib_schema,xml);
  CHECK(state.cfg && state.ib);register_database("cfg",state.cfg);register_database("ib",state.ib);
  CHECK(ledger_script_open(state.config_dir,state.data_dir) && ledger_apply_extensions(state.ib,state.cfg));
  const db_document_t *doc=find(state.ib,TABLE_DOCUMENTS,1001);CHECK(doc && doc->posted && !strcmp(doc->date,expected_date) && !strcmp(doc->number,expected_number));
  bool purchase=service_side && !strcmp(service_side,"purchase");
  if(service_side) {
    CHECK(purchase || !strcmp(service_side,"sale"));
    CHECK(doc->doc_type_id==(purchase?(!strcmp(config,"de-2026")?16:1):2));
  }
  if(!purchase && !strcmp(config,"de-2026"))CHECK(doc->doc_type_id==2 && ledger_required_output(doc)==9);
  int64_t minor=0;result_node_t *list=fetch(state.ib,TABLE_ENTRIES,"document_id",1001);
  int n=count_result_list(list);CHECK(n==2);
  for(result_node_t *it=list;it;it=it->next){const db_entry_t *e=*(db_entry_t**)it->data;
    CHECK(e->exact_money && e->amount_minor>0);minor+=e->amount_minor;}
  free_result_list(list);
  char why[512];
  if(service_side) {
    CHECK(ledger_report_session_start(state.ib,state.cfg));
    db_report_setting_t range=state.report_session;
    snprintf(range.date_from,sizeof(range.date_from),"%s",doc->date);
    snprintf(range.date_to,sizeof(range.date_to),"%s",doc->date);
    CHECK(ledger_report_session_set(&range));
    const char *reports[]={"exact_balances","exact_journal"};
    for(size_t i=0;i<ARRAY_LEN(reports);i++){
      result_node_t *forms=fetch(state.cfg,TABLE_PRINT_FORMS,NULL,0);
      const db_print_form_t *form=NULL;
      EACH_RECORD(db_print_form_t,candidate,forms) if(!strcmp(candidate->report,reports[i])){
        CHECK(!form);
        form=candidate;
      }
      CHECK(ledger_management_report_form(state.cfg,form));
      char path[LEDGER_PATH_MAX];
      CHECK(snprintf(path,sizeof(path),"%s/%s.html",output,reports[i])<(int)sizeof(path));
      if(!ledger_preview_report_to(form->id,path,why,sizeof(why))){
        fprintf(stderr,"%s: %s\n",reports[i],why);
        return 1;
      }
      free_result_list(forms);
    }
    CHECK(!state.ib->dirty);
  }
  if(!purchase)CHECK(ledger_print_document(1001,why,sizeof(why))==1);
  printf("%s reopened posted=1 entries=%d total_minor=%lld\n",config,n,(long long)minor);
  database_discard_on_destroy(state.ib);ledger_script_close();destroy_database(state.ib);destroy_database(state.cfg);return 0;
}
// Populate a disposable local book with a real exact posting for the native
// interaction test; never invent "posted" or revision records in fixture XML.
static int prepare_original_ui(const char *directory) {
  ledger_t state={0};g_ledger=&state;
  snprintf(state.configuration,sizeof(state.configuration),"de-2026");
  snprintf(state.config_dir,sizeof(state.config_dir),"apps/ledger/share/configurations/de-2026");
  char cfg[LEDGER_PATH_MAX*2],seed[LEDGER_PATH_MAX*2],book[LEDGER_PATH_MAX*2];
  snprintf(cfg,sizeof(cfg),"%s/configuration.lua",state.config_dir);
  snprintf(seed,sizeof(seed),"%s/demo.xml",state.config_dir);
  CHECK(snprintf(book,sizeof(book),"%s/infobase.xml",directory)<(int)sizeof(book));
  CHECK(!axPathExists(book));
  DB_CLASS(db_schema_xml);DB_CLASS(ledger_ib);
  state.cfg=ledger_open_configuration("cfg",cfg);state.ib=create_database_with_schema_readonly("ib","ledger_ib",&ledger_ib_schema,seed);
  CHECK(state.cfg&&state.ib&&db_schema_xml_seed_to(state.ib,book));
  register_database("cfg",state.cfg);register_database("ib",state.ib);
  CHECK(ledger_script_open(state.config_dir,NULL)&&ledger_repost_all(state.ib,state.cfg));
  const db_document_t *source=(const void*)send_db_message(state.ib,dbFind,TABLE_DOCUMENTS,(void*)(intptr_t)4);
  CHECK(source);
  int id=post_original_fixture(&state,source,"2026-03-31","2026-04-01","QA-ORIGINAL-01");
  CHECK(id>0&&ledger_post(state.ib,state.cfg,id));
  CHECK(send_db_message(state.ib,dbSave,0,NULL));
  CHECK(ledger_original_find(state.ib,id,NULL)==0);
  fprintf(stdout,"Native posted QA document %d: QA-ORIGINAL-01\n",id);
  ledger_script_close();database_discard_on_destroy(state.ib);destroy_database(state.ib);destroy_database(state.cfg);return 0;
}


int main(int argc, char **argv) {
  if(argc==3&&!strcmp(argv[1],"--prepare-original-ui"))return prepare_original_ui(argv[2]);
  if((argc==8 || argc==9) && !strcmp(argv[1],"--year-boundary")) return year_boundary_probe(argv[2],argv[3],argv[4],atoi(argv[5]),atoi(argv[6]),atoi(argv[7]),argc==9?argv[8]:NULL);
  if((argc>=5 && argc<=7) && !strcmp(argv[1],"--verify-country-fixture"))return verify_country_fixture(argv[2],argv[3],argv[4],argc>=6?argv[5]:"2027-01-01",argc==7?argv[6]:"SAL-0002",NULL);
  if(argc==8&&!strcmp(argv[1],"--verify-service-fixture"))return verify_country_fixture(argv[2],argv[3],argv[4],argv[5],argv[6],argv[7]);
#ifdef LEDGER_NATIVE_APPWRITE
  if(argc==5 && !strcmp(argv[1],"--1c-qa-loopback")){
    CHECK(!strncmp(argv[2],"https://localhost:",18));
    char *stage=NULL,error[256];size_t n=0;int count=0;
    CHECK(!ledger_odata_catalogs("apps/ledger/share",argv[2],"test-only","fixture-only",&stage,&n,&count,error,sizeof(error)) && !stage);
    oc_fixture_ca=argv[3];
    CHECK(ledger_odata_catalogs("apps/ledger/share",argv[2],"test-only","fixture-only",&stage,&n,&count,error,sizeof(error)) && count==3);
    oc_fixture_ca=NULL;CHECK(fixture_write(argv[4],stage,n));free(stage);return 0;
  }
#endif
  if(argc==3 && !strcmp(argv[1],"--1c-qa-fixture"))return check_import_fixture(argv[2]);
#ifdef LEDGER_NATIVE_APPWRITE
  if(argc==2 && !strcmp(argv[1],"--cloud-native-signup")){
    char email[320],pass[512],err[256];CHECK(fgets(email,sizeof(email),stdin) && fgets(pass,sizeof(pass),stdin));
    email[strcspn(email,"\r\n")]=pass[strcspn(pass,"\r\n")]=0;
    bool ok=ledger_cloud_native_auth("apps/ledger/share",email,pass,true,err,sizeof(err));aw_wipe(pass,sizeof(pass));
    if(!ok)fprintf(stderr,"Native signup failed: %s\n",err);
    CHECK(ok);ledger_cloud_native_close();return 0;
  }
  if(argc==4 && !strcmp(argv[1],"--cloud-not-found")){
    char email[320],pass[512],err[256];void *data=NULL;size_t len=0;
    CHECK(fgets(email,sizeof(email),stdin) && fgets(pass,sizeof(pass),stdin));email[strcspn(email,"\r\n")]=pass[strcspn(pass,"\r\n")]=0;
    CHECK(!ledger_cloud_native_login("apps/ledger/share",argv[2],argv[3],email,pass,LEDGER_BOOK_OPEN,&data,&len,err,sizeof(err)) && strstr(err,"No private book"));
    aw_wipe(pass,sizeof(pass));CHECK(!data && !len);ledger_cloud_native_close();return 0;
  }
#endif
  if(argc==3 && !strcmp(argv[1],"--cloud-readback-v11"))return cloud_readback_v11(argv[2]);
  CHECK(argc == 4 || argc == 5);
  CHECK(!strcmp(argv[1], "ru-2026") || !strcmp(argv[1], "de-2026"));
  bool materialize = argc == 5 && !strcmp(argv[4], "--materialize");
  CHECK(argc == 4 || materialize);
  int expected = atoi(argv[3]);
  CHECK(expected >= 100);
  ledger_t state = {0}; g_ledger = &state;
  CHECK(snprintf(state.config_dir, sizeof(state.config_dir), "apps/ledger/share/configurations/%s", argv[1]) < (int)sizeof(state.config_dir));
  CHECK(snprintf(state.data_dir, sizeof(state.data_dir), "%s", argv[2]) < (int)sizeof(state.data_dir));
  char cfg_path[LEDGER_PATH_MAX * 2], ib_path[LEDGER_PATH_MAX * 2];
  snprintf(cfg_path, sizeof(cfg_path), "%s/configuration.lua", state.config_dir);
  snprintf(ib_path, sizeof(ib_path), "%s/infobase.xml", state.data_dir);
  CHECK(axPathExists(ib_path));
  DB_CLASS(db_schema_xml); DB_CLASS(ledger_ib);
  clock_t start = clock();
  state.cfg = ledger_open_configuration("cfg",cfg_path);
  state.ib = create_database_with_schema("ib", "ledger_ib", &ledger_ib_schema, ib_path);
  CHECK(state.cfg && state.ib);
  register_database("cfg", state.cfg); register_database("ib", state.ib);
  CHECK(ledger_script_open(state.config_dir, state.data_dir));
  CHECK(rows(state.ib, TABLE_DOCUMENTS) == expected);
  double load = elapsed(start);
  start = clock();
  result_node_t *docs = (void *)send_db_message(state.ib, dbFetch, MAKEDWORD(TABLE_DOCUMENTS, 0), NULL);
  int *counts = calloc((size_t)expected + 1, sizeof(int)); CHECK(counts);
  int payout_count = 0, closing_count = 0;
  // Generator IDs are in chronological order, accrual before payout before close.
  for (int id = 1; id <= expected; id++) {
    db_document_t *d = (void *)send_db_message(state.ib, dbFind, MAKEDWORD(TABLE_DOCUMENTS, 0), (void *)(intptr_t)id);
    CHECK(d && d->posted);
    const db_doc_type_t *type = (void *)send_db_message(state.cfg, dbFind, MAKEDWORD(TABLE_DOC_TYPES, 0), (void *)(intptr_t)d->doc_type_id);
    CHECK(type);
    if (!strcmp(type->code, "payout")) {
      payout_count++;
      if (materialize && !ledger_count_references(state.ib, TABLE_PAYROLL_LINES, "document_id", id))
        CHECK(ledger_fill_payroll(state.ib, state.cfg, id));
    }
    if (!strcmp(type->code, "closing")) closing_count++;
    if (materialize) {
      bool materialized = ledger_count_references(state.ib, TABLE_ENTRIES, "document_id", id) > 0 ||
                          ledger_count_references(state.ib, TABLE_POSTING_REVISIONS, "document_id", id) > 0;
      bool protected_posting = d->posted && (d->exact_money ||
          materialized);
      if (!protected_posting) ledger_recalc_document(state.ib, state.cfg, id);
      CHECK(ledger_post(state.ib, state.cfg, id));
    }
    CHECK(isfinite(d->total));
  }
  CHECK(payout_count == 12 && closing_count == 12);
  free_result_list(docs);
  double post = elapsed(start);
  result_node_t *entries = (void *)send_db_message(state.ib, dbFetch, MAKEDWORD(TABLE_ENTRIES, 0), NULL);
  int entry_count = count_result_list(entries);
  double amount = 0;
  for (result_node_t *n = entries; n; n = n->next) {
    db_entry_t *e = *(db_entry_t **)n->data;
    CHECK(e->document_id > 0 && e->document_id <= expected);
    CHECK(e->debit_id && e->credit_id && isfinite(e->amount) && e->amount >= 0);
    CHECK(send_db_message(state.cfg, dbFind, MAKEDWORD(TABLE_ACCOUNTS, 0), (void *)(intptr_t)e->debit_id));
    CHECK(send_db_message(state.cfg, dbFind, MAKEDWORD(TABLE_ACCOUNTS, 0), (void *)(intptr_t)e->credit_id));
    counts[e->document_id]++; amount += e->amount;
  }
  free_result_list(entries);
  for (int id = 1; id <= expected; id++) {
    if (!counts[id]) fprintf(stderr, "document without movements: %d\n", id);
    CHECK(counts[id] > 0);
  }
  free(counts);
  start = clock(); reports();
  db_report_setting_t *rs = ledger_report_settings(state.ib, state.cfg);
  snprintf(rs->date_from, sizeof(rs->date_from), "2026-06-01");
  snprintf(rs->date_to, sizeof(rs->date_to), "2026-06-30");
  reports();
  snprintf(rs->date_from, sizeof(rs->date_from), "2026-01-01");
  snprintf(rs->date_to, sizeof(rs->date_to), "2026-12-31");
  reports();
  double report = elapsed(start);
  // Search both ends and the middle through the same dbFind used by the UI.
  start = clock();
  for (int id = 1; id <= expected; id += expected / 100) {
    db_document_t *d = (void *)send_db_message(state.ib, dbFind, MAKEDWORD(TABLE_DOCUMENTS, 0), (void *)(intptr_t)id);
    CHECK(d);
    db_document_t *found = (void *)send_db_message(state.ib, dbFind,
      MAKEDWORD(TABLE_DOCUMENTS, ledger_field(state.ib, TABLE_DOCUMENTS, "number")), d->number);
    CHECK(found && found->id == id);
  }
  CHECK(!send_db_message(state.ib, dbFind, MAKEDWORD(TABLE_DOCUMENTS, ledger_field(state.ib, TABLE_DOCUMENTS, "number")), "SYN-MISSING"));
  double search = elapsed(start);
  start = clock(); CHECK(send_db_message(state.ib, dbSave, 0, NULL)); double save = elapsed(start);
  ledger_script_close(); destroy_database(state.ib);
  start = clock();
  state.ib = create_database_with_schema("ib", "ledger_ib", &ledger_ib_schema, ib_path); CHECK(state.ib);
  register_database("ib", state.ib);
  CHECK(rows(state.ib, TABLE_DOCUMENTS) == expected && rows(state.ib, TABLE_ENTRIES) == entry_count);
  CHECK(ledger_script_open(state.config_dir, state.data_dir));
  entries = (void *)send_db_message(state.ib, dbFetch, MAKEDWORD(TABLE_ENTRIES, 0), NULL);
  double reopened_amount = 0;
  for (result_node_t *n = entries; n; n = n->next) reopened_amount += (*(db_entry_t **)n->data)->amount;
  free_result_list(entries); CHECK(fabs(reopened_amount - amount) < .005);
  reports();
  double reopen = elapsed(start);
  printf("%s documents=%d entries=%d CPU_seconds load=%.3f post=%.3f reports=%.3f search=%.3f save=%.3f reopen_and_reports=%.3f\n",
    argv[1], expected, entry_count, load, post, report, search, save, reopen);
  state.ib->dirty = state.cfg->dirty = false;
  ledger_script_close(); destroy_database(state.ib); destroy_database(state.cfg);
  return 0;
}
