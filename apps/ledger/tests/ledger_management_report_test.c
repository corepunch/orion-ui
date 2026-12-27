#include "test_framework.h"
#include "test_env.h"
#include "apps/ledger/ledger.h"
#include "apps/ledger/cloud_native.h"
#include "apps/ledger/tests/test_databases.h"
#include <orion/user/file.h>
#include <libxml/parser.h>
#include <libxml/tree.h>
#include <libxml/HTMLparser.h>
#include <libxml/xpath.h>
#ifdef LEDGER_NATIVE_APPWRITE
#include <lua.h>
#include <lualib.h>
#include <lauxlib.h>
static int aw_sha(lua_State *L);
static int aw_id(lua_State *L);
static int aw_parse_xml(lua_State *L);
static int aw_make_xml(lua_State *L);
static const char *report_client;
#endif

// Current native v11 mock commit callback, independent of any file-backed
// database. A second native instance reopens the exact committed bytes.
typedef struct { char *bytes; size_t length; int commits; } report_mock_t;
static ledger_t report_book;
static bool report_commit(void *ctx,const void *bytes,size_t n){
  report_mock_t *m=ctx;char *copy=malloc(n+1);if(!copy)return false;
  memcpy(copy,bytes,n);copy[n]=0;
  if(!strstr(copy,"orion-version=\"11\"")){free(copy);return false;}
  free(m->bytes);m->bytes=copy;m->length=n;m->commits++;return true;
}
static char *report_read(const char *path){
  FILE *fp=fopen(path,"rb");if(!fp)return NULL;
  if(fseek(fp,0,SEEK_END)){fclose(fp);return NULL;}long length=ftell(fp);
  if(length<=0||fseek(fp,0,SEEK_SET)){fclose(fp);return NULL;}
  char *out=malloc((size_t)length+1);if(!out){fclose(fp);return NULL;}
  bool ok=fread(out,1,(size_t)length,fp)==(size_t)length;fclose(fp);
  if(!ok){free(out);return NULL;}out[length]=0;return out;
}
static bool report_html_equals(const char *html,const char *xpath,const char *expected){
  htmlDocPtr doc=htmlReadMemory(html,(int)strlen(html),NULL,NULL,HTML_PARSE_NONET|HTML_PARSE_NOERROR|HTML_PARSE_NOWARNING);
  if(!doc)return false;
  xmlXPathContextPtr ctx=xmlXPathNewContext(doc);
  xmlXPathObjectPtr value=ctx?xmlXPathEvalExpression((const xmlChar*)xpath,ctx):NULL;
  xmlChar *text=value?xmlXPathCastToString(value):NULL;
  bool ok=text&&!strcmp((const char*)text,expected);
  xmlFree(text);if(value)xmlXPathFreeObject(value);if(ctx)xmlXPathFreeContext(ctx);xmlFreeDoc(doc);
  return ok;
}
static bool report_refuse(void *ctx,const void *bytes,size_t n){(void)ctx;(void)bytes;(void)n;return false;}
static int report_sale(const char *date,int64_t minor,const char *kind,bool post){
  database_t *ib=g_ledger->ib;
  const db_doc_type_t *type=(void*)send_db_message(g_ledger->cfg,dbFind,MAKEDWORD(TABLE_DOC_TYPES,ledger_field(g_ledger->cfg,TABLE_DOC_TYPES,"code")),(void*)"sale");
  if(!type)return 0;
  db_document_t d={.doc_type_id=type->id,.counterparty_id=1,.rate=1};
  snprintf(d.date,sizeof(d.date),"%s",date);snprintf(d.supply_date,sizeof(d.supply_date),"%s",date);
  snprintf(d.tax_date,sizeof(d.tax_date),"%s",date);snprintf(d.due_date,sizeof(d.due_date),"%s",date);
  snprintf(d.supply_kind,sizeof(d.supply_kind),"%s",kind);snprintf(d.tax_scheme,sizeof(d.tax_scheme),"ordinary");
  const db_document_t *created=(void*)send_db_message(ib,dbInsert,TABLE_DOCUMENTS,&d);
  if(!created)return 0;int id=created->id;
  db_doc_line_t line={.document_id=id,.item_id=1,.vat_rate_id=1,.quantity=1,.price=(double)minor/100};
  if(!send_db_message(ib,dbInsert,TABLE_DOC_LINES,&line))return 0;
  return !post||ledger_post(ib,g_ledger->cfg,id)?id:0;
}
static result_t report_settings_proc(window_t *win,uint32_t msg,uint32_t wp,void *arg);
static bool report_period(const char *from,const char *to,bool accept){
  window_t *dialog=create_window_from_form(&ledger_report_settings_form,0,0,NULL,report_settings_proc,0,NULL);
  if(!dialog)return false;
  uint32_t result=UINT32_MAX;dialog->userdata2=&result;
  char date[32];set_window_item_text(dialog,ID_REPORT_SETTINGS_DATE_FROM,"%s",ui_format_date(from,date,sizeof(date)));
  set_window_item_text(dialog,ID_REPORT_SETTINGS_DATE_TO,"%s",ui_format_date(to,date,sizeof(date)));
  int cmd=accept?ID_REPORT_SETTINGS_OK:ID_REPORT_SETTINGS_CANCEL;
  window_t *button=get_window_item(dialog,cmd);if(!button){destroy_window(dialog);return false;}
  send_message(dialog,evCommand,MAKEDWORD(cmd,btnClicked),button);
  return result==(accept?1u:0u)&&!is_window(dialog);
}
#ifdef LEDGER_NATIVE_APPWRITE
static bool report_reopen_backend(database_t *ib,const char *profile){
  lua_State *l=luaL_newstate();if(!l)return false;luaL_openlibs(l);
  lua_newtable(l);const luaL_Reg regs[]={{"sha",aw_sha},{"id",aw_id},{"xmlParse",aw_parse_xml},{"xmlMake",aw_make_xml},{NULL,NULL}};
  luaL_setfuncs(l,regs,0);lua_setglobal(l,"transport");
  bool ok=luaL_dofile(l,"share/lua/orion/json.lua")==LUA_OK;
  if(ok){lua_setglobal(l,"json");lua_pushstring(l,report_client);lua_setglobal(l,"rom_client_path");
    lua_pushfstring(l,"%s:Management report fixture",profile);lua_setglobal(l,"rom_book_name");
    ok=luaL_dofile(l,"apps/ledger/tests/appwrite_romashka_rpc.lua")==LUA_OK;}
  if(ok){lua_pop(l,1);lua_getglobal(l,"rom_mock_open");ok=lua_pcall(l,0,1,0)==LUA_OK;}
  if(ok){size_t n=0;const char *bytes=lua_tolstring(l,-1,&n);
    ok=bytes&&db_schema_xml_open_provider(ib,bytes,n,report_refuse,NULL);}
  if(!ok)fprintf(stderr,"[report mocked Functions reopen] %s\n",lua_tostring(l,-1));
  lua_close(l);return ok;
}
#endif
static void report_country(const char*cc,const char*currency){
  char title[160];snprintf(title,sizeof(title),"%s exact management reports, v11 committed reopen and fail-closed output",cc);TEST(title);
  memset(&report_book,0,sizeof(report_book));g_ledger=&report_book;
  snprintf(report_book.configuration,sizeof(report_book.configuration),"%s",cc);
  snprintf(report_book.config_dir,sizeof(report_book.config_dir),"apps/ledger/share/configurations/%s",cc);
  char cfg[512],dir[128],path[512],error[1024];
  snprintf(cfg,sizeof(cfg),"%s/configuration.lua",report_book.config_dir);
  report_book.cfg=ledger_open_configuration("cfg",cfg);ASSERT_NOT_NULL(report_book.cfg);
  report_book.ib=create_database_with_schema("ib","ledger_ib",ledger_cloud_book_schema(),"");ASSERT_NOT_NULL(report_book.ib);
  report_mock_t mock={0};
  const char *country=!strncmp(cc,"gb",2)?"GB":!strncmp(cc,"ie",2)?"IE":!strncmp(cc,"nz",2)?"NZ":"MT";
  const char *kind=!strcmp(country,"GB")?"services":!strcmp(country,"IE")?"ie_mgmt":!strcmp(country,"NZ")?"nz_b2b_tsi":"mt_it_support";
  const char *orgvat=!strcmp(country,"GB")?"GB999999973":!strcmp(country,"IE")?"IE0000001A":!strcmp(country,"NZ")?"NZ000000001":"MT12345678";
  const char *partyvat=!strcmp(country,"GB")?"GB999999957":!strcmp(country,"IE")?"IE0000001B":!strcmp(country,"NZ")?"NZ000000002":"MT87654321";
  const char *reg=!strcmp(country,"MT")?"article10":"vat";
#ifdef LEDGER_NATIVE_APPWRITE
  if(report_client){
    ASSERT_TRUE(report_reopen_backend(report_book.ib,cc));
    register_database("cfg",report_book.cfg);register_database("ib",report_book.ib);
    ASSERT_TRUE(ledger_script_open(report_book.config_dir,NULL));
  } else
#endif
  {
  char seed[2048];
  snprintf(seed,sizeof(seed),"<ib orion-version=\"11\"><organizations><organization id=\"1\" name=\"QA Reports only\" country_code=\"%s\" vat_id=\"%s\" registration_kind=\"%s\" address=\"QA Synthetic Address\" vat_verified_on=\"2026-10-01\" vat_verification_reference=\"SYNTHETIC\"/></organizations><counterparties><counterparty id=\"1\" name=\"QA Synthetic customer\" country_code=\"%s\" vat_id=\"%s\" registration_kind=\"%s\" address=\"QA Synthetic Address\" vat_verified_on=\"2026-10-01\" vat_verification_reference=\"SYNTHETIC\"/></counterparties><items><item id=\"1\" name=\"QA Service\" sku=\"QA-SERVICE\" unit_id=\"1\" vat_rate_id=\"1\" kind=\"service\"/></items></ib>",country,orgvat,reg,country,partyvat,reg);
  ASSERT_TRUE(db_schema_xml_open_provider(report_book.ib,seed,strlen(seed),report_commit,&mock));
  register_database("cfg",report_book.cfg);register_database("ib",report_book.ib);
  ASSERT_TRUE(ledger_script_open(report_book.config_dir,NULL));
  ASSERT_TRUE(ledger_apply_extensions(report_book.ib,report_book.cfg));
  int first=report_sale("2027-01-03",4001,kind,true);
  int second=report_sale("2027-02-04",10003,kind,true);
  ASSERT(first&&second,"native posted exact journals");
  ASSERT_TRUE(report_sale("2027-04-04",7000,kind,true));
  ASSERT_TRUE(report_sale("2027-02-05",9900,kind,false));
  ASSERT_TRUE(ledger_close_through(report_book.ib,"2027-01-31"));
  int reversal=ledger_reverse_posting(report_book.ib,report_book.cfg,second,"2027-03-01","QA accounting reversal");
  ASSERT_TRUE(reversal);
  ASSERT_TRUE(send_db_message(report_book.ib,dbSave,0,NULL));
  ASSERT(mock.commits>0&&mock.bytes,"current v11 committed native bytes");
  const char *capture=getenv("LEDGER_REPORT_CAPTURE_DIR");
  if(capture){snprintf(path,sizeof(path),"%s/%s.xml",capture,cc);ASSERT_TRUE(file_write_new(path,mock.bytes,mock.length));}
  database_t *prior=report_book.ib;report_book.ib=create_database_with_schema("ib","ledger_ib",ledger_cloud_book_schema(),"");
  ASSERT_TRUE(db_schema_xml_open_provider(report_book.ib,mock.bytes,mock.length,report_refuse,NULL));
  register_database("ib",report_book.ib);database_discard_on_destroy(prior);destroy_database(prior);
  }
  ASSERT(!report_book.ib->source_path[0]&&!report_book.ib->dirty,"committed online provider, not an editable local file");
  ASSERT_TRUE(ledger_report_session_start(report_book.ib,report_book.cfg));
  ledger_build_reports(report_book.ib,report_book.cfg);
  ASSERT(!report_book.ib->dirty&&!send_db_message(report_book.ib,dbFind,TABLE_REPORT_SETTINGS,(void*)(intptr_t)1),"initial cloud reports must not insert persistent view settings");
  ASSERT_TRUE(report_period("2027-02-01","2027-02-28",true));
  ASSERT_TRUE(report_period("2027-04-01","2027-04-30",false));
  const db_report_setting_t *chosen=ledger_report_settings(report_book.ib,report_book.cfg);
  ASSERT(chosen&&!strcmp(chosen->date_from,"2027-02-01")&&!strcmp(chosen->date_to,"2027-02-28")&&!report_book.ib->dirty,"native OK changes view only; Cancel keeps date range");
  ASSERT_TRUE(ledger_test_directory(dir,sizeof(dir)));
  int saved=mock.commits;
  const char *opening=!strcmp(country,"GB")?"48.01":!strcmp(country,"IE")?"49.21":!strcmp(country,"NZ")?"46.01":"47.21";
  const char *turnover=!strcmp(country,"GB")?"120.04":!strcmp(country,"IE")?"123.04":!strcmp(country,"NZ")?"115.03":"118.04";
  const char *closing=!strcmp(country,"GB")?"168.05":!strcmp(country,"IE")?"172.25":!strcmp(country,"NZ")?"161.04":"165.25";
  for(int form=5;form<=6;form++){
    snprintf(path,sizeof(path),"%s/%d.html",dir,form);
    ASSERT(ledger_preview_report_to(form,path,error,sizeof(error)),error);
    char *html=report_read(path);ASSERT_NOT_NULL(html);
    ASSERT(strstr(html,currency)&&strstr(html,"2027-01-31")&&strstr(html,"2027-02-28"),"period and profile currency");
    ASSERT(strstr(html,turnover)&&!strstr(html,"99.00")&&!strstr(html,"70.00"),"period turnover, no draft or future movement");
    if(form==5){
      const char *numbers[]={opening,opening,turnover,turnover,closing,closing};
      for(int col=0;col<6;col++){char query[128];snprintf(query,sizeof(query),"string(//tfoot/tr/td[%d])",col+2);
        ASSERT(report_html_equals(html,query,numbers[col]),"actual table totals match independent debit and credit oracle");}
    }
    if(form==6){
      ASSERT(report_html_equals(html,"string(//tfoot/tr/td[2])",turnover),"journal signed turnover");
      ASSERT(report_html_equals(html,"string(count(//tbody/tr))","2"),"one exact source invoice, two rows; no draft/opening or future records");
      ASSERT(strstr(html,"retained entry #")&&!strstr(html,"Reversed by"),"exact evidence IDs and cutoff-aware reversal");
    }
    ASSERT_FALSE(ledger_preview_report_to(form,path,error,sizeof(error)));
    char *again=report_read(path);ASSERT(again&&!strcmp(again,html),"no-replace original retained");free(again);free(html);
  }
  ASSERT(!report_book.ib->dirty&&mock.commits==saved,"read-only reports did not mutate or publish the book");
  ASSERT_TRUE(report_period("2027-03-01","2027-03-31",true));
  ASSERT(!report_book.ib->dirty&&!send_db_message(report_book.ib,dbFind,TABLE_REPORT_SETTINGS,(void*)(intptr_t)1),"second native period selection is session-only");
  snprintf(path,sizeof(path),"%s/reversal.html",dir);
  ASSERT(ledger_preview_report_to(6,path,error,sizeof(error)),error);
  char *html=report_read(path);ASSERT(html&&strstr(html,"Reverses document #")&&strstr(html,turnover),"later reversal references posted source");free(html);
  snprintf(path,sizeof(path),"%s/march-balance.html",dir);
  ASSERT(ledger_preview_report_to(5,path,error,sizeof(error)),error);
  html=report_read(path);ASSERT(html&&strstr(html,closing)&&strstr(html,opening),"March opening/closing exact");free(html);
  // A deliberately corrupted mock-provider view cannot publish another report.
  result_node_t *entries=(void*)send_db_message(report_book.ib,dbFetch,MAKEDWORD(TABLE_ENTRIES,0),NULL);ASSERT_NOT_NULL(entries);
  db_entry_t original=**(db_entry_t**)entries->data,corrupt=original;free_result_list(entries);corrupt.amount_minor++;
  ASSERT_TRUE(db_schema_xml(report_book.ib,dbUpdate,TABLE_ENTRIES,&corrupt));
  snprintf(path,sizeof(path),"%s/refused.html",dir);
  ASSERT_FALSE(ledger_preview_report_to(5,path,error,sizeof(error)));
  ASSERT(!report_read(path),"corrupt evidence must not create output");
  ASSERT_TRUE(db_schema_xml(report_book.ib,dbUpdate,TABLE_ENTRIES,&original));
  corrupt.exact_money=false;corrupt.amount_minor=0;corrupt.amount=original.amount;
  ASSERT_TRUE(db_schema_xml(report_book.ib,dbUpdate,TABLE_ENTRIES,&corrupt));
  ASSERT_FALSE(ledger_preview_report_to(6,path,error,sizeof(error)));
  ASSERT(!report_read(path),"non-current cents must never be inferred");
  ASSERT_TRUE(db_schema_xml(report_book.ib,dbUpdate,TABLE_ENTRIES,&original));
  for(int mode=0;mode<9;mode++){
    corrupt=original;
    switch(mode){
      case 0:corrupt.source_line=1;break;
      case 1:corrupt.source_inactive=true;break;
      case 2:snprintf(corrupt.source_period,sizeof(corrupt.source_period),"2027-01-03");break;
      case 3:corrupt.source_amount_exact=true;break;
      case 4:corrupt.debit_quantity_set=true;break;
      case 5:corrupt.credit_quantity_milli=1;break;
      case 6:corrupt.source_currencies_set=true;break;
      case 7:corrupt.debit_currency_amount=1;break;
      case 8:corrupt.credit_currency_amount=-1;break;
    }
    ASSERT_TRUE(db_schema_xml(report_book.ib,dbUpdate,TABLE_ENTRIES,&corrupt));
    ASSERT_FALSE(ledger_preview_report_to(5,path,error,sizeof(error)));
    ASSERT_FALSE(ledger_preview_report_to(6,path,error,sizeof(error)));
    ASSERT(!report_read(path),"unretained non-neutral source/side metadata must not escape");
    ASSERT_TRUE(db_schema_xml(report_book.ib,dbUpdate,TABLE_ENTRIES,&original));
  }
  const result_node_t *snapshots=(void*)send_db_message(report_book.ib,dbFetch,MAKEDWORD(TABLE_REVISION_ENTRIES,0),NULL);ASSERT_NOT_NULL(snapshots);
  int missing=(*(db_revision_entry_t**)snapshots->data)->id;free_result_list((void*)snapshots);
  ASSERT_TRUE(db_schema_xml(report_book.ib,dbDelete,TABLE_REVISION_ENTRIES,(void*)(intptr_t)missing));
  ASSERT_FALSE(ledger_preview_report_to(5,path,error,sizeof(error)));
  ASSERT_FALSE(ledger_preview_report_to(6,path,error,sizeof(error)));
  ASSERT(!report_read(path),"missing immutable captured entry must not create output");
  ledger_script_close();database_discard_on_destroy(report_book.ib);destroy_database(report_book.ib);destroy_database(report_book.cfg);
  free(mock.bytes);g_ledger=NULL;PASS();
}
// Author only disposable native postings in a fresh fixture, then render the
// identical persisted v11 bytes through the current online provider schema.
static int bank_report_invoice(const char *code,int party,const char *date,const char *kind,bool post){
  const db_doc_type_t *type=(void*)send_db_message(g_ledger->cfg,dbFind,MAKEDWORD(TABLE_DOC_TYPES,ledger_field(g_ledger->cfg,TABLE_DOC_TYPES,"code")),(void*)code);
  if(!type)return 0;
  db_document_t d={.doc_type_id=type->id,.counterparty_id=party,.rate=1};
  snprintf(d.date,sizeof(d.date),"%s",date);snprintf(d.supply_date,sizeof(d.supply_date),"%s",date);
  snprintf(d.tax_date,sizeof(d.tax_date),"%s",date);snprintf(d.due_date,sizeof(d.due_date),"%s",date);
  snprintf(d.supply_kind,sizeof(d.supply_kind),"%s",kind);snprintf(d.tax_scheme,sizeof(d.tax_scheme),"ordinary");
  const db_document_t *row=(void*)send_db_message(g_ledger->ib,dbInsert,TABLE_DOCUMENTS,&d);
  if(!row)return 0;int id=row->id;
  db_doc_line_t line={.document_id=id,.item_id=1,.vat_rate_id=1,.quantity=1,.price=100};
  if(!send_db_message(g_ledger->ib,dbInsert,TABLE_DOC_LINES,&line))return 0;
  return !post||ledger_post(g_ledger->ib,g_ledger->cfg,id)?id:0;
}
static int bank_report_payment(const char *code,int party,int invoice,const char *date,const char *key,const char *amount){
  const db_doc_type_t *type=(void*)send_db_message(g_ledger->cfg,dbFind,MAKEDWORD(TABLE_DOC_TYPES,ledger_field(g_ledger->cfg,TABLE_DOC_TYPES,"code")),(void*)code);
  if(!type)return 0;
  db_document_t d={.doc_type_id=type->id,.counterparty_id=party,.bank_account_id=1};
  snprintf(d.date,sizeof(d.date),"%s",date);snprintf(d.bank_transaction,sizeof(d.bank_transaction),"%s",key);
  snprintf(d.bank_amount,sizeof(d.bank_amount),"%s",amount);
  const db_document_t *row=(void*)send_db_message(g_ledger->ib,dbInsert,TABLE_DOCUMENTS,&d);
  if(!row)return 0;int id=row->id;
  db_bank_allocation_t a={.document_id=id,.invoice_id=invoice};snprintf(a.amount,sizeof(a.amount),"%s",amount);
  return send_db_message(g_ledger->ib,dbInsert,TABLE_BANK_ALLOCATIONS,&a)&&ledger_post(g_ledger->ib,g_ledger->cfg,id)?id:0;
}
static bool bank_report_html(int form,const char *dir,const char *name,const char *open,const char *receipts,const char *payments,const char *close,const char *rows,const char *balance,bool reversal){
  char path[512],error[1024];snprintf(path,sizeof(path),"%s/%s.html",dir,name);
  if(!ledger_preview_report_to(form,path,error,sizeof(error))){fprintf(stderr,"Bank report: %s\n",error);return false;}
  char *html=report_read(path);bool ok=html&&report_html_equals(html,"string(//*[@id='opening'])",open)&&
    report_html_equals(html,"string(//*[@id='receipts'])",receipts)&&report_html_equals(html,"string(//*[@id='payments'])",payments)&&
    report_html_equals(html,"string(//*[@id='closing'])",close)&&report_html_equals(html,"string(count(//tbody/tr))",rows)&&
    (!balance||report_html_equals(html,"string(//tbody/tr[last()]/td[8])",balance))&&
    (!!strstr(html,"Reverses document #")==reversal)&&(!strcmp(rows,"0")||strstr(html,"retained entry #"));
  free(html);return ok;
}
static result_t camt053_preview_proc(window_t *win,uint32_t msg,uint32_t wp,void *arg);
static void bank_statement_line(char line[1024],const char *currency,const char *direction,const char *amount,
                                const char *date,const char *reference,const char *entry){
  snprintf(line,1024,
    "<Ntry><NtryRef>%s</NtryRef><Amt Ccy=\"%s\">%s</Amt><CdtDbtInd>%s</CdtDbtInd><Sts><Cd>BOOK</Cd></Sts>"
    "<BookgDt><Dt>%s</Dt></BookgDt><AcctSvcrRef>%s</AcctSvcrRef><BkTxCd><Prtry><Cd>QA</Cd></Prtry></BkTxCd>"
    "<NtryDtls><TxDtls><Refs><AcctSvcrRef>%s</AcctSvcrRef></Refs><AmtDtls><TxAmt><Amt Ccy=\"%s\">%s</Amt>"
    "</TxAmt></AmtDtls></TxDtls></NtryDtls></Ntry>",entry,currency,amount,direction,date,reference,reference,currency,amount);
}

enum bank_variation { EXACT_BANK, WRONG_DAY, WRONG_AMOUNT, WRONG_OPEN, PART_DAY, ALIAS_ONLY, OMIT_PAYMENT };
static void bank_match_statement(char xml[4096],const char *country,const char *iban,enum bank_variation variation){
  bool de=!strcmp(country,"DE"),receipt_only=de||variation==OMIT_PAYMENT;
  const char *ccy=!strcmp(country,"GB")?"GBP":"EUR";
  char receipt[1024],payment[1024]="";
  bank_statement_line(receipt,ccy,"CRDT",variation==WRONG_AMOUNT?"20.04":"20.03",
      variation==WRONG_DAY?"2027-02-06":"2027-02-04",
      variation==ALIAS_ONLY?"OTHER":"QA-PERIOD-RECEIPT","QA-PERIOD-RECEIPT");
  if(!receipt_only)bank_statement_line(payment,ccy,"DBIT","10.07","2027-02-05","QA-PERIOD-PAYMENT","QA2");
  bool extra_cent=variation==WRONG_AMOUNT||variation==WRONG_OPEN;
  snprintf(xml,4096,
    "<Document xmlns=\"urn:iso:std:iso:20022:tech:xsd:camt.053.001.08\"><BkToCstmrStmt>"
    "<GrpHdr><MsgId>QA-MATCH-%s</MsgId><CreDtTm>2027-03-01T10:00:00Z</CreDtTm></GrpHdr>"
    "<Stmt><Id>QA-POSTED</Id><FrToDt><FrDtTm>2027-02-01T%sZ</FrDtTm><ToDtTm>2027-02-28T23:59:59Z</ToDtTm></FrToDt>"
    "<Acct><Id><IBAN>%s</IBAN></Id><Ccy>%s</Ccy></Acct>"
    "<Bal><Tp><CdOrPrtry><Cd>OPBD</Cd></CdOrPrtry></Tp><Amt Ccy=\"%s\">%s</Amt><CdtDbtInd>CRDT</CdtDbtInd><Dt><Dt>2027-01-31</Dt></Dt></Bal>"
    "<Bal><Tp><CdOrPrtry><Cd>CLBD</Cd></CdOrPrtry></Tp><Amt Ccy=\"%s\">%s</Amt><CdtDbtInd>CRDT</CdtDbtInd><Dt><Dt>2027-02-28</Dt></Dt></Bal>"
    "%s%s</Stmt></BkToCstmrStmt></Document>",country,variation==PART_DAY?"12:00:00":"00:00:00",iban,ccy,ccy,
    variation==WRONG_OPEN?"40.02":"40.01",ccy,receipt_only?(extra_cent?"60.05":"60.04"):(extra_cent?"49.98":"49.97"),
    receipt,payment);
}

static void bank_report_country(const char *cc,const char *country,const char *orgvat,const char *partyvat,const char *supplier_vat,const char *kind){
  char title[160];snprintf(title,sizeof(title),"%s exact bank GL report: native allocated movements, receipt/payment/reversal, idle period and online reopen",cc);TEST(title);
  memset(&report_book,0,sizeof(report_book));g_ledger=&report_book;
  bool de=!strcmp(country,"DE");int form=de?11:7;
  snprintf(report_book.configuration,sizeof(report_book.configuration),"%s",cc);
  snprintf(report_book.config_dir,sizeof(report_book.config_dir),"apps/ledger/share/configurations/%s",cc);
  char cfg[512],dir[128],path[512],error[1024],before[512],after[512],seed[4096];
  snprintf(cfg,sizeof(cfg),"%s/configuration.lua",report_book.config_dir);
  report_book.cfg=ledger_test_writable_seed("cfg","db_schema_xml",&ledger_cfg_schema,cfg);ASSERT_NOT_NULL(report_book.cfg);
  ASSERT_TRUE(ledger_test_directory(dir,sizeof(dir)));
  snprintf(path,sizeof(path),"%s/seed.xml",dir);
  const char *test_iban=de?"DE36000000000000000000":!strcmp(country,"GB")?"GB56ZZZZ00000000000000":
    !strcmp(country,"IE")?"IE29ZZZZ00000000000000":!strcmp(country,"MT")?"MT91ZZZZ000000000000000000000AZ":"QA-OWN-BANK";
  const char *reg=!strcmp(country,"MT")?"article10":"vat";
  snprintf(seed,sizeof(seed),"<ib orion-version=\"11\"><organizations><organization id=\"1\" name=\"QA Bank &amp; Reports\" country_code=\"%s\" vat_id=\"%s\" registration_kind=\"%s\" address=\"QA Synthetic Address\" legal_details=\"Synthetic registration\" vat_verified_on=\"2026-10-01\" vat_verification_reference=\"SYNTHETIC\"/></organizations><counterparties><counterparty id=\"1\" name=\"QA Synthetic customer\" country_code=\"%s\" vat_id=\"%s\" registration_kind=\"%s\" address=\"QA Synthetic Address\" vat_verified_on=\"2026-10-01\" vat_verification_reference=\"SYNTHETIC\"/><counterparty id=\"2\" name=\"QA Synthetic supplier\" country_code=\"%s\" vat_id=\"%s\" registration_kind=\"%s\" address=\"QA Synthetic Address\" vat_verified_on=\"2026-10-01\" vat_verification_reference=\"SYNTHETIC\"/></counterparties><items><item id=\"1\" name=\"QA Service\" sku=\"QA-SERVICE\" unit_id=\"%d\" vat_rate_id=\"1\" kind=\"service\"/></items><bank_accounts><bank_account id=\"1\" organization_id=\"1\" number=\"%s\"/></bank_accounts></ib>",country,orgvat,reg,country,partyvat,reg,country,supplier_vat,reg,de?4:1,test_iban);
  ASSERT_TRUE(file_write_new(path,seed,strlen(seed)));
  report_book.ib=ledger_test_infobase(path);ASSERT_NOT_NULL(report_book.ib);
  register_database("cfg",report_book.cfg);register_database("ib",report_book.ib);
  snprintf(report_book.data_dir,sizeof(report_book.data_dir),"%s",report_book.ib->source_path);
  char *slash=strrchr(report_book.data_dir,'/');ASSERT_NOT_NULL(slash);*slash=0;
  ASSERT_TRUE(ledger_script_open(report_book.config_dir,report_book.data_dir));
  ASSERT_TRUE(ledger_apply_extensions(report_book.ib,report_book.cfg));
  int sale=bank_report_invoice(de?"outgoing_invoice":"sale",1,"2027-01-03",kind,true);
  ASSERT_TRUE(sale);
  if(de){db_issued_original_t original;ASSERT(ledger_original_issue(sale,9,&original,error,sizeof(error)),error);}
  const char *receive=de?"bank_in_allocated":"bank_in";
  int first=bank_report_payment(receive,1,sale,"2027-01-04","QA-OPENING-RECEIPT","40.01");ASSERT_TRUE(first);
  int second=bank_report_payment(receive,1,sale,"2027-02-04","QA-PERIOD-RECEIPT","20.03");ASSERT_TRUE(second);
  int payment=0;
  if(!de){int purchase=bank_report_invoice("purchase",2,"2027-01-05",kind,true);ASSERT_TRUE(purchase);
    payment=bank_report_payment("bank_out",2,purchase,"2027-02-05","QA-PERIOD-PAYMENT","10.07");ASSERT_TRUE(payment);}
  ASSERT_TRUE(bank_report_invoice(de?"outgoing_invoice":"sale",1,"2027-02-06",kind,false));
  // Close only after removing the open draft from the historical close range.
  ASSERT_TRUE(ledger_close_through(report_book.ib,"2027-01-31"));
  char statement[4096];
  ledger_camt053_preview_t *preview=NULL;
  if(strcmp(country,"NZ")){
    preview=calloc(1,sizeof(*preview));ASSERT_NOT_NULL(preview);
    for(int v=WRONG_DAY;v<=(de?ALIAS_ONLY:OMIT_PAYMENT);v++){
      bank_match_statement(statement,country,test_iban,v);
      ASSERT_FALSE(ledger_camt053_review(report_book.ib,report_book.cfg,statement,strlen(statement),preview,error,sizeof(error)));
      ASSERT(!preview->ledger_matched&&!preview->count&&strstr(error,"already exists"),"overlap requires a complete exact ledger match");
    }
    bank_match_statement(statement,country,test_iban,EXACT_BANK);
    ASSERT(ledger_camt053_review(report_book.ib,report_book.cfg,statement,strlen(statement),preview,error,sizeof(error)),error);
    ASSERT(preview->ledger_matched&&preview->count==(de?1u:2u),"all booked movements accounted for");
    ASSERT(preview->entries[0].document_id==second&&preview->entries[0].revision_id>0,"receipt linked to retained posting");
    if(!de)ASSERT(preview->entries[1].document_id==payment&&preview->entries[1].revision_id>0,"payment linked to retained posting");
    char *text=ledger_camt053_text(preview);ASSERT_NOT_NULL(text);
    ASSERT(strstr(text,"QA-PERIOD-RECEIPT")&&strstr(text,"Posting revision #")&&strstr(text,"match the Bank Ledger")&&
           (de||strstr(text,"QA-PERIOD-PAYMENT")),"full comparison has bank references and retained posting IDs");
    struct {const char *summary,*details;} state={"QA-POSTED",text};
    window_t *dialog=create_window_from_form(&ledger_camt053_preview_form,0,0,NULL,camt053_preview_proc,0,&state);
    ASSERT_NOT_NULL(dialog);
    uint32_t result=UINT32_MAX;dialog->userdata2=&result;
    char visible[2048]={0};
    send_message(get_window_item(dialog,ID_CAMT053_PREVIEW_DETAILS),edGetText,sizeof(visible),visible);
    ASSERT_STR_EQUAL(visible,text);
    send_message(dialog,evCommand,MAKEDWORD(ID_CAMT053_PREVIEW_CLOSE,btnClicked),NULL);
    ASSERT(result==0&&!is_window(dialog),"comparison dialog closes without posting");
    free(text);
    const char *dest=getenv("LEDGER_BANK_MATCH_CAPTURE_DIR");
    if(dest){
      snprintf(path,sizeof(path),"%s/%s-match-book.xml",dest,cc);ASSERT_TRUE(db_schema_xml_export_copy(report_book.ib,path));
      snprintf(path,sizeof(path),"%s/%s-match-statement.xml",dest,cc);ASSERT_TRUE(file_write_new(path,statement,strlen(statement)));
    }
  }
  ASSERT_TRUE(ledger_reverse_posting(report_book.ib,report_book.cfg,second,"2027-03-01","QA later bank reversal"));
  if(preview){
    ASSERT_FALSE(ledger_camt053_review(report_book.ib,report_book.cfg,statement,strlen(statement),preview,error,sizeof(error)));
    ASSERT(!preview->count&&!preview->ledger_matched,"later reversal invalidates a current comparison");
    free(preview);
  }
  ASSERT_TRUE(send_db_message(report_book.ib,dbSave,0,NULL));
  char *bytes=report_read(report_book.ib->source_path);ASSERT_NOT_NULL(bytes);
  const char *capture=getenv("LEDGER_BANK_REPORT_CAPTURE_DIR");
  if(capture){snprintf(path,sizeof(path),"%s/%s.xml",capture,cc);ASSERT_TRUE(file_write_new(path,bytes,strlen(bytes)));}
  database_t *prior=report_book.ib;
  report_book.ib=create_database_with_schema("ib","ledger_ib",ledger_cloud_book_schema(),"");ASSERT_NOT_NULL(report_book.ib);
  ASSERT_TRUE(db_schema_xml_open_provider(report_book.ib,bytes,strlen(bytes),report_refuse,NULL));
  register_database("ib",report_book.ib);database_discard_on_destroy(prior);destroy_database(prior);
  ledger_script_close();report_book.data_dir[0]=0;ASSERT_TRUE(ledger_script_open(report_book.config_dir,NULL));
  ASSERT_TRUE(ledger_report_session_start(report_book.ib,report_book.cfg));
  snprintf(before,sizeof(before),"%s/before.xml",dir);snprintf(after,sizeof(after),"%s/after.xml",dir);
  ASSERT_TRUE(db_schema_xml_export_copy(report_book.ib,before));
  ASSERT_TRUE(report_period("2027-02-01","2027-02-28",true));
  ASSERT_TRUE(bank_report_html(form,dir,"feb","40.01","20.03",de?"0.00":"10.07",de?"60.04":"49.97",de?"1":"2",de?"60.04":"49.97",false));
  if(de){
    // Exercise the new forms against a multi-period native book. Historical
    // reports must not disclose a later reversal or include the open draft.
    snprintf(path,sizeof(path),"%s/de-balance.html",dir);
    ASSERT(ledger_preview_report_to(12,path,error,sizeof(error)),error);
    char *html=report_read(path);ASSERT_NOT_NULL(html);
    ASSERT(report_html_equals(html,"string(//tfoot/tr/td[4])","20.03")&&
           report_html_equals(html,"string(//tfoot/tr/td[5])","20.03"),"DE exact turnover agrees on both sides");
    free(html);
    snprintf(path,sizeof(path),"%s/de-journal.html",dir);
    ASSERT(ledger_preview_report_to(13,path,error,sizeof(error)),error);
    html=report_read(path);ASSERT_NOT_NULL(html);
    ASSERT(report_html_equals(html,"string(count(//tbody/tr))","1")&&!strstr(html,"Storniert durch"),
           "DE journal omits drafts and future reversals");
    free(html);
  }
  ASSERT_TRUE(report_period("2027-03-01","2027-03-31",true));
  ASSERT_TRUE(bank_report_html(form,dir,"mar",de?"60.04":"49.97","0.00","20.03",de?"40.01":"29.94","1",de?"40.01":"29.94",true));
  if(de){
    snprintf(path,sizeof(path),"%s/de-reversal.html",dir);
    ASSERT(ledger_preview_report_to(13,path,error,sizeof(error)),error);
    char *html=report_read(path);ASSERT_NOT_NULL(html);
    ASSERT(strstr(html,"Storno von Beleg #")&&strstr(html,"20.03"),"DE reversal identifies the original");
    free(html);
  }
  ASSERT_TRUE(report_period("2027-04-01","2027-04-30",true));
  ASSERT_TRUE(bank_report_html(form,dir,"idle",de?"40.01":"29.94","0.00","0.00",de?"40.01":"29.94","0",NULL,false));
  ASSERT_TRUE(db_schema_xml_export_copy(report_book.ib,after));
  char *a=report_read(before),*b=report_read(after);ASSERT(a&&b&&!strcmp(a,b)&&!report_book.ib->dirty,"native online report selection/export leaves all persisted rows identical");free(a);free(b);free(bytes);
  // Corrupt current retained amount and unsupported role, independently.
  result_node_t *entries=(void*)send_db_message(report_book.ib,dbFetch,MAKEDWORD(TABLE_ENTRIES,ledger_field(report_book.ib,TABLE_ENTRIES,"document_id")),(void*)(intptr_t)first);
  ASSERT_NOT_NULL(entries);db_entry_t original=**(db_entry_t**)entries->data,corrupt=original;free_result_list(entries);corrupt.amount_minor++;
  snprintf(path,sizeof(path),"%s/refused.html",dir);
  ASSERT_TRUE(db_schema_xml(report_book.ib,dbUpdate,TABLE_ENTRIES,&corrupt));
  ASSERT_FALSE(ledger_preview_report_to(form,path,error,sizeof(error)));ASSERT_FALSE(report_read(path));
  if(de){
    ASSERT_FALSE(ledger_preview_report_to(12,path,error,sizeof(error)));ASSERT_FALSE(report_read(path));
    ASSERT_FALSE(ledger_preview_report_to(13,path,error,sizeof(error)));ASSERT_FALSE(report_read(path));
  }
  ASSERT_TRUE(db_schema_xml(report_book.ib,dbUpdate,TABLE_ENTRIES,&original));
  corrupt=original;corrupt.exact_money=false;corrupt.amount_minor=0;
  ASSERT_TRUE(db_schema_xml(report_book.ib,dbUpdate,TABLE_ENTRIES,&corrupt));
  ASSERT_FALSE(ledger_preview_report_to(form,path,error,sizeof(error)));ASSERT_FALSE(report_read(path));
  ASSERT_TRUE(db_schema_xml(report_book.ib,dbUpdate,TABLE_ENTRIES,&original));
  corrupt=original;corrupt.currency_id=1;corrupt.currency_amount=1;
  ASSERT_TRUE(db_schema_xml(report_book.ib,dbUpdate,TABLE_ENTRIES,&corrupt));
  ASSERT_FALSE(ledger_preview_report_to(form,path,error,sizeof(error)));ASSERT_FALSE(report_read(path));
  ASSERT_TRUE(db_schema_xml(report_book.ib,dbUpdate,TABLE_ENTRIES,&original));
  corrupt=original;corrupt.source_currencies_set=true;ASSERT_TRUE(db_schema_xml(report_book.ib,dbUpdate,TABLE_ENTRIES,&corrupt));
  ASSERT_FALSE(ledger_preview_report_to(form,path,error,sizeof(error)));ASSERT_FALSE(report_read(path));
  ASSERT_TRUE(db_schema_xml(report_book.ib,dbUpdate,TABLE_ENTRIES,&original));
  const db_setting_t *settings=(void*)send_db_message(report_book.cfg,dbFind,TABLE_SETTINGS,(void*)(intptr_t)1);ASSERT_NOT_NULL(settings);
  db_setting_t wrong=*settings;wrong.bank_account_id=de?8:2;
  // The configuration is read-only in normal use; test the runtime guard
  // against a deliberately malformed synthetic configuration record.
  ASSERT_TRUE(db_schema_xml(report_book.cfg,dbUpdate,TABLE_SETTINGS,&wrong));
  ASSERT_FALSE(ledger_preview_report_to(form,path,error,sizeof(error)));ASSERT_FALSE(report_read(path));
  ledger_script_close();database_discard_on_destroy(report_book.ib);destroy_database(report_book.ib);destroy_database(report_book.cfg);g_ledger=NULL;PASS();
}
int main(int argc,char **argv){
  TEST_START("Ledger exact internal management reports");
  test_env_init();ui_set_language("en");
  DB_CLASS(db_schema_xml);DB_CLASS(ledger_ib);
#ifdef LEDGER_NATIVE_APPWRITE
  if(argc==4&&!strcmp(argv[1],"--normalized-reopen")){
    report_client=argv[2];const char *cc=argv[3];
    if(strcmp(cc,"gb-2026")&&strcmp(cc,"ie-2026")&&strcmp(cc,"nz-2026")&&strcmp(cc,"mt-2026"))return 2;
    report_country(cc,!strcmp(cc,"gb-2026")?"GBP":!strcmp(cc,"nz-2026")?"NZD":"EUR");
  } else
#endif
  {
    if(argc!=1)return 2;
    report_country("gb-2026","GBP");report_country("ie-2026","EUR");report_country("nz-2026","NZD");report_country("mt-2026","EUR");
    bank_report_country("de-2026","DE","DE123456789","DE234567890","DE345678901","services");
    bank_report_country("gb-2026","GB","GB999999973","GB999999957","GB999999982","services");
    bank_report_country("ie-2026","IE","IE0000001A","IE0000001B","IE0000001C","ie_mgmt");
    bank_report_country("nz-2026","NZ","NZ000000001","NZ000000002","NZ000000003","nz_b2b_tsi");
    bank_report_country("mt-2026","MT","MT12345678","MT87654321","MT12348765","mt_it_support");
  }
  test_env_shutdown();
  TEST_END();
}
