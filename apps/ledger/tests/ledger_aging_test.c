#include "test_framework.h"
#include "apps/ledger/ledger.h"
#include "apps/ledger/tests/test_databases.h"
#include <lua.h>
#include <lauxlib.h>
#include <libxml/parser.h>
#include <libxml/tree.h>
#include <orion/user/file.h>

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
  unsigned char *p=malloc((size_t)length + 1);if(!p){fclose(f);return NULL;}
  bool ok=fread(p,1,(size_t)length,f)==(size_t)length;fclose(f);
  if(!ok){free(p);return NULL;}p[length]=0;*size=(size_t)length;return p;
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

      // An exact bank receipt/payment document still requires a supported
      // workflow before it can create GL entries.
      const db_doc_type_t *payment_type=dtype(dir?"payment":payment);ASSERT_NOT_NULL(payment_type);
      db_doc_type_t original_type=*payment_type, exact_type=original_type;exact_type.exact_money=true;
      ASSERT(send_db_message(g_ledger->cfg,dbUpdate,TABLE_DOC_TYPES,&exact_type),"enable exact draft representation for the unsupported workflow probe");
      db_document_t exact={.doc_type_id=original_type.id,.counterparty_id=c,.exact_money=true};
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
        "unsupported exact bank document remains unposted and has no journal entries");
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
static int bank_draft_currency(const char *code, int party, int account, const char *date, const char *source,
                               const char *amount, int currency) {
  const db_doc_type_t *type = dtype(code);
  if (!type) return 0;
  db_document_t draft = { .doc_type_id = type->id, .counterparty_id = party, .bank_account_id = account,
    .currency_id = currency };
  snprintf(draft.date, sizeof(draft.date), "%s", date);
  snprintf(draft.bank_transaction, sizeof(draft.bank_transaction), "%s", source);
  snprintf(draft.bank_amount, sizeof(draft.bank_amount), "%s", amount);
  const db_document_t *row = (void *)send_db_message(g_ledger->ib, dbInsert, TABLE_DOCUMENTS, &draft);
  return row ? row->id : 0;
}

static int bank_draft(const char *code, int party, int account, const char *date, const char *source, const char *amount) {
  return bank_draft_currency(code, party, account, date, source, amount, 0);
}

static int allocate_bank(int payment, int invoice, const char *amount) {
  db_bank_allocation_t part = { .document_id = payment, .invoice_id = invoice };
  snprintf(part.amount, sizeof(part.amount), "%s", amount);
  const db_bank_allocation_t *row = (void *)send_db_message(g_ledger->ib, dbInsert, TABLE_BANK_ALLOCATIONS, &part);
  return row ? row->id : 0;
}

static bool paid_amount(int invoice, double expected) {
  double due, paid;
  return ledger_document_settlement(g_ledger->ib, g_ledger->cfg, invoice, &due, &paid) &&
    due == 120.00 && paid == expected;
}

static bool backup_without_posting_row(const char *source, const char *backup,
                                       const char *table_name, const char *field, int id) {
  xmlDocPtr xml = xmlReadFile(source, NULL, XML_PARSE_NONET);
  if (!xml) return false;
  bool removed = false;
  for (xmlNodePtr table = xmlDocGetRootElement(xml)->children; table && !removed; table = table->next) {
    if (table->type != XML_ELEMENT_NODE || xmlStrcmp(table->name, BAD_CAST table_name)) continue;
    for (xmlNodePtr row = table->children; row && !removed; row = row->next) {
      if (row->type != XML_ELEMENT_NODE) continue;
      xmlChar *key = xmlGetProp(row, BAD_CAST field);
      removed = key && atoi((const char *)key) == id;
      xmlFree(key);
      if (removed) {
        xmlUnlinkNode(row);
        xmlFreeNode(row);
        break;
      }
    }
  }
  bool ok = removed && xmlSaveFormatFileEnc(backup, xml, "UTF-8", 1) > 0;
  xmlFreeDoc(xml);
  return ok;
}

static void test_exact_bank(void) {
  TEST("GB 2027 exact domestic bank posting and durable invoice allocations");
  g_ledger = &aging_book;
  memset(g_ledger, 0, sizeof(*g_ledger));
  const char *config = CONFIGS "gb-2026";
  snprintf(g_ledger->configuration, sizeof(g_ledger->configuration), "gb-2026");
  snprintf(g_ledger->config_dir, sizeof(g_ledger->config_dir), "%s", config);
  database_t *cfg = ledger_test_writable_seed("cfg", "db_schema_xml", &ledger_cfg_schema, CONFIGS "gb-2026/configuration.lua");
  database_t *ib = ledger_test_writable_seed("ib", "ledger_ib", ledger_local_book_schema(), CONFIGS "gb-2026/demo.xml");
  g_ledger->cfg = cfg;
  g_ledger->ib = ib;
  register_database("cfg", cfg);
  register_database("ib", ib);
  snprintf(g_ledger->data_dir, sizeof(g_ledger->data_dir), "%s", ib->source_path);
  char *last = strrchr(g_ledger->data_dir, '/');
  ASSERT_NOT_NULL(last);
  *last = 0;
  ASSERT_TRUE(ledger_script_open(config, g_ledger->data_dir));
  ASSERT_TRUE(ledger_repost_all(ib, cfg));
  int first = create_document("sale", 1, 1, "2027-01-11", "", true, 0);
  int second = create_document("sale", 1, 1, "2027-01-12", "", true, 0);
  int untouched = create_document("sale", 1, 1, "2027-01-13", "", true, 0);
  int purchase = create_document("purchase", 2, 1, "2027-01-14", "", true, 0);
  ASSERT(first && second && untouched && purchase, "four exact posted 2027 invoice originals");
  db_bank_account_t account = { .organization_id = 1 };
  snprintf(account.number, sizeof(account.number), "QA-BOOK-BANK");
  const db_bank_account_t *saved = (void *)send_db_message(ib, dbInsert, TABLE_BANK_ACCOUNTS, &account);
  ASSERT_NOT_NULL(saved);
  int own = saved->id;

  int receipt = bank_draft("bank_in", 1, own, "2027-02-01", "QA-BANK-1", "110.05");
  ASSERT_TRUE(receipt);
  int part = allocate_bank(receipt, first, "10.04");
  ASSERT(part && allocate_bank(receipt, second, "100.01"), "one receipt allocated across two invoices");
  ASSERT_TRUE(ledger_post(ib, cfg, receipt));
  ASSERT_TRUE(paid_amount(first, 10.04));
  ASSERT_TRUE(paid_amount(second, 100.01));
  ASSERT_TRUE(paid_amount(untouched, 0));
  ASSERT_FALSE(send_db_message(ib, dbDelete, TABLE_BANK_ALLOCATIONS, (void *)(intptr_t)part));
  ASSERT_FALSE(ledger_post(ib, cfg, receipt));

  ASSERT_TRUE(send_db_message(ib, dbSave, 0, NULL));
  db_issued_original_t original;
  char archive_error[512];
  ASSERT(ledger_original_issue(first, 1, &original, archive_error, sizeof(archive_error)), archive_error);
  // A v9 backup has real bank evidence but predates issuance.
  ASSERT_FALSE(db_schema_xml_restore_backup(ib));

  int supplier = bank_draft("bank_out", 2, own, "2027-02-01", "QA-BANK-2", "120.00");
  ASSERT(supplier && allocate_bank(supplier, purchase, "120.00"), "supplier payment allocated to its own invoice");
  ASSERT_TRUE(ledger_post(ib, cfg, supplier));
  ASSERT_TRUE(paid_amount(purchase, 120.00));

  struct rejected_bank { const char *source, *amount, *allocation; int target; } rejected[] = {
    { "QA-BANK-1", "1.00", "1.00", first },   // duplicate source, different amount and allocation
    { "QA-OVER", "20.00", "20.00", second }, // only 19.99 remains
    { "QA-SIDE", "1.00", "1.00", purchase },
    { "QA-SUBPENNY", "0.001", "0.001", first },
    { "QA-UNALLOCATED", "1.01", "1.00", first },
  };
  for (size_t i = 0; i < ARRAY_LEN(rejected); i++) {
    const struct rejected_bank *test = &rejected[i];
    int draft = bank_draft("bank_in", 1, own, "2027-02-02", test->source, test->amount);
    ASSERT(draft && allocate_bank(draft, test->target, test->allocation), "create rejected draft");
    ASSERT_FALSE(ledger_post(ib, cfg, draft));
    ASSERT_EQUAL(ledger_count_references(ib, TABLE_ENTRIES, "document_id", draft), 0);
    ASSERT_EQUAL(ledger_count_references(ib, TABLE_POSTING_REVISIONS, "document_id", draft), 0);
    ASSERT_TRUE(send_db_message(ib, dbDelete, TABLE_DOCUMENTS, (void *)(intptr_t)draft));
  }
  for (int i = 0; i < 2; i++) {
    int draft = bank_draft("bank_in", 1, own, "2027-02-02", "QA-UNSUPPORTED-FACTS", "1.00");
    ASSERT(draft && allocate_bank(draft, first, "1.00"), "bank draft with explicit settlement facts");
    const db_document_t *row = (void *)send_db_message(ib, dbFind, TABLE_DOCUMENTS, (void *)(intptr_t)draft);
    ASSERT_NOT_NULL(row);
    db_document_t changed = *row;
    if (i == 0) snprintf(changed.tax_scheme, sizeof(changed.tax_scheme), "cash");
    else snprintf(changed.discount_terms, sizeof(changed.discount_terms), "2%% settlement discount");
    ASSERT_TRUE(send_db_message(ib, dbUpdate, TABLE_DOCUMENTS, &changed));
    ASSERT_FALSE(ledger_post(ib, cfg, draft));
    ASSERT_EQUAL(ledger_count_references(ib, TABLE_ENTRIES, "document_id", draft), 0);
    ASSERT_TRUE(send_db_message(ib, dbDelete, TABLE_DOCUMENTS, (void *)(intptr_t)draft));
  }
  ASSERT_FALSE(ledger_reverse_posting(ib, cfg, first, "2027-02-02", "Allocated invoice"));
  ASSERT_TRUE(ledger_close_through(ib, "2027-02-01"));
  ASSERT_FALSE(ledger_reverse_posting(ib, cfg, receipt, "2027-02-01", "Closed period"));
  int reverse = ledger_reverse_posting(ib, cfg, receipt, "2027-03-01", "Synthetic bank correction");
  ASSERT_TRUE(reverse);
  ASSERT_FALSE(ledger_reverse_posting(ib, cfg, receipt, "2027-03-02", "Repeat reversal"));
  ASSERT_TRUE(paid_amount(first, 0));
  ASSERT_TRUE(paid_amount(second, 0));
  int duplicate = bank_draft("bank_in", 1, own, "2027-03-02", "QA-BANK-1", "1.00");
  ASSERT(duplicate && allocate_bank(duplicate, first, "1.00"), "retry after linked reversal");
  ASSERT_FALSE(ledger_post(ib, cfg, duplicate));
  ASSERT(!strcmp(ib->error, LEDGER_EXACT_PAYMENT_DUPLICATE), "source remains reserved after reversal");

  int replacement = bank_draft("bank_in", 1, own, "2027-03-02", "QA-BANK-3", "120.00");
  ASSERT(replacement && allocate_bank(replacement, first, "120.00"), "distinct replacement transaction");
  ASSERT_TRUE(ledger_post(ib, cfg, replacement));
  ASSERT_TRUE(paid_amount(first, 120.00));
  ASSERT_TRUE(paid_amount(second, 0));
  ASSERT_TRUE(paid_amount(untouched, 0));

  int mixed_party = create_party("Synthetic journal settlement", "GB");
  int mixed_invoice = create_document("sale", mixed_party, 1, "2027-04-01", "", true, 0);
  ASSERT_TRUE(mixed_invoice);
  ASSERT_TRUE(paid_amount(mixed_invoice, 0));
  int journal = create_document("operation", mixed_party, 0, "2027-04-02", "", false, 0);
  ASSERT_TRUE(journal);
  db_entry_t movement = { .document_id = journal, .debit_id = 1, .credit_id = 2,
    .credit_subconto_id = mixed_party, .amount = 120.00 };
  ASSERT_TRUE(send_db_message(ib, dbInsert, TABLE_ENTRIES, &movement));
  ASSERT_TRUE(ledger_post(ib, cfg, journal));
  double due, paid;
  ASSERT_FALSE(ledger_document_settlement(ib, cfg, mixed_invoice, &due, &paid));
  ASSERT_TRUE(paid_amount(first, 120.00));
  int mixed_payment = bank_draft("bank_in", mixed_party, own, "2027-04-03", "QA-MIXED", "120.00");
  ASSERT(mixed_payment && allocate_bank(mixed_payment, mixed_invoice, "120.00"), "mixed book duplicate settlement probe");
  ASSERT_FALSE(ledger_post(ib, cfg, mixed_payment));
  ASSERT_EQUAL(ledger_count_references(ib, TABLE_ENTRIES, "document_id", mixed_payment), 0);
  int voided_sale = create_document("sale", 1, 1, "2027-04-04", "", true, 0);
  ASSERT_TRUE(voided_sale);
  ASSERT_TRUE(ledger_reverse_posting(ib, cfg, voided_sale, "2027-04-05", "Synthetic unpaid invoice reversal"));
  ASSERT_TRUE(paid_amount(first, 120.00));
  int unrelated = bank_draft("bank_in", 1, own, "2027-04-06", "QA-UNRELATED", "1.00");
  ASSERT(unrelated && allocate_bank(unrelated, untouched, "1.00"), "unrelated counterparty remains eligible");
  ASSERT_TRUE(ledger_post(ib, cfg, unrelated));
  ASSERT_TRUE(paid_amount(untouched, 1.00));

  ledger_build_reports(ib, cfg);
  const int payments[] = {receipt, supplier, reverse, replacement};
  const int credits[] = {2, 1, 1, 2}, debits[] = {1, 4, 2, 1};
  const double amounts[] = {110.05, 120.00, 110.05, 120.00};
  for (size_t i = 0; i < ARRAY_LEN(payments); i++) {
    int field = ledger_field(ib, TABLE_JOURNAL_ROWS, "document_id");
    result_node_t *rows = (void *)send_db_message(ib, dbFetch, MAKEDWORD(TABLE_JOURNAL_ROWS, field),
      (void *)(intptr_t)payments[i]);
    ASSERT(rows && !rows->next, "one journal movement per bank posting or reversal");
    const db_journal_row_t *row = *(db_journal_row_t **)rows->data;
    ASSERT(row->amount == amounts[i] && row->debit_id == debits[i] && row->credit_id == credits[i],
      "journal agrees to the cent with the expected movement");
    free_result_list(rows);
  }
  ASSERT_TRUE(send_db_message(ib, dbSave, 0, NULL));
  // The v10 backup includes this original but predates the later bank payments.
  ASSERT_FALSE(db_schema_xml_restore_backup(ib));
  char copy[768], before[768], after[768];
  snprintf(copy, sizeof(copy), "%s/mixed-book.xml", g_ledger->data_dir);
  snprintf(before, sizeof(before), "%s/original-before.html", g_ledger->data_dir);
  snprintf(after, sizeof(after), "%s/original-after.html", g_ledger->data_dir);
  ASSERT_TRUE(ledger_original_export(ib, original.id, before));
  ASSERT_TRUE(db_schema_xml_export_copy(ib, copy));
  // Force a current full backup, then verify actual in-place recovery too.
  ib->dirty = true;
  ASSERT_TRUE(send_db_message(ib, dbSave, 0, NULL));
  ASSERT_TRUE(db_schema_xml_restore_backup(ib));
  ASSERT_TRUE(ledger_originals_validate(ib));
  char backup[768];
  snprintf(backup, sizeof(backup), "%s.bak", ib->source_path);
  size_t changed_size;
  unsigned char *changed = book_bytes(backup, &changed_size);
  ASSERT_NOT_NULL(changed);
  char *payment = strstr((char *)changed, "bank_transaction=\"QA-BANK-1\"");
  ASSERT_NOT_NULL(payment);
  payment[strlen("bank_transaction=\"QA-BANK-")] = '9';
  FILE *altered_backup = fopen(backup, "wb");
  ASSERT_NOT_NULL(altered_backup);
  ASSERT_EQUAL(fwrite(changed, 1, changed_size, altered_backup), changed_size);
  ASSERT_EQUAL(fclose(altered_backup), 0);
  free(changed);
  ASSERT_FALSE(db_schema_xml_restore_backup(ib));
  ASSERT_TRUE(backup_without_posting_row(ib->source_path, backup, "revision_lines", "revision_id", original.posting_revision_id));
  ASSERT_FALSE(db_schema_xml_restore_backup(ib));
  ASSERT_TRUE(backup_without_posting_row(ib->source_path, backup, "revision_entries", "revision_id", original.posting_revision_id));
  ASSERT_FALSE(db_schema_xml_restore_backup(ib));
  ASSERT_TRUE(backup_without_posting_row(ib->source_path, backup, "entries", "document_id", original.document_id));
  ASSERT_FALSE(db_schema_xml_restore_backup(ib));
  ASSERT_TRUE(backup_without_posting_row(ib->source_path, backup, "doc_lines", "document_id", original.document_id));
  ASSERT_FALSE(db_schema_xml_restore_backup(ib));
  ASSERT_TRUE(backup_without_posting_row(ib->source_path, backup, "entries", "document_id", receipt));
  ASSERT_FALSE(db_schema_xml_restore_backup(ib));
  ASSERT_TRUE(backup_without_posting_row(ib->source_path, backup, "reversal_links", "original_id", receipt));
  ASSERT_FALSE(db_schema_xml_restore_backup(ib));
  ASSERT_TRUE(backup_without_posting_row(ib->source_path, backup, "entries", "document_id", reverse));
  ASSERT_FALSE(db_schema_xml_restore_backup(ib));

  char mismatch[768], mismatch_backup[792];
  snprintf(mismatch, sizeof(mismatch), "%s/bad-generation.xml", g_ledger->data_dir);
  snprintf(mismatch_backup, sizeof(mismatch_backup), "%s.bak", mismatch);
  const char mislabeled[] = "<ib orion-version=\"8\"><bank_allocations/></ib>";
  ASSERT_TRUE(file_write_new(mismatch, mislabeled, sizeof(mislabeled) - 1));
  ASSERT_NULL(create_database_with_schema_readonly("ib", "ledger_ib", ledger_local_book_schema(), mismatch));
  ASSERT_TRUE(file_write_new(mismatch_backup, mislabeled, sizeof(mislabeled) - 1));
  ASSERT_NULL(db_schema_xml_open_backup("ib", "ledger_ib", ledger_local_book_schema(), mismatch));

  char path[512];
  snprintf(path, sizeof(path), "%s", ib->source_path);
  ledger_script_close();
  destroy_database(ib);
  db_schema_def_t legacy = ledger_ib_schema;
  legacy.version = 9;
  legacy.baseline_version = 0;
  legacy.table_count -= 2;
  ASSERT_NULL(create_database_with_schema("ib", "ledger_ib", &legacy, path));
  ib = create_database_with_schema_readonly("ib", "ledger_ib", &ledger_ib_schema, copy);
  ASSERT_NOT_NULL(ib);
  g_ledger->ib = ib;
  register_database("ib", ib);
  ASSERT_TRUE(ledger_script_open(config, g_ledger->data_dir));
  ASSERT_TRUE(paid_amount(first, 120.00));
  ASSERT_TRUE(paid_amount(second, 0));
  ASSERT_TRUE(paid_amount(untouched, 1.00));
  ASSERT_TRUE(paid_amount(purchase, 120.00));
  char error[512];
  bool reconciled = ledger_script_run("apps/ledger/tests/exact_bank_native.lua", false, error, sizeof(error));
  if (!reconciled) fprintf(stderr, "%s\n", error);
  ASSERT_TRUE(reconciled);
  ASSERT_TRUE(ledger_originals_validate(ib));
  ASSERT_TRUE(ledger_original_export(ib, original.id, after));
  size_t before_size, after_size;
  unsigned char *before_bytes = book_bytes(before, &before_size), *after_bytes = book_bytes(after, &after_size);
  ASSERT(before_bytes && after_bytes && before_size == after_size && !memcmp(before_bytes, after_bytes, before_size),
    "bank and archive round trip retains byte-identical issued output");
  free(before_bytes);
  free(after_bytes);
  ASSERT_FALSE(send_db_message(ib, dbGetDirty, 0, NULL));
  ledger_script_close();
  destroy_database(ib);
  destroy_database(cfg);
  PASS();
}

static bool exact_bank_native_record(int document, int64_t total, int debit, int credit,
                                     const char *transaction) {
  result_node_t *revisions = (void *)send_db_message(g_ledger->ib, dbFetch,
    MAKEDWORD(TABLE_POSTING_REVISIONS, ledger_field(g_ledger->ib, TABLE_POSTING_REVISIONS, "document_id")),
    (void *)(intptr_t)document);
  if (!revisions || revisions->next) { free_result_list(revisions); return false; }
  const db_posting_revision_t *revision = *(db_posting_revision_t **)revisions->data;
  bool ok = !strcmp(revision->action, "post") && revision->exact_money &&
    revision->total_minor == total && !strcmp(revision->bank_transaction, transaction);
  free_result_list(revisions);
  result_node_t *entries = (void *)send_db_message(g_ledger->ib, dbFetch,
    MAKEDWORD(TABLE_ENTRIES, ledger_field(g_ledger->ib, TABLE_ENTRIES, "document_id")),
    (void *)(intptr_t)document);
  if (!entries || entries->next) { free_result_list(entries); return false; }
  const db_entry_t *entry = *(db_entry_t **)entries->data;
  ok = ok && entry->exact_money && entry->amount_minor == total &&
    entry->debit_id == debit && entry->credit_id == credit;
  free_result_list(entries);
  return ok;
}

static void test_exact_bank_country(const char *config, const char *country,
                                    const char *supply_kind, const char *currency,
                                    const char *gross, int64_t gross_minor) {
  char title[160];
  snprintf(title, sizeof(title), "%s: exact 2027 bank allocation in %s", config, currency);
  TEST(title);
  DB_CLASS(db_schema_xml);
  DB_CLASS(ledger_ib);
  g_ledger = &aging_book;
  memset(g_ledger, 0, sizeof(*g_ledger));
  snprintf(g_ledger->configuration, sizeof(g_ledger->configuration), "%s", config);
  snprintf(g_ledger->config_dir, sizeof(g_ledger->config_dir), "%s%s", CONFIGS, config);
  char filename[sizeof(g_ledger->config_dir) + sizeof("/configuration.lua")];
  snprintf(filename, sizeof(filename), "%s/configuration.lua", g_ledger->config_dir);
  g_ledger->cfg = ledger_test_writable_seed("cfg", "db_schema_xml", &ledger_cfg_schema, filename);
  snprintf(filename, sizeof(filename), "%s/demo.xml", g_ledger->config_dir);
  g_ledger->ib = ledger_test_infobase(filename);
  ASSERT_NOT_NULL(g_ledger->cfg);
  ASSERT_NOT_NULL(g_ledger->ib);
  register_database("cfg", g_ledger->cfg);
  register_database("ib", g_ledger->ib);
  snprintf(g_ledger->data_dir, sizeof(g_ledger->data_dir), "%s", g_ledger->ib->source_path);
  char *last = strrchr(g_ledger->data_dir, '/');
  ASSERT_NOT_NULL(last);
  *last = 0;
  ASSERT_TRUE(ledger_script_open(g_ledger->config_dir, g_ledger->data_dir));
  ASSERT_TRUE(ledger_repost_all(g_ledger->ib, g_ledger->cfg));
  const db_setting_t *profile = (void *)send_db_message(g_ledger->cfg, dbFind, TABLE_SETTINGS,
    (void *)(intptr_t)1);
  ASSERT(profile && !strcmp(profile->currency_code, currency), "profile currency matches the synthetic bank amount");
  const db_doc_type_t *legacy_receipt = dtype("receipt"), *legacy_payment = dtype("payment");
  ASSERT(legacy_receipt && legacy_payment && !legacy_receipt->exact_money && !legacy_payment->exact_money &&
    !strcmp(legacy_receipt->form, "document") && !strcmp(legacy_payment->form, "document"),
    "2026 receipt/payment records retain their legacy authoring mode");

  // Exact workflows require distinct legal registrations for the organization,
  // customer, and supplier. The bundled demo seeds intentionally reuse IDs.
  const char *org_reg = !strcmp(country, "IE") ? "IE0000001A" : !strcmp(country, "NZ") ? "NZ000000001" : "MT12345678";
  const char *customer_reg = !strcmp(country, "IE") ? "IE0000001B" : !strcmp(country, "NZ") ? "NZ000000002" : "MT87654321";
  const char *supplier_reg = !strcmp(country, "IE") ? "IE0000001C" : !strcmp(country, "NZ") ? "NZ000000003" : "MT12348765";
  db_organization_t *org = (void *)send_db_message(g_ledger->ib, dbFind, TABLE_ORGANIZATIONS,
    (void *)(intptr_t)1);
  ASSERT_NOT_NULL(org);
  db_organization_t verified_org = *org;
  snprintf(verified_org.vat_id, sizeof(verified_org.vat_id), "%s", org_reg);
  if (!strcmp(country, "MT")) {
    snprintf(verified_org.registration_kind, sizeof(verified_org.registration_kind), "article10");
    snprintf(verified_org.vat_verified_on, sizeof(verified_org.vat_verified_on), "2026-10-01");
    snprintf(verified_org.vat_verification_reference, sizeof(verified_org.vat_verification_reference), "SYNTHETIC recorded registration evidence");
  }
  ASSERT_TRUE(send_db_message(g_ledger->ib, dbUpdate, TABLE_ORGANIZATIONS, &verified_org));
  int customer=0,supplier=0;
  for (int id = 1; id <= 2; id++) {
    db_counterparty_t *seed = (void *)send_db_message(g_ledger->ib, dbFind, TABLE_COUNTERPARTIES,
      (void *)(intptr_t)id);
    ASSERT_NOT_NULL(seed);
    db_counterparty_t copy = *seed;
    copy.id = 0;
    snprintf(copy.name, sizeof(copy.name), "QA BANK %s %s", country, id == 1 ? "customer" : "supplier");
    const db_counterparty_t *saved = (void *)send_db_message(g_ledger->ib, dbInsert, TABLE_COUNTERPARTIES, &copy);
    ASSERT_NOT_NULL(saved);
    if (id == 1) customer = saved->id; else supplier = saved->id;
    db_counterparty_t *party = (void *)send_db_message(g_ledger->ib, dbFind, TABLE_COUNTERPARTIES,
      (void *)(intptr_t)saved->id);
    ASSERT_NOT_NULL(party);
    db_counterparty_t verified_party = *party;
    snprintf(verified_party.vat_id, sizeof(verified_party.vat_id), "%s", id == 1 ? customer_reg : supplier_reg);
    if (!strcmp(country, "MT")) {
      snprintf(verified_party.registration_kind, sizeof(verified_party.registration_kind), "article10");
      snprintf(verified_party.vat_verified_on, sizeof(verified_party.vat_verified_on), "2026-10-01");
      snprintf(verified_party.vat_verification_reference, sizeof(verified_party.vat_verification_reference), "SYNTHETIC recorded registration evidence");
    }
    ASSERT_TRUE(send_db_message(g_ledger->ib, dbUpdate, TABLE_COUNTERPARTIES, &verified_party));
  }

  db_item_t service = { .unit_id = 1, .vat_rate_id = 1, .price = 100 };
  snprintf(service.sku, sizeof(service.sku), "QA-BANK-%s", country);
  snprintf(service.name, sizeof(service.name), "Synthetic domestic service");
  snprintf(service.kind, sizeof(service.kind), "service");
  const db_item_t *saved_service = (void *)send_db_message(g_ledger->ib, dbInsert, TABLE_ITEMS, &service);
  ASSERT_NOT_NULL(saved_service);
  int item = saved_service->id;
  int older_open = create_document("sale", customer, item, "2027-01-01", "2027-01-01", false, 0);
  int sale = create_document("sale", customer, item, "2027-01-11", "2027-03-01", false, 0);
  int purchase = create_document("purchase", supplier, item, "2027-01-12", "2027-02-10", false, 0);
  ASSERT(sale && purchase && older_open, "country-qualified invoice drafts");
  int reviewed_invoices[] = { older_open, sale, purchase };
  for (size_t i = 0; i < sizeof(reviewed_invoices) / sizeof(reviewed_invoices[0]); i++) {
    int doc_id = reviewed_invoices[i];
    db_document_t *doc = (void *)send_db_message(g_ledger->ib, dbFind, TABLE_DOCUMENTS,
      (void *)(intptr_t)doc_id);
    ASSERT_NOT_NULL(doc);
    db_document_t reviewed = *doc;
    snprintf(reviewed.supply_kind, sizeof(reviewed.supply_kind), "%s", supply_kind);
    ASSERT_TRUE(send_db_message(g_ledger->ib, dbUpdate, TABLE_DOCUMENTS, &reviewed));
    ASSERT_TRUE(ledger_post(g_ledger->ib, g_ledger->cfg, doc_id));
  }

  db_bank_account_t account = { .organization_id = 1 };
  snprintf(account.number, sizeof(account.number), "QA-BOOK-BANK-%s", country);
  const db_bank_account_t *saved_account = (void *)send_db_message(g_ledger->ib, dbInsert,
    TABLE_BANK_ACCOUNTS, &account);
  ASSERT_NOT_NULL(saved_account);
  int own = saved_account->id;
  int receipt = bank_draft("bank_in", customer, own, "2027-02-01", "QA-BANK-IN", gross);
  int payment = bank_draft("bank_out", supplier, own, "2027-02-01", "QA-BANK-OUT", gross);
  ASSERT(receipt && payment, "exact local bank drafts");
  ledger_bank_choice_t choices[4];
  const char *pick_error = NULL;
  const db_document_t *receipt_draft = (void *)send_db_message(g_ledger->ib, dbFind, TABLE_DOCUMENTS,
    (void *)(intptr_t)receipt);
  const db_document_t *payment_draft = (void *)send_db_message(g_ledger->ib, dbFind, TABLE_DOCUMENTS,
    (void *)(intptr_t)payment);
  ASSERT(receipt_draft && payment_draft, "load bank draft picker context");
  ASSERT_EQUAL(ledger_bank_choices(g_ledger->ib, g_ledger->cfg, receipt_draft, 0,
    choices, ARRAY_LEN(choices), &pick_error), 2);
  ASSERT(choices[0].invoice_id == older_open && choices[1].invoice_id == sale &&
    choices[0].open_minor == gross_minor && choices[1].limit_minor == gross_minor,
    "only same-party domestic sales appear; amount is exact");
  ASSERT_EQUAL(ledger_bank_choices(g_ledger->ib, g_ledger->cfg, receipt_draft, 0,
    choices, 1, &pick_error), -1);
  ASSERT_NOT_NULL(pick_error);
  ASSERT_EQUAL(ledger_bank_choices(g_ledger->ib, g_ledger->cfg, payment_draft, 0,
    choices, ARRAY_LEN(choices), &pick_error), 1);
  ASSERT_EQUAL(choices[0].invoice_id, purchase);
  int temporary = allocate_bank(receipt, sale, "1.00");
  ASSERT_TRUE(temporary);
  ASSERT_EQUAL(ledger_bank_choices(g_ledger->ib, g_ledger->cfg, receipt_draft, 0,
    choices, ARRAY_LEN(choices), &pick_error), 1);
  ASSERT(choices[0].invoice_id == older_open && choices[0].limit_minor == gross_minor - 100,
    "already selected invoice omitted; draft reduces the remaining payment available");
  ASSERT_EQUAL(ledger_bank_choices(g_ledger->ib, g_ledger->cfg, receipt_draft, temporary,
    choices, ARRAY_LEN(choices), &pick_error), 2);
  ASSERT(choices[1].invoice_id == sale && choices[1].limit_minor == gross_minor,
    "editing the selected allocation restores its own amount and choice");
  ASSERT_TRUE(send_db_message(g_ledger->ib, dbDelete, TABLE_BANK_ALLOCATIONS, (void *)(intptr_t)temporary));

  ASSERT(allocate_bank(receipt, sale, gross) && allocate_bank(payment, purchase, gross),
    "bank movements allocate to matching original invoice sides");
  ASSERT_TRUE(ledger_post(g_ledger->ib, g_ledger->cfg, receipt));
  ASSERT_TRUE(ledger_post(g_ledger->ib, g_ledger->cfg, payment));
  ASSERT_TRUE(exact_bank_native_record(receipt, gross_minor, 1, 2, "QA-BANK-IN"));
  ASSERT_TRUE(exact_bank_native_record(payment, gross_minor, 4, 1, "QA-BANK-OUT"));
  double due, paid;
  ASSERT(ledger_document_settlement(g_ledger->ib, g_ledger->cfg, sale, &due, &paid) &&
    due == gross_minor / 100.0 && paid == due, "customer invoice settled in local minor units");
  ASSERT(ledger_document_settlement(g_ledger->ib, g_ledger->cfg, purchase, &due, &paid) &&
    due == gross_minor / 100.0 && paid == due, "supplier invoice settled in local minor units");

  int partial_invoice = create_document("sale", customer, item, "2027-01-13", "", false, 0);
  ASSERT_TRUE(partial_invoice);
  db_document_t *partial_doc = (void *)send_db_message(g_ledger->ib, dbFind, TABLE_DOCUMENTS,
    (void *)(intptr_t)partial_invoice);
  ASSERT_NOT_NULL(partial_doc);
  db_document_t partial_reviewed = *partial_doc;
  snprintf(partial_reviewed.supply_kind, sizeof(partial_reviewed.supply_kind), "%s", supply_kind);
  ASSERT_TRUE(send_db_message(g_ledger->ib, dbUpdate, TABLE_DOCUMENTS, &partial_reviewed));
  ASSERT_TRUE(ledger_post(g_ledger->ib, g_ledger->cfg, partial_invoice));
  int partial = bank_draft("bank_in", customer, own, "2027-02-01", "QA-BANK-PART", "10.00");
  ASSERT_TRUE(partial && allocate_bank(partial, partial_invoice, "10.00"));
  ASSERT_TRUE(ledger_post(g_ledger->ib, g_ledger->cfg, partial));
  ASSERT(ledger_document_settlement(g_ledger->ib, g_ledger->cfg, partial_invoice, &due, &paid) &&
    due == gross_minor / 100.0 && paid == 10.00, "partial receipt leaves the invoice balance open");
  char residual[32];
  snprintf(residual, sizeof(residual), "%lld.%02lld", (long long)(gross_minor - 1000) / 100,
    (long long)(gross_minor - 1000) % 100);
  int remainder = bank_draft("bank_in", customer, own, "2027-02-01", "QA-BANK-REMAIN", residual);
  ASSERT_TRUE(remainder && allocate_bank(remainder, partial_invoice, residual));
  ASSERT_TRUE(ledger_post(g_ledger->ib, g_ledger->cfg, remainder));
  ASSERT(ledger_document_settlement(g_ledger->ib, g_ledger->cfg, partial_invoice, &due, &paid) &&
    due == gross_minor / 100.0 && paid == due, "second receipt settles the exact residual");

  int other_sale = create_document("sale", customer, item, "2027-01-14", "", false, 0);
  ASSERT_TRUE(other_sale);
  db_document_t *other_doc = (void *)send_db_message(g_ledger->ib, dbFind, TABLE_DOCUMENTS,
    (void *)(intptr_t)other_sale);
  ASSERT_NOT_NULL(other_doc);
  db_document_t other_reviewed = *other_doc;
  snprintf(other_reviewed.supply_kind, sizeof(other_reviewed.supply_kind), "%s", supply_kind);
  ASSERT_TRUE(send_db_message(g_ledger->ib, dbUpdate, TABLE_DOCUMENTS, &other_reviewed));
  ASSERT_TRUE(ledger_post(g_ledger->ib, g_ledger->cfg, other_sale));
  int cross_party = bank_draft("bank_in", supplier, own, "2027-02-01", "QA-BANK-CROSS", "1.00");
  ASSERT_TRUE(cross_party && allocate_bank(cross_party, other_sale, "1.00"));
  ASSERT_FALSE(ledger_post(g_ledger->ib, g_ledger->cfg, cross_party));
  ASSERT_EQUAL(ledger_count_references(g_ledger->ib, TABLE_ENTRIES, "document_id", cross_party), 0);
  ASSERT_EQUAL(ledger_count_references(g_ledger->ib, TABLE_POSTING_REVISIONS, "document_id", cross_party), 0);
  ASSERT_TRUE(send_db_message(g_ledger->ib, dbDelete, TABLE_DOCUMENTS, (void *)(intptr_t)cross_party));
  char over_amount[32];
  snprintf(over_amount, sizeof(over_amount), "%lld.%02lld", (long long)(gross_minor + 1) / 100,
    (long long)(gross_minor + 1) % 100);
  int over = bank_draft("bank_in", customer, own, "2027-02-01", "QA-BANK-OVER", over_amount);
  ASSERT_TRUE(over && allocate_bank(over, other_sale, over_amount));
  ASSERT_FALSE(ledger_post(g_ledger->ib, g_ledger->cfg, over));
  ASSERT_EQUAL(ledger_count_references(g_ledger->ib, TABLE_ENTRIES, "document_id", over), 0);
  ASSERT_EQUAL(ledger_count_references(g_ledger->ib, TABLE_POSTING_REVISIONS, "document_id", over), 0);
  ASSERT_TRUE(send_db_message(g_ledger->ib, dbDelete, TABLE_DOCUMENTS, (void *)(intptr_t)over));
  int duplicate = bank_draft("bank_in", customer, own, "2027-02-01", "QA-BANK-IN", "1.00");
  ASSERT_TRUE(duplicate && allocate_bank(duplicate, other_sale, "1.00"));
  ASSERT_FALSE(ledger_post(g_ledger->ib, g_ledger->cfg, duplicate));
  ASSERT_EQUAL(ledger_count_references(g_ledger->ib, TABLE_ENTRIES, "document_id", duplicate), 0);
  ASSERT_EQUAL(ledger_count_references(g_ledger->ib, TABLE_POSTING_REVISIONS, "document_id", duplicate), 0);
  ASSERT_TRUE(send_db_message(g_ledger->ib, dbDelete, TABLE_DOCUMENTS, (void *)(intptr_t)duplicate));
  db_currency_t foreign = {0};
  snprintf(foreign.code, sizeof(foreign.code), "QA-FX-%s", country);
  snprintf(foreign.name, sizeof(foreign.name), "Synthetic foreign currency");
  const db_currency_t *saved_foreign = (void *)send_db_message(g_ledger->ib, dbInsert,
    TABLE_CURRENCIES, &foreign);
  ASSERT_NOT_NULL(saved_foreign);
  int fx = bank_draft_currency("bank_in", customer, own, "2027-02-01", "QA-BANK-FX",
    gross, saved_foreign->id);
  ASSERT_TRUE(fx && allocate_bank(fx, other_sale, gross));
  ASSERT_FALSE(ledger_post(g_ledger->ib, g_ledger->cfg, fx));
  ASSERT_EQUAL(ledger_count_references(g_ledger->ib, TABLE_ENTRIES, "document_id", fx), 0);
  ASSERT_EQUAL(ledger_count_references(g_ledger->ib, TABLE_POSTING_REVISIONS, "document_id", fx), 0);
  ASSERT_TRUE(send_db_message(g_ledger->ib, dbDelete, TABLE_DOCUMENTS, (void *)(intptr_t)fx));

  int legacy = create_document("sale", 1, item, "2026-12-01", "", true, 0);
  ASSERT_TRUE(legacy);
  int old_payment = bank_draft("bank_in", 1, own, "2026-12-02", "QA-BANK-LEGACY", gross);
  ASSERT(old_payment && allocate_bank(old_payment, legacy, gross), "legacy date boundary draft");
  ASSERT_FALSE(ledger_post(g_ledger->ib, g_ledger->cfg, old_payment));
  ASSERT_EQUAL(ledger_count_references(g_ledger->ib, TABLE_ENTRIES, "document_id", old_payment), 0);
  int future = bank_draft("bank_out", supplier, own, "2028-01-01", "QA-BANK-FUTURE", gross);
  ASSERT(future && allocate_bank(future, purchase, gross), "future date boundary draft");
  ASSERT_FALSE(ledger_post(g_ledger->ib, g_ledger->cfg, future));
  ASSERT_EQUAL(ledger_count_references(g_ledger->ib, TABLE_ENTRIES, "document_id", future), 0);
  ASSERT_TRUE(send_db_message(g_ledger->ib, dbDelete, TABLE_DOCUMENTS, (void *)(intptr_t)old_payment));
  ASSERT_TRUE(send_db_message(g_ledger->ib, dbDelete, TABLE_DOCUMENTS, (void *)(intptr_t)future));

  ASSERT_TRUE(ledger_close_through(g_ledger->ib, "2027-02-01"));
  ASSERT_FALSE(ledger_reverse_posting(g_ledger->ib, g_ledger->cfg, receipt,
    "2027-02-01", "Closed period"));
  int reversal = ledger_reverse_posting(g_ledger->ib, g_ledger->cfg, receipt,
    "2027-03-01", "Synthetic bank correction");
  ASSERT_TRUE(reversal);
  ASSERT_FALSE(ledger_reverse_posting(g_ledger->ib, g_ledger->cfg, receipt,
    "2027-03-02", "Repeated bank correction"));
  ASSERT(ledger_document_settlement(g_ledger->ib, g_ledger->cfg, sale, &due, &paid) &&
    due == gross_minor / 100.0 && paid == 0, "reversal releases the settled invoice");
  int replacement = bank_draft("bank_in", customer, own, "2027-03-02", "QA-BANK-REPLACEMENT", gross);
  ASSERT_TRUE(replacement && allocate_bank(replacement, sale, gross));
  ASSERT_TRUE(ledger_post(g_ledger->ib, g_ledger->cfg, replacement));

  char aging_error[512];
  bool aging_reconciled = ledger_script_run("apps/ledger/tests/bank_aging_native.lua", false,
    aging_error, sizeof(aging_error));
  if (!aging_reconciled) fprintf(stderr, "%s\n", aging_error);
  ASSERT_TRUE(aging_reconciled);

  result_node_t *receipt_revisions = (void *)send_db_message(g_ledger->ib, dbFetch,
    MAKEDWORD(TABLE_POSTING_REVISIONS, ledger_field(g_ledger->ib, TABLE_POSTING_REVISIONS, "document_id")),
    (void *)(intptr_t)receipt);
  ASSERT(receipt_revisions && !receipt_revisions->next, "one exact receipt posting revision for damaged-evidence probe");
  int receipt_revision_id = (*(db_posting_revision_t **)receipt_revisions->data)->id;
  free_result_list(receipt_revisions);
  result_node_t *receipt_allocations = (void *)send_db_message(g_ledger->ib, dbFetch,
    MAKEDWORD(TABLE_REVISION_BANK_ALLOCATIONS, ledger_field(g_ledger->ib, TABLE_REVISION_BANK_ALLOCATIONS, "revision_id")),
    (void *)(intptr_t)receipt_revision_id);
  ASSERT(receipt_allocations && !receipt_allocations->next, "receipt has one allocation row to remove and restore");
  db_revision_bank_allocation_t saved_allocation = **(db_revision_bank_allocation_t **)receipt_allocations->data;
  free_result_list(receipt_allocations);
  db_revision_bank_allocation_t damaged_allocation = saved_allocation;
  damaged_allocation.invoice_revision_id = INT_MAX;
  ASSERT_TRUE(db_schema_xml(g_ledger->ib, dbUpdate, TABLE_REVISION_BANK_ALLOCATIONS, &damaged_allocation));
  bool integrity_blocked = ledger_script_run("apps/ledger/tests/bank_aging_integrity_native.lua", false,
    aging_error, sizeof(aging_error));
  if (!integrity_blocked) fprintf(stderr, "%s\n", aging_error);
  ASSERT_TRUE(integrity_blocked);
  ASSERT_TRUE(db_schema_xml(g_ledger->ib, dbUpdate, TABLE_REVISION_BANK_ALLOCATIONS, &saved_allocation));

  const db_document_t *saved_receipt = (void *)send_db_message(g_ledger->ib, dbFind,
    TABLE_DOCUMENTS, (void *)(intptr_t)receipt);
  ASSERT_NOT_NULL(saved_receipt);
  db_document_t damaged_receipt = *saved_receipt;
  result_node_t *payment_entries = (void *)send_db_message(g_ledger->ib, dbFetch,
    MAKEDWORD(TABLE_ENTRIES, ledger_field(g_ledger->ib, TABLE_ENTRIES, "document_id")), (void *)(intptr_t)receipt);
  ASSERT(payment_entries && !payment_entries->next, "receipt has one entry for the invalid-date probe");
  db_entry_t damaged_payment_entry = **(db_entry_t **)payment_entries->data;
  free_result_list(payment_entries);
  result_node_t *payment_snapshots = (void *)send_db_message(g_ledger->ib, dbFetch,
    MAKEDWORD(TABLE_REVISION_ENTRIES, ledger_field(g_ledger->ib, TABLE_REVISION_ENTRIES, "revision_id")),
    (void *)(intptr_t)receipt_revision_id);
  ASSERT(payment_snapshots && !payment_snapshots->next, "receipt has one entry snapshot for the invalid-date probe");
  db_revision_entry_t damaged_payment_snapshot = **(db_revision_entry_t **)payment_snapshots->data;
  free_result_list(payment_snapshots);
  result_node_t *payment_revision_rows = (void *)send_db_message(g_ledger->ib, dbFetch,
    MAKEDWORD(TABLE_POSTING_REVISIONS, ledger_field(g_ledger->ib, TABLE_POSTING_REVISIONS, "document_id")),
    (void *)(intptr_t)receipt);
  ASSERT(payment_revision_rows && !payment_revision_rows->next, "receipt has one posting revision for the invalid-date probe");
  db_posting_revision_t damaged_payment_revision = **(db_posting_revision_t **)payment_revision_rows->data;
  free_result_list(payment_revision_rows);
  ASSERT_TRUE(send_db_message(g_ledger->ib, dbBeginChanges, 0, NULL));
  snprintf(damaged_receipt.date, sizeof(damaged_receipt.date), "2027-01-32");
  snprintf(damaged_payment_revision.date, sizeof(damaged_payment_revision.date), "2027-01-32");
  snprintf(damaged_payment_entry.date, sizeof(damaged_payment_entry.date), "2027-01-32");
  snprintf(damaged_payment_snapshot.date, sizeof(damaged_payment_snapshot.date), "2027-01-32");
  ASSERT_TRUE(db_schema_xml(g_ledger->ib, dbUpdate, TABLE_DOCUMENTS, &damaged_receipt));
  ASSERT_TRUE(db_schema_xml(g_ledger->ib, dbUpdate, TABLE_POSTING_REVISIONS, &damaged_payment_revision));
  ASSERT_TRUE(db_schema_xml(g_ledger->ib, dbUpdate, TABLE_ENTRIES, &damaged_payment_entry));
  ASSERT_TRUE(db_schema_xml(g_ledger->ib, dbUpdate, TABLE_REVISION_ENTRIES, &damaged_payment_snapshot));
  bool invalid_date_blocked = ledger_script_run("apps/ledger/tests/bank_aging_integrity_native.lua", false,
    aging_error, sizeof(aging_error));
  if (!invalid_date_blocked) fprintf(stderr, "%s\n", aging_error);
  ASSERT_TRUE(send_db_message(g_ledger->ib, dbRevertChanges, 0, NULL));
  ASSERT_TRUE(invalid_date_blocked);

  result_node_t *reversal_revisions = (void *)send_db_message(g_ledger->ib, dbFetch,
    MAKEDWORD(TABLE_POSTING_REVISIONS, ledger_field(g_ledger->ib, TABLE_POSTING_REVISIONS, "document_id")),
    (void *)(intptr_t)reversal);
  ASSERT(reversal_revisions && !reversal_revisions->next, "reversal has one posting revision for the snapshot probe");
  int reversal_revision_id = (*(db_posting_revision_t **)reversal_revisions->data)->id;
  free_result_list(reversal_revisions);
  result_node_t *reversal_snapshots = (void *)send_db_message(g_ledger->ib, dbFetch,
    MAKEDWORD(TABLE_REVISION_ENTRIES, ledger_field(g_ledger->ib, TABLE_REVISION_ENTRIES, "revision_id")),
    (void *)(intptr_t)reversal_revision_id);
  ASSERT(reversal_snapshots && !reversal_snapshots->next, "reversal has one entry snapshot to damage and restore");
  db_revision_entry_t saved_reversal_snapshot = **(db_revision_entry_t **)reversal_snapshots->data;
  free_result_list(reversal_snapshots);
  db_revision_entry_t damaged_reversal_snapshot = saved_reversal_snapshot;
  damaged_reversal_snapshot.amount_minor++;
  ASSERT_TRUE(send_db_message(g_ledger->ib, dbBeginChanges, 0, NULL));
  ASSERT_TRUE(db_schema_xml(g_ledger->ib, dbUpdate, TABLE_REVISION_ENTRIES, &damaged_reversal_snapshot));
  bool damaged_reversal_blocked = ledger_script_run("apps/ledger/tests/bank_aging_integrity_native.lua", false,
    aging_error, sizeof(aging_error));
  if (!damaged_reversal_blocked) fprintf(stderr, "%s\n", aging_error);
  ASSERT_TRUE(send_db_message(g_ledger->ib, dbRevertChanges, 0, NULL));
  ASSERT_TRUE(damaged_reversal_blocked);

  ASSERT_TRUE(send_db_message(g_ledger->ib, dbSave, 0, NULL));
  char path[sizeof(g_ledger->ib->source_path)];
  snprintf(path, sizeof(path), "%s", g_ledger->ib->source_path);
  ledger_script_close();
  destroy_database(g_ledger->ib);
  g_ledger->ib = create_database_with_schema_readonly("ib", "ledger_ib", ledger_local_book_schema(), path);
  ASSERT_NOT_NULL(g_ledger->ib);
  register_database("ib", g_ledger->ib);
  ASSERT_TRUE(ledger_script_open(g_ledger->config_dir, g_ledger->data_dir));
  ASSERT(ledger_document_settlement(g_ledger->ib, g_ledger->cfg, sale, &due, &paid) &&
    due == gross_minor / 100.0 && paid == due, "fresh reopen retains replacement receipt settlement");
  ASSERT(ledger_document_settlement(g_ledger->ib, g_ledger->cfg, purchase, &due, &paid) &&
    due == gross_minor / 100.0 && paid == due, "fresh reopen retains supplier payment settlement");
  ASSERT(ledger_document_settlement(g_ledger->ib, g_ledger->cfg, partial_invoice, &due, &paid) &&
    due == gross_minor / 100.0 && paid == due, "fresh reopen retains partial and residual allocations");
  ASSERT_FALSE(send_db_message(g_ledger->ib, dbGetDirty, 0, NULL));
  ledger_script_close();
  destroy_database(g_ledger->ib);
  destroy_database(g_ledger->cfg);
  PASS();
}

static void test_de_allocated_bank_receipt(void) {
  TEST("DE: assigned EUR receipt for issued 2027 standard-rate domestic service");
  DB_CLASS(db_schema_xml);
  DB_CLASS(ledger_ib);
  g_ledger = &aging_book;
  memset(g_ledger, 0, sizeof(*g_ledger));
  snprintf(g_ledger->configuration, sizeof(g_ledger->configuration), "de-2026");
  snprintf(g_ledger->config_dir, sizeof(g_ledger->config_dir), "%s", CONFIGS "de-2026");
  database_t *cfg = ledger_test_writable_seed("cfg", "db_schema_xml", &ledger_cfg_schema,
    CONFIGS "de-2026/configuration.lua");
  database_t *ib = ledger_test_infobase(CONFIGS "de-2026/demo.xml");
  ASSERT(cfg && ib, "open a synthetic German fixture only");
  g_ledger->cfg = cfg;
  g_ledger->ib = ib;
  register_database("cfg", cfg);
  register_database("ib", ib);
  snprintf(g_ledger->data_dir, sizeof(g_ledger->data_dir), "%s", ib->source_path);
  char *last = strrchr(g_ledger->data_dir, '/');
  ASSERT_NOT_NULL(last);
  *last = 0;
  ASSERT_TRUE(ledger_script_open(g_ledger->config_dir, g_ledger->data_dir));
  ASSERT_TRUE(ledger_repost_all(ib, cfg));
  // Known unposted draft in the disposable teaching fixture would block close.
  const db_document_t *old_draft = (void *)send_db_message(ib, dbFind, TABLE_DOCUMENTS, (void *)(intptr_t)6);
  ASSERT(old_draft && !old_draft->posted, "original teaching draft remains unposted");
  ASSERT_TRUE(send_db_message(ib, dbDelete, TABLE_DOCUMENTS, (void *)(intptr_t)6));
  const db_doc_type_t *legacy_in = dtype("bank_in"), *legacy_out = dtype("bank_out");
  const db_doc_type_t *new_in = dtype("bank_in_allocated");
  ASSERT(legacy_in && legacy_in->id == 6 && !legacy_in->exact_money &&
    legacy_out && legacy_out->id == 5 && !legacy_out->exact_money &&
    new_in && new_in->id == 15 && new_in->exact_money && !strcmp(new_in->form, "bank_payment"),
    "existing German bank documents and the new native form route retain separate identities");
  int customer = create_party("Synthetic allocated customer", "DE");
  int unissued_customer = create_party("Synthetic unissued customer", "DE");
  db_item_t service = { .unit_id = 4, .vat_rate_id = 1, .price = 100 };
  snprintf(service.sku, sizeof(service.sku), "QA-DE-SERVICE");
  snprintf(service.name, sizeof(service.name), "Synthetic service");
  snprintf(service.kind, sizeof(service.kind), "service");
  const db_item_t *item = (void *)send_db_message(ib, dbInsert, TABLE_ITEMS, &service);
  ASSERT(customer && unissued_customer && item, "isolated domestic counterparties and service");
  int item_id = item->id;
  int older = create_document("outgoing_invoice", customer, item_id, "2027-01-02", "2027-01-21", true, 0);
  int newer = create_document("outgoing_invoice", customer, item_id, "2027-01-10", "2027-03-01", true, 0);
  int unissued = create_document("outgoing_invoice", unissued_customer, item_id, "2027-01-10", "2027-03-01", true, 0);
  ASSERT(older && newer && unissued, "genuine separately posted German exact invoices");
  db_issued_original_t original;
  char error[1024] = {0};
  ASSERT(ledger_original_issue(newer, 9, &original, error, sizeof(error)), error);
  ASSERT(ledger_original_issue(older, 9, &original, error, sizeof(error)), error);

  db_bank_account_t account = { .organization_id = 1 };
  snprintf(account.number, sizeof(account.number), "QA-DE-BOOK-ACCOUNT");
  const db_bank_account_t *saved = (void *)send_db_message(ib, dbInsert, TABLE_BANK_ACCOUNTS, &account);
  ASSERT_NOT_NULL(saved);
  int own = saved->id;
  int picker_draft = bank_draft("bank_in_allocated", customer, own, "2027-02-01", "QA-DE-PICKER", "100.00");
  int picker_unissued = bank_draft("bank_in_allocated", unissued_customer, own, "2027-02-01", "QA-DE-PICKER-NO", "100.00");
  ASSERT_TRUE(picker_draft && picker_unissued);
  ledger_bank_choice_t choices[4];
  const char *pick_error = NULL;
  const db_document_t *picker = (void *)send_db_message(ib, dbFind, TABLE_DOCUMENTS, (void *)(intptr_t)picker_draft);
  ASSERT_NOT_NULL(picker);
  ASSERT_EQUAL(ledger_bank_choices(ib, cfg, picker, 0, choices, ARRAY_LEN(choices), &pick_error), 2);
  ASSERT(choices[0].invoice_id == older && choices[1].invoice_id == newer &&
    choices[0].open_minor == 11900 && choices[0].limit_minor == 10000,
    "German picker includes only verified issued open invoices and caps at the amount entered");
  // Deliberately break a retained journal snapshot using the low-level fixture
  // interface, which normal book editing cannot use to mutate its posting.
  result_node_t *snapshots = (void *)send_db_message(ib, dbFetch,
    MAKEDWORD(TABLE_REVISION_ENTRIES, ledger_field(ib, TABLE_REVISION_ENTRIES, "revision_id")),
    (void *)(intptr_t)original.posting_revision_id);
  ASSERT_NOT_NULL(snapshots);
  db_revision_entry_t exact_snapshot = **(db_revision_entry_t **)snapshots->data;
  free_result_list(snapshots);
  db_revision_entry_t damaged = exact_snapshot;
  damaged.amount_minor++;
  ASSERT_TRUE(db_schema_xml(ib, dbUpdate, TABLE_REVISION_ENTRIES, &damaged));
  ASSERT_EQUAL(ledger_bank_choices(ib, cfg, picker, 0, choices, ARRAY_LEN(choices), &pick_error), 1);
  ASSERT_EQUAL(choices[0].invoice_id, newer);
  ASSERT_TRUE(db_schema_xml(ib, dbUpdate, TABLE_REVISION_ENTRIES, &exact_snapshot));
  picker = (void *)send_db_message(ib, dbFind, TABLE_DOCUMENTS, (void *)(intptr_t)picker_unissued);
  ASSERT_NOT_NULL(picker);
  ASSERT_EQUAL(ledger_bank_choices(ib, cfg, picker, 0, choices, ARRAY_LEN(choices), &pick_error), 0);
  ASSERT_TRUE(send_db_message(ib, dbDelete, TABLE_DOCUMENTS, (void *)(intptr_t)picker_draft));
  ASSERT_TRUE(send_db_message(ib, dbDelete, TABLE_DOCUMENTS, (void *)(intptr_t)picker_unissued));


  struct rejected_receipt {
    int party, invoice;
    const char *date, *key, *amount;
  } rejected[] = {
    { unissued_customer, unissued, "2027-02-01", "QA-DE-UNISSUED", "1.00" },
    { customer, newer, "2027-01-10", "QA-DE-SAME-DAY", "1.00" },
    { customer, newer, "2028-01-01", "QA-DE-FUTURE", "1.00" },
    { unissued_customer, newer, "2027-02-01", "QA-DE-WRONG-PARTY", "1.00" },
    { customer, newer, "2027-02-01", "QA-DE-OVER", "119.01" },
  };
  for (size_t i = 0; i < sizeof(rejected) / sizeof(*rejected); ++i) {
    const struct rejected_receipt *row = &rejected[i];
    int receipt = bank_draft("bank_in_allocated", row->party, own, row->date, row->key, row->amount);
    ASSERT(receipt && allocate_bank(receipt, row->invoice, row->amount), "create rejected receipt draft");
    ASSERT_FALSE(ledger_post(ib, cfg, receipt));
    const db_document_t *doc = (void *)send_db_message(ib, dbFind, TABLE_DOCUMENTS, (void *)(intptr_t)receipt);
    ASSERT(doc && !doc->posted && !ledger_count_references(ib, TABLE_ENTRIES, "document_id", receipt),
      "unsupported receipt leaves no posting");
    ASSERT_TRUE(send_db_message(ib, dbDelete, TABLE_DOCUMENTS, (void *)(intptr_t)receipt));
  }
  int partial = bank_draft("bank_in_allocated", customer, own, "2027-02-01", "QA-DE-PARTIAL", "40.01");
  ASSERT_TRUE(partial && allocate_bank(partial, newer, "40.01"));
  ASSERT_TRUE(ledger_post(ib, cfg, partial));
  ASSERT_TRUE(exact_bank_native_record(partial, 4001, 7, 9, "QA-DE-PARTIAL"));
  double due, paid;
  ASSERT(ledger_document_settlement(ib, cfg, newer, &due, &paid) && due == 119.00 && paid == 40.01,
    "partial receipt leaves EUR 78.99 on its selected invoice");
  ASSERT(ledger_document_settlement(ib, cfg, older, &due, &paid) && due == 119.00 && paid == 0,
    "older invoice is not settled by FIFO");

  int remainder = bank_draft("bank_in_allocated", customer, own, "2027-02-12", "QA-DE-REMAINDER", "78.99");
  ASSERT_TRUE(remainder && allocate_bank(remainder, newer, "78.99"));
  ASSERT_TRUE(ledger_post(ib, cfg, remainder));
  ASSERT_TRUE(exact_bank_native_record(remainder, 7899, 7, 9, "QA-DE-REMAINDER"));
  ASSERT(ledger_document_settlement(ib, cfg, newer, &due, &paid) && due == 119.00 && paid == 119.00,
    "both allocated EUR movements close exactly");
  ASSERT_TRUE(ledger_close_through(ib, "2027-02-28"));
  ASSERT_FALSE(ledger_reverse_posting(ib, cfg, partial, "2027-02-28", "QA closed period"));
  int reversal = ledger_reverse_posting(ib, cfg, partial, "2027-03-01", "QA reverse partial");
  ASSERT_TRUE(reversal);
  int duplicate = bank_draft("bank_in_allocated", customer, own, "2027-03-02", "QA-DE-PARTIAL", "1.00");
  ASSERT_TRUE(duplicate && allocate_bank(duplicate, newer, "1.00"));
  ASSERT_FALSE(ledger_post(ib, cfg, duplicate));
  ASSERT_STR_EQUAL(ib->error, LEDGER_EXACT_PAYMENT_DUPLICATE);
  ASSERT(ledger_document_settlement(ib, cfg, newer, &due, &paid) && due == 119.00 && paid == 78.99,
    "linked reversal releases only EUR 40.01");
  ASSERT_TRUE(send_db_message(ib, dbSave, 0, NULL));

  ledger_script_close();
  char path[512];
  snprintf(path, sizeof(path), "%s", ib->source_path);
  destroy_database(ib);
  ib = create_database_with_schema_readonly("ib", "ledger_ib", &ledger_ib_schema, path);
  ASSERT_NOT_NULL(ib);
  g_ledger->ib = ib;
  register_database("ib", ib);
  ASSERT_TRUE(ledger_script_open(g_ledger->config_dir, g_ledger->data_dir));
  ASSERT_TRUE(ledger_originals_validate(ib));
  ASSERT(ledger_document_settlement(ib, cfg, newer, &due, &paid) && due == 119.00 && paid == 78.99,
    "exact bank and archive evidence survive fresh read-only reopen");
  bool ok = ledger_script_run("apps/ledger/tests/de_bank_aging_native.lua", false, error, sizeof(error));
  ASSERT(ok, error);
  ASSERT_FALSE(send_db_message(ib, dbGetDirty, 0, NULL));
  ledger_script_close();
  destroy_database(ib);
  destroy_database(cfg);
  PASS();
}

static bool check_appwrite_snapshot(void *context, const void *bytes, size_t length) {
  bool *saved = context;
  char *xml = malloc(length + 1);
  if (!xml) return false;
  memcpy(xml, bytes, length);
  xml[length] = 0;
  *saved = strstr(xml, "orion-version=\"8\"") && strstr(xml, "Synthetic cloud") &&
    !strstr(xml, "bank_allocations") && !strstr(xml, "bank_transaction") && !strstr(xml, "bank_amount");
  free(xml);
  return *saved;
}

static void test_cloud_bank_boundary(void) {
  TEST("Deployed v8 provider retains native writes and refuses local bank drafts");
  database_t *cfg = ledger_open_configuration("cfg", CONFIGS "gb-2026/configuration.lua");
  database_t *ib = create_database_with_schema("ib", "ledger_ib", ledger_appwrite_book_schema(), "");
  ASSERT(cfg && ib, "open offline provider fixtures");
  register_database("cfg", cfg);
  static const char original[] = "<ib orion-version=\"8\"><organizations><organization id=\"1\" name=\"Synthetic cloud\"/></organizations></ib>";
  bool saved = false;
  ASSERT_TRUE(db_schema_xml_open_provider(ib, original, sizeof(original)-1, check_appwrite_snapshot, &saved));
  const db_doc_type_t *bank = (void *)send_db_message(cfg, dbFind,
    MAKEDWORD(TABLE_DOC_TYPES, ledger_field(cfg, TABLE_DOC_TYPES, "code")), "bank_in");
  ASSERT_NOT_NULL(bank);
  db_document_t draft = { .doc_type_id = bank->id };
  snprintf(draft.date, sizeof(draft.date), "2027-01-01");
  ASSERT_FALSE(send_db_message(ib, dbInsert, TABLE_DOCUMENTS, &draft));
  ASSERT(!strcmp(ib->error, LEDGER_EXACT_PAYMENT_UNSUPPORTED), "local-only draft is rejected before storing any row");
  ASSERT_FALSE(send_db_message(ib, dbGetDirty, 0, NULL));
  db_document_t invoice = { .id = 1, .doc_type_id = 1, .date = "2026-12-01", .number = "PUR-0001" };
  ASSERT_TRUE(db_schema_xml(ib, dbInsert, TABLE_DOCUMENTS, &invoice));
  db_posting_revision_t revision = { .document_id = 1 };
  ASSERT_TRUE(db_schema_xml(ib, dbInsert, TABLE_POSTING_REVISIONS, &revision));
  ASSERT_TRUE(send_db_message(ib, dbSave, 0, NULL));
  ASSERT_TRUE(saved);
  destroy_database(ib);
  destroy_database(cfg);
  PASS();
}

int main(void) {
  TEST_START("Ledger conservative exact debt aging");
  test_country("de-2026","DE");test_country("gb-2026","GB");test_country("ie-2026","IE");test_country("nz-2026","NZ");test_country("mt-2026","MT");
  test_exact_bank();
  test_de_allocated_bank_receipt();
  test_exact_bank_country("gb-2026", "GB", "services", "GBP", "120.00", 12000);
  test_exact_bank_country("ie-2026", "IE", "ie_mgmt", "EUR", "123.00", 12300);
  test_exact_bank_country("nz-2026", "NZ", "nz_b2b_tsi", "NZD", "115.00", 11500);
  test_exact_bank_country("mt-2026", "MT", "mt_it_support", "EUR", "118.00", 11800);
  test_cloud_bank_boundary();
  TEST_END();
}
