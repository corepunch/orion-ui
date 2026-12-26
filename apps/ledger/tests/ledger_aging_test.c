#include "test_framework.h"
#include "apps/ledger/ledger.h"
#include "apps/ledger/tests/test_databases.h"
#include <lua.h>
#include <lauxlib.h>

#define CONFIGS "apps/ledger/share/configurations/"
static ledger_t aging_book;
static const db_doc_type_t *dtype(const char *code) {
  return (void *)send_db_message(g_ledger->cfg,dbFind,MAKEDWORD(TABLE_DOC_TYPES,ledger_field(g_ledger->cfg,TABLE_DOC_TYPES,"code")),(void *)code);
}
static int create_party(const char *name,const char *country) {
  db_counterparty_t x={0};snprintf(x.name,sizeof(x.name),"%s",name);snprintf(x.country_code,sizeof(x.country_code),"%s",country);
  snprintf(x.address,sizeof(x.address),"QA synthetic address");snprintf(x.vat_id,sizeof(x.vat_id),"QA-REGISTERED");snprintf(x.registration_kind,sizeof(x.registration_kind),"%s",!strcmp(country,"MT")?"article10":"vat");
  const db_counterparty_t *p=(void *)send_db_message(g_ledger->ib,dbInsert,TABLE_COUNTERPARTIES,&x);return p?p->id:0;
}
static int create_document(const char *code,int party,int item,const char *date,const char *due,bool post,int currency) {
  const db_doc_type_t *type=dtype(code);if(!type)return 0;
  db_document_t d={.doc_type_id=type->id,.counterparty_id=party,.total=item?0:20.00,.currency_id=currency,.rate=1};
  snprintf(d.date,sizeof(d.date),"%s",date);snprintf(d.supply_date,sizeof(d.supply_date),"%s",date);snprintf(d.tax_date,sizeof(d.tax_date),"%s",date);
  snprintf(d.due_date,sizeof(d.due_date),"%s",due);snprintf(d.tax_scheme,sizeof(d.tax_scheme),"ordinary");snprintf(d.supply_kind,sizeof(d.supply_kind),"services");
  const db_document_t *p=(void *)send_db_message(g_ledger->ib,dbInsert,TABLE_DOCUMENTS,&d);if(!p)return 0;int id=p->id;
  if(item) {db_doc_line_t line={.document_id=id,.item_id=item,.vat_rate_id=1,.quantity=1,.price=100};if(!send_db_message(g_ledger->ib,dbInsert,TABLE_DOC_LINES,&line))return 0;}
  return !post||ledger_post(g_ledger->ib,g_ledger->cfg,id)?id:0;
}
static unsigned char *book_bytes(const char *path,size_t *size) {
  FILE *f=fopen(path,"rb");if(!f)return NULL;
  if(fseek(f,0,SEEK_END)){fclose(f);return NULL;}long length=ftell(f);
  if(length<=0||fseek(f,0,SEEK_SET)){fclose(f);return NULL;}
  unsigned char *p=malloc((size_t)length);if(!p){fclose(f);return NULL;}
  bool ok=fread(p,1,(size_t)length,f)==(size_t)length;fclose(f);
  if(!ok){free(p);return NULL;}*size=(size_t)length;return p;
}
static bool run_aging_script(void) {
  char err[1024];bool ok=ledger_script_run("apps/ledger/tests/aging_native.lua",false,err,sizeof(err));
  if(!ok)fprintf(stderr,"Aging check: %s\n",err);return ok;
}
static void test_country(const char *config,const char *country) {
  char title[128];snprintf(title,sizeof(title),"%s: real exact aging movements, booking date, reversal, separate balances and legacy blockers",config);TEST(title);
  DB_CLASS(db_schema_xml);DB_CLASS(ledger_ib);g_ledger=&aging_book;memset(g_ledger,0,sizeof(*g_ledger));
  char filename[512];snprintf(g_ledger->config_dir,sizeof(g_ledger->config_dir),"%s%s",CONFIGS,config);
  snprintf(filename,sizeof(filename),"%s/configuration.lua",g_ledger->config_dir);g_ledger->cfg=ledger_test_writable_seed("cfg","db_schema_xml",&ledger_cfg_schema,filename);
  snprintf(filename,sizeof(filename),"%s/demo.xml",g_ledger->config_dir);g_ledger->ib=ledger_test_infobase(filename);
  ASSERT_NOT_NULL(g_ledger->cfg);ASSERT_NOT_NULL(g_ledger->ib);
  register_database("cfg",g_ledger->cfg);register_database("ib",g_ledger->ib);
  snprintf(g_ledger->data_dir,sizeof(g_ledger->data_dir),"%s",g_ledger->ib->source_path);
  char *last=strrchr(g_ledger->data_dir,'/');ASSERT_NOT_NULL(last);*last=0;
  ASSERT_TRUE(ledger_script_open(g_ledger->config_dir,g_ledger->data_dir));
  ledger_repost_all(g_ledger->ib,g_ledger->cfg);
  bool de=!strcmp(country,"DE");const char *sale=de?"outgoing_invoice":"sale",*purchase=de?"incoming_invoice":"purchase",*payment=de?"bank_in":"receipt";
  int a=create_party("AGING-QA-A <&>",country),b=create_party("AGING-QA-B",country),c=create_party("AGING-QA-C",country),f=create_party("AGING-QA-FX",country),dparty=create_party("AGING-QA-DUE",country);
  ASSERT(a&&b&&c&&f&&dparty,"distinct synthetic parties");
  db_item_t service={.unit_id=1,.vat_rate_id=1,.price=100};snprintf(service.sku,sizeof(service.sku),"AGING-QA");snprintf(service.name,sizeof(service.name),"QA service");snprintf(service.kind,sizeof(service.kind),"service");
  const db_item_t *item=(void *)send_db_message(g_ledger->ib,dbInsert,TABLE_ITEMS,&service);ASSERT_NOT_NULL(item);int id=item->id;
  int original=create_document(sale,a,id,"2026-08-01","2026-09-01",true,0);
  ASSERT_TRUE(original);ASSERT_TRUE(create_document(sale,a,id,"2026-12-01","2027-02-01",true,0));
  ASSERT_TRUE(create_document(sale,b,id,"2026-11-01","2026-12-01",true,0));
  ASSERT_TRUE(create_document(sale,b,id,"2026-10-01","2026-11-01",true,0));
  ASSERT_TRUE(create_document(sale,b,id,"2026-09-01","2026-10-02",true,0));
  ASSERT_TRUE(create_document(sale,b,id,"2026-11-01","",true,0));
  ASSERT_TRUE(create_document(sale,b,id,"2026-12-31","2026-12-31",true,0));
  ASSERT_TRUE(create_document(sale,b,id,"2026-12-01","2026-12-15",false,0));
  ASSERT_TRUE(create_document(purchase,b,id,"2026-11-01","2026-12-01",true,0));
  ASSERT_TRUE(create_document(sale,c,id,"2026-12-01","2026-12-15",true,0));
  ASSERT_TRUE(create_document(sale,dparty,id,"2026-12-01","2026-11-30",true,0)); // valid dates but contradictory recorded terms; keep in unknown bucket
  ASSERT_TRUE(create_document(payment,c,0,"2026-12-20","",true,0));  // existing legacy header settlement; deliberately NOT promoted
  if(!de) {
    for(int dir=0;dir<2;dir++) {
      int later=create_document(dir?"payment":payment,c,0,"2027-01-03","",false,0);ASSERT_TRUE(later);
      ASSERT_FALSE(ledger_post(g_ledger->ib,g_ledger->cfg,later));
      const db_document_t *d=(void *)send_db_message(g_ledger->ib,dbFind,TABLE_DOCUMENTS,(void *)(intptr_t)later);
      ASSERT(d&&!d->posted&&ledger_count_references(g_ledger->ib,TABLE_ENTRIES,"document_id",later)==0,"existing 2027 bank-writing gap, no posting on failure");

      // Supplying integer minor units on the header alone must not make an
      // unsupported bank receipt/payment exact-postable. Exact posting also
      // needs durable invoice allocation evidence before creating GL entries.
      const db_doc_type_t *payment_type=dtype(dir?"payment":payment);ASSERT_NOT_NULL(payment_type);
      db_doc_type_t original_type=*payment_type, exact_type=original_type;exact_type.exact_money=true;
      ASSERT(send_db_message(g_ledger->cfg,dbUpdate,TABLE_DOC_TYPES,&exact_type),"enable exact draft representation for the unsupported workflow probe");
      db_document_t exact={.doc_type_id=original_type.id,.counterparty_id=c,.exact_money=true,
        .amount=20,.total=20,.amount_minor=2000,.total_minor=2000};
      snprintf(exact.date,sizeof(exact.date),"2027-01-03");
      const db_document_t *exact_row=(void *)send_db_message(g_ledger->ib,dbInsert,TABLE_DOCUMENTS,&exact);
      ASSERT_NOT_NULL(exact_row);int exact_id=exact_row->id;
      exact_row=(void *)send_db_message(g_ledger->ib,dbFind,TABLE_DOCUMENTS,(void *)(intptr_t)exact_id);
      ASSERT(exact_row&&exact_row->exact_money,"exact payment document type creates an exact draft");
      ASSERT_FALSE(ledger_preview_entries(g_ledger->ib,g_ledger->cfg,exact_id));
      ASSERT(!strcmp(g_ledger->ib->error,LEDGER_EXACT_PAYMENT_UNSUPPORTED),
        "preview exposes the same specific reason before posting");
      ASSERT_FALSE(ledger_post(g_ledger->ib,g_ledger->cfg,exact_id));
      ASSERT(!strcmp(g_ledger->ib->error,LEDGER_EXACT_PAYMENT_UNSUPPORTED),
        "unsupported exact bank document reports a specific operator-facing reason");
      exact_row=(void *)send_db_message(g_ledger->ib,dbFind,TABLE_DOCUMENTS,(void *)(intptr_t)exact_id);
      ASSERT(exact_row&&exact_row->exact_money&&!exact_row->posted&&
        ledger_count_references(g_ledger->ib,TABLE_ENTRIES,"document_id",exact_id)==0,
        "integer header amount alone never posts without a validated exact payment workflow");
      ASSERT(send_db_message(g_ledger->cfg,dbUpdate,TABLE_DOC_TYPES,&original_type),"restore the original payment document type");
    }
  }
  // Currency evidence in a posted manual journal: the report must not guess
  // the functional-currency amount merely because its double happens to fit.
  db_currency_t cur={0};snprintf(cur.code,sizeof(cur.code),"QA-FX");snprintf(cur.name,sizeof(cur.name),"Synthetic foreign currency");
  const db_currency_t *fx=(void *)send_db_message(g_ledger->ib,dbInsert,TABLE_CURRENCIES,&cur);ASSERT_NOT_NULL(fx);int fxid=fx->id;
  const db_doc_type_t *optype=dtype(de?"journal":"operation");ASSERT_NOT_NULL(optype);
  db_document_t op={.doc_type_id=optype->id,.currency_id=fxid,.rate=1};snprintf(op.date,sizeof(op.date),"2026-12-01");
  const db_document_t *o=(void *)send_db_message(g_ledger->ib,dbInsert,TABLE_DOCUMENTS,&op);ASSERT_NOT_NULL(o);int opid=o->id;
  db_entry_t e={.document_id=opid,.debit_id=de?9:2,.credit_id=de?7:1,.debit_subconto_id=f,.currency_id=fxid,.amount=13.37,.currency_amount=13.37};snprintf(e.date,sizeof(e.date),"2026-12-01");
  ASSERT_TRUE(send_db_message(g_ledger->ib,dbInsert,TABLE_ENTRIES,&e));ASSERT_TRUE(ledger_post(g_ledger->ib,g_ledger->cfg,opid));
  db_document_t missing={.doc_type_id=optype->id};snprintf(missing.date,sizeof(missing.date),"2026-12-01");
  const db_document_t *m=(void *)send_db_message(g_ledger->ib,dbInsert,TABLE_DOCUMENTS,&missing);ASSERT_NOT_NULL(m);int mid=m->id;
  db_entry_t unmapped={.document_id=mid,.debit_id=de?9:2,.credit_id=de?7:1,.amount=1.00};snprintf(unmapped.date,sizeof(unmapped.date),"2026-12-01");
  ASSERT_TRUE(send_db_message(g_ledger->ib,dbInsert,TABLE_ENTRIES,&unmapped));ASSERT_TRUE(ledger_post(g_ledger->ib,g_ledger->cfg,mid));
  // An unrelated legacy manual VAT-account adjustment is a real posted
  // GL movement, not an ordinary taxable invoice or a carry-forward guess.
  db_document_t tax_adjustment={.doc_type_id=optype->id};snprintf(tax_adjustment.date,sizeof(tax_adjustment.date),"2026-12-01");
  const db_document_t *adj=(void *)send_db_message(g_ledger->ib,dbInsert,TABLE_DOCUMENTS,&tax_adjustment);ASSERT_NOT_NULL(adj);int adjid=adj->id;
  db_entry_t adjline={.document_id=adjid,.debit_id=de?11:3,.credit_id=de?7:1,.amount=1.23};snprintf(adjline.date,sizeof(adjline.date),"2026-12-01");
  ASSERT_TRUE(send_db_message(g_ledger->ib,dbInsert,TABLE_ENTRIES,&adjline));ASSERT_TRUE(ledger_post(g_ledger->ib,g_ledger->cfg,adjid));
  ASSERT_TRUE(ledger_reverse_posting(g_ledger->ib,g_ledger->cfg,original,"2027-01-02","QA synthetic accounting reversal"));
  if(de) { // the bundled German teaching seed has one prior unposted draft; delete it only in this test book
    const db_document_t *old=(void *)send_db_message(g_ledger->ib,dbFind,TABLE_DOCUMENTS,(void *)(intptr_t)6);
    ASSERT(old&&!old->posted,"known disposable teaching draft");ASSERT_TRUE(send_db_message(g_ledger->ib,dbDelete,TABLE_DOCUMENTS,(void *)(intptr_t)6));
  }
  ASSERT_TRUE(ledger_close_through(g_ledger->ib,"2026-11-30"));
  ASSERT_TRUE(send_db_message(g_ledger->ib,dbSave,0,NULL));
  size_t before_size=0,after_size=0;unsigned char *before=book_bytes(g_ledger->ib->source_path,&before_size);ASSERT_NOT_NULL(before);
  ASSERT_TRUE(run_aging_script());
  char taxerr[512];bool taxok=ledger_script_run("apps/ledger/tests/tax_native.lua",false,taxerr,sizeof(taxerr));if(!taxok)fprintf(stderr,"Tax check: %s\n",taxerr);ASSERT_TRUE(taxok);
  ASSERT_FALSE(send_db_message(g_ledger->ib,dbGetDirty,0,NULL));
  // Actual browser bridge uses the same generated metadata and HTML recipe.
  lua_State *l=luaL_newstate();ASSERT_NOT_NULL(l);
  ASSERT_EQUAL(ledger_script_recipe_preview(l,"report.debt_aging","{\"as_of\":\"2027-01-03\"}"),2);
  const char *html=lua_tostring(l,-2);ASSERT_TRUE(lua_toboolean(l,-1));ASSERT(html&&strstr(html,"Debt aging review")&&strstr(html,"AGING-QA-A &lt;&amp;&gt;")&&strstr(html,"ranges"),"browser renders escaped HTML and unresolved ranges");
  char output[768];snprintf(output,sizeof(output),"%s/aging-review.html",g_ledger->data_dir);FILE *file=fopen(output,"wb");ASSERT_NOT_NULL(file);size_t size=strlen(html);ASSERT_EQUAL(fwrite(html,1,size,file),size);ASSERT_EQUAL(fclose(file),0);printf("Synthetic printable review: %s\n",output);lua_close(l);
  char path[512];snprintf(path,sizeof(path),"%s",g_ledger->ib->source_path);ledger_script_close();destroy_database(g_ledger->ib);
  g_ledger->ib=create_database_with_schema_readonly("ib","ledger_ib",&ledger_ib_schema,path);ASSERT_NOT_NULL(g_ledger->ib);register_database("ib",g_ledger->ib);
  ASSERT_TRUE(ledger_script_open(g_ledger->config_dir,g_ledger->data_dir));ASSERT_TRUE(run_aging_script());
  ASSERT_TRUE(ledger_script_run("apps/ledger/tests/tax_native.lua",false,taxerr,sizeof(taxerr)));
  ASSERT_FALSE(send_db_message(g_ledger->ib,dbGetDirty,0,NULL));
  unsigned char *after=book_bytes(path,&after_size);ASSERT_NOT_NULL(after);ASSERT(before_size==after_size&&!memcmp(before,after,before_size),"native recipe and explicit read-only reopen did not modify the source file");free(before);free(after);
  ledger_script_close();destroy_database(g_ledger->ib);destroy_database(g_ledger->cfg);PASS();
}
int main(void) {
  TEST_START("Ledger conservative exact debt aging");
  test_country("de-2026","DE");test_country("gb-2026","GB");test_country("ie-2026","IE");test_country("nz-2026","NZ");test_country("mt-2026","MT");
  TEST_END();
}
