#include "test_framework.h"
#include "test_env.h"
#include "apps/ledger/ledger.h"
#include <orion/user/file.h>
#ifndef _WIN32
#include <unistd.h>
#endif
#include "apps/ledger/tests/test_databases.h"

#define CAMT_ROOT "<Document xmlns=\"urn:iso:std:iso:20022:tech:xsd:camt.053.001.08\">"
#define CAMT_HEAD "<BkToCstmrStmt><GrpHdr><MsgId>QA-MSG</MsgId><CreDtTm>2027-02-01T10:00:00+01:00</CreDtTm></GrpHdr><Stmt><Id>QA-STATEMENT</Id><FrToDt><FrDtTm>2027-01-01T00:00:00+01:00</FrDtTm><ToDtTm>2027-01-31T23:59:59+01:00</ToDtTm></FrToDt><Acct><Id><IBAN>DE36000000000000000000</IBAN></Id><Ccy>EUR</Ccy></Acct>"
#define CAMT_BAL "<Bal><Tp><CdOrPrtry><Cd>OPBD</Cd></CdOrPrtry></Tp><Amt Ccy=\"EUR\">20.01</Amt><CdtDbtInd>DBIT</CdtDbtInd><Dt><Dt>2026-12-31</Dt></Dt></Bal><Bal><Tp><CdOrPrtry><Cd>CLBD</Cd></CdOrPrtry></Tp><Amt Ccy=\"EUR\">63.35</Amt><CdtDbtInd>CRDT</CdtDbtInd><Dt><Dt>2027-01-31</Dt></Dt></Bal>"
#define CAMT_SUM "<TxsSummry><TtlNtries><NbOfNtries>3</NbOfNtries><Sum>163.56</Sum><TtlNetNtry><Amt>83.36</Amt><CdtDbtInd>CRDT</CdtDbtInd></TtlNetNtry></TtlNtries><TtlCdtNtries><NbOfNtries>2</NbOfNtries><Sum>123.46</Sum></TtlCdtNtries><TtlDbtNtries><NbOfNtries>1</NbOfNtries><Sum>40.10</Sum></TtlDbtNtries></TxsSummry>"
#define NTRY_HEAD(ref,amount,dir,date) "<Ntry><NtryRef>" ref "</NtryRef><Amt Ccy=\"EUR\">" amount "</Amt><CdtDbtInd>" dir "</CdtDbtInd><Sts><Cd>BOOK</Cd></Sts><BookgDt><Dt>" date "</Dt></BookgDt><AcctSvcrRef>" ref "-BANK</AcctSvcrRef><BkTxCd><Prtry><Cd>QA</Cd></Prtry></BkTxCd>"
#define CAMT_ENTRY1 NTRY_HEAD("QA1","123.45","CRDT","2027-01-03") "<NtryDtls><TxDtls><Refs><AcctSvcrRef>QA1-BANK</AcctSvcrRef></Refs><AmtDtls><TxAmt><Amt Ccy=\"EUR\">123.45</Amt></TxAmt></AmtDtls><RmtInf><Ustrd>Synthetic &amp; test</Ustrd></RmtInf></TxDtls></NtryDtls></Ntry>"
#define CAMT_ENTRY2 NTRY_HEAD("QA2","40.10","DBIT","2027-01-15") "<NtryDtls><TxDtls><Refs><AcctSvcrRef>QA2-BANK</AcctSvcrRef></Refs><AmtDtls><TxAmt><Amt Ccy=\"EUR\">40.10</Amt></TxAmt></AmtDtls></TxDtls></NtryDtls></Ntry>"
#define CAMT_ENTRY3 NTRY_HEAD("QA3","0.01","CRDT","2027-01-31") "<NtryDtls><TxDtls><Refs><AcctSvcrRef>QA3-BANK</AcctSvcrRef></Refs><AmtDtls><TxAmt><Amt Ccy=\"EUR\">0.01</Amt></TxAmt></AmtDtls></TxDtls></NtryDtls></Ntry>"
#define CAMT_END "</Stmt></BkToCstmrStmt></Document>"
static const char camt_fixture[] = CAMT_ROOT CAMT_HEAD CAMT_BAL CAMT_SUM CAMT_ENTRY1 CAMT_ENTRY2 CAMT_ENTRY3 CAMT_END;
static ledger_t bank_preview_book;
static int bank_preview_writes;
static bool bank_preview_save(void *ctx,const void *bytes,size_t n){(void)ctx;(void)bytes;(void)n;bank_preview_writes++;return false;}
static result_t camt053_preview_proc(window_t *win,uint32_t msg,uint32_t wp,void *arg);
static char *bank_replace(const char *source,const char *needle,const char *replacement){
  const char *p=strstr(source,needle);if(!p)return NULL;
  size_t before=(size_t)(p-source),after=strlen(p+strlen(needle));
  char *out=malloc(before+strlen(replacement)+after+1);if(!out)return NULL;
  memcpy(out,source,before);memcpy(out+before,replacement,strlen(replacement));
  memcpy(out+before+strlen(replacement),p+strlen(needle),after+1);return out;
}
static bool bank_open_book(void){
  memset(&bank_preview_book,0,sizeof(bank_preview_book));g_ledger=&bank_preview_book;bank_preview_writes=0;
  g_ledger->cfg=ledger_open_configuration("cfg","apps/ledger/share/configurations/de-2026/configuration.lua");
  g_ledger->ib=create_database_with_schema("ib","ledger_ib",ledger_cloud_book_schema(),"");
  if(!g_ledger->cfg||!g_ledger->ib)return false;
  static const char xml[]="<ib orion-version=\"11\"><organizations><organization id=\"1\" name=\"QA only\" country_code=\"DE\"/></organizations><bank_accounts><bank_account id=\"1\" organization_id=\"1\" number=\"DE36 0000 0000 0000 0000 00\"/></bank_accounts></ib>";
  if(!db_schema_xml_open_provider(g_ledger->ib,xml,sizeof(xml)-1,bank_preview_save,NULL))return false;
  register_database("cfg",g_ledger->cfg);register_database("ib",g_ledger->ib);return ledger_script_open("apps/ledger/share/configurations/de-2026",NULL);
}
static void bank_close_book(void){
  ledger_script_close();unregister_database("ib");unregister_database("cfg");database_discard_on_destroy(g_ledger->ib);
  destroy_database(g_ledger->ib);destroy_database(g_ledger->cfg);g_ledger=NULL;
}
static void test_bank_preview(void){
  TEST("DE native selected camt.053 V08 exact preview, real read-only dialog and online provider unchanged");
  ASSERT_TRUE(bank_open_book());
  ASSERT_TRUE(ledger_camt053_allowed(g_ledger->cfg));ASSERT_TRUE(ledger_command_allowed(ID_FILE_CAMT053_PREVIEW));
  g_ledger->demo_mode=true;ASSERT_FALSE(ledger_command_allowed(ID_FILE_CAMT053_PREVIEW));g_ledger->demo_mode=false;
  ledger_camt053_preview_t *p=calloc(1,sizeof(*p));ASSERT_NOT_NULL(p);
  char dir[128],path[256],error[512];
  ASSERT_TRUE(ledger_test_directory(dir,sizeof(dir)));snprintf(path,sizeof(path),"%s/camt053.xml",dir);
  FILE *fp=fopen(path,"wb");ASSERT_NOT_NULL(fp);ASSERT_EQUAL(fwrite(camt_fixture,1,sizeof(camt_fixture)-1,fp),sizeof(camt_fixture)-1);ASSERT_EQUAL(fclose(fp),0);
  ASSERT(ledger_camt053_review_file(g_ledger->ib,g_ledger->cfg,path,p,error,sizeof(error)),error);
  ASSERT_EQUAL(p->own_account_id,1);ASSERT_EQUAL(p->count,3);
  ASSERT_EQUAL(p->opening_minor,-2001);ASSERT_EQUAL(p->credit_minor,12346);ASSERT_EQUAL(p->debit_minor,4010);ASSERT_EQUAL(p->closing_minor,6335);
  ASSERT_EQUAL(p->entries[0].minor,12345);ASSERT_EQUAL(p->entries[1].minor,-4010);ASSERT_EQUAL(p->entries[2].minor,1);
  char *no_summary=bank_replace(camt_fixture,CAMT_SUM,"");ASSERT_NOT_NULL(no_summary);
  ASSERT(ledger_camt053_review(g_ledger->ib,g_ledger->cfg,no_summary,strlen(no_summary),p,error,sizeof(error)),error);
  ASSERT_EQUAL(p->closing_minor,6335);free(no_summary);
  ASSERT(ledger_camt053_review_file(g_ledger->ib,g_ledger->cfg,path,p,error,sizeof(error)),error);
  ASSERT_STR_EQUAL(p->statement_id,"QA-STATEMENT");ASSERT_STR_EQUAL(p->entries[0].memo,"Synthetic & test");
  char *text=ledger_camt053_text(p);ASSERT_NOT_NULL(text);
  ASSERT(strstr(text,"-20.01")&&strstr(text,"+123.46")&&strstr(text,"-40.10")&&strstr(text,"63.35")&&strstr(text,"QA1-BANK"),"visible exact signed statement values");
  struct {const char *summary,*details;} state={"QA-STATEMENT • EUR • 3 booked entries",text};
  window_t *dialog=create_window_from_form(&ledger_camt053_preview_form,0,0,NULL,camt053_preview_proc,0,&state);ASSERT_NOT_NULL(dialog);
  uint32_t result=UINT32_MAX;dialog->userdata2=&result;
  window_t *edit=get_window_item(dialog,ID_CAMT053_PREVIEW_DETAILS),*close=get_window_item(dialog,ID_CAMT053_PREVIEW_CLOSE);
  ASSERT(edit&&close,"actual preview form has source details and Close only");
  char visible[2048];send_message(edit,edGetText,sizeof(visible),visible);
  ASSERT(strstr(visible,"QA-STATEMENT")&&strstr(visible,"QA1-BANK")&&strstr(visible,"63.35"),"actual native multiline received report");
  send_message(dialog,evCommand,MAKEDWORD(ID_CAMT053_PREVIEW_CLOSE,btnClicked),close);
  ASSERT(result==0&&!is_window(dialog),"Close ends preview only");free(text);
  ASSERT(!g_ledger->ib->dirty&&!g_ledger->ib->source_path[0]&&bank_preview_writes==0,"online provider unchanged");
#ifndef _WIN32
  char link[256];snprintf(link,sizeof(link),"%s/link.xml",dir);
  ASSERT_EQUAL(symlink("camt053.xml",link),0);
  ASSERT_FALSE(ledger_camt053_review_file(g_ledger->ib,g_ledger->cfg,link,p,error,sizeof(error)));
  remove(link);
#endif
  ASSERT_FALSE(ledger_camt053_review_file(g_ledger->ib,g_ledger->cfg,"",p,error,sizeof(error)));
  ASSERT(p->count==0&&bank_preview_writes==0&&!g_ledger->ib->dirty,"missing/canceled selection cannot open or change a book");
  const char *capture=getenv("LEDGER_CAMT053_UI_FIXTURE");
  if(capture)ASSERT_TRUE(file_write_new(capture,camt_fixture,sizeof(camt_fixture)-1));
  free(p);remove(path);bank_close_book();PASS();
}
static void test_bank_refused(void){
  TEST("DE statement parser rejects malformed, duplicate, unbooked, multi-account, FX and unbalanced evidence");
  ASSERT_TRUE(bank_open_book());ledger_camt053_preview_t *p=calloc(1,sizeof(*p));ASSERT_NOT_NULL(p);
  char error[512];
  const struct {const char *old,*new,*why;} cases[]={
    {"camt.053.001.08","camt.053.001.02","namespace"},
    {"<Document","<!DOCTYPE Document [<!ENTITY x SYSTEM 'file:///etc/passwd'>]><Document","DTD"},
    {"</Document>","","Malformed"},
    {"<Stmt>","<Stmt><Acct><Id><IBAN>DE09000000000000000001</IBAN></Id><Ccy>EUR</Ccy></Acct>","account"},
    {"DE36000000000000000000","DE09000000000000000001","account"},
    {"<Ccy>EUR</Ccy>","<Ccy>USD</Ccy>","account"},
    {"<Cd>OPBD</Cd>","<Cd>CLBD</Cd>","balances"},
    {"<Amt Ccy=\"EUR\">63.35</Amt>","<Amt Ccy=\"EUR\">63.36</Amt>","closing balance"},
    {"<NbOfNtries>3</NbOfNtries>","<NbOfNtries>2</NbOfNtries>","summary"},
    {"<Sum>163.56</Sum>","<Sum>163.57</Sum>","summary"},
    {"<Sum>123.46</Sum>","","summary"},
    {"<CdtDbtInd>CRDT</CdtDbtInd></TtlNetNtry>","<CdtDbtInd>DBIT</CdtDbtInd></TtlNetNtry>","summary"},
    {"<Cd>BOOK</Cd>","<Cd>PDNG</Cd>","unbooked"},
    {"<BookgDt><Dt>2027-01-03</Dt></BookgDt>","<BookgDt><Dt>2027-02-03</Dt></BookgDt>","date"},
    {"<Amt Ccy=\"EUR\">123.45</Amt>","<Amt Ccy=\"USD\">123.45</Amt>","EUR amount"},
    {"<Amt Ccy=\"EUR\">123.45</Amt>","<Amt Ccy=\"EUR\">123.456</Amt>","EUR amount"},
    {"<Amt Ccy=\"EUR\">123.45</Amt>","<Amt Ccy=\"EUR\">-123.45</Amt>","EUR amount"},
    {"QA2-BANK","QA1-BANK","reference"},
    {"<NtryRef>QA2</NtryRef>","<NtryRef>QA1</NtryRef>","reference"},
    {"<AcctSvcrRef>QA1-BANK</AcctSvcrRef>","","reference"},
    {"<NtryDtls><TxDtls><Refs><AcctSvcrRef>QA2-BANK</AcctSvcrRef></Refs><AmtDtls><TxAmt><Amt Ccy=\"EUR\">40.10</Amt></TxAmt></AmtDtls></TxDtls></NtryDtls>","","details"},
    {"<TxDtls>","<Btch/><TxDtls>","batch"},
    {"</TxDtls>","</TxDtls><TxDtls/>","aggregated"},
    {"<TxAmt><Amt Ccy=\"EUR\">123.45</Amt>","<TxAmt><Amt Ccy=\"EUR\">123.46</Amt>","details"},
    {"<TxAmt><Amt Ccy=\"EUR\">123.45</Amt>","<TxAmt><Amt Ccy=\"USD\">123.45</Amt>","FX"},
    {"<NtryRef>QA1</NtryRef>","<NtryRef>QA1</NtryRef><RvslInd>true</RvslInd>","reversal"},
    {"<FrToDt>","<FrToDt><FrDtTm>2027-01-01T00:00:00+01:00</FrDtTm>","period"},
    {"2027-01-31T23:59:59+01:00","2027-01-31T23:59:59-05:00","period"},
    {"<Stmt>","<Stmt>unexpected text","Malformed"},
    {"<NtryDtls><TxDtls><Refs><AcctSvcrRef>QA2-BANK</AcctSvcrRef></Refs><AmtDtls><TxAmt><Amt Ccy=\"EUR\">40.10</Amt></TxAmt></AmtDtls></TxDtls></NtryDtls>","<NtryDtls><TxDtls/></NtryDtls>","details"},
    {"<NtryDtls><TxDtls><Refs><AcctSvcrRef>QA2-BANK</AcctSvcrRef></Refs><AmtDtls><TxAmt><Amt Ccy=\"EUR\">40.10</Amt></TxAmt></AmtDtls></TxDtls></NtryDtls>","<NtryDtls><TxDtls><RmtInf><Ustrd>Memo only</Ustrd></RmtInf></TxDtls></NtryDtls>","details"}
  };
  for(size_t i=0;i<ARRAY_LEN(cases);i++){
    char *bad=bank_replace(camt_fixture,cases[i].old,cases[i].new);ASSERT_NOT_NULL(bad);
    bool ok=ledger_camt053_review(g_ledger->ib,g_ledger->cfg,bad,strlen(bad),p,error,sizeof(error));free(bad);
    if(ok||!strstr(error,cases[i].why))fprintf(stderr,"Case %zu wanted %s got %s\n",i,cases[i].why,error);
    ASSERT(!ok&&strstr(error,cases[i].why)&&p->count==0,"refuse without partial output");
  }
  ASSERT_FALSE(ledger_camt053_review(g_ledger->ib,g_ledger->cfg,camt_fixture,LEDGER_CAMT053_MAX_BYTES+1,p,error,sizeof(error)));
  ASSERT(bank_preview_writes==0&&!g_ledger->ib->dirty,"all negative previews read-only");
  db_bank_account_t duplicate={.organization_id=1};snprintf(duplicate.number,sizeof(duplicate.number),"DE36000000000000000000");
  const db_bank_account_t *d=(void*)send_db_message(g_ledger->ib,dbInsert,TABLE_BANK_ACCOUNTS,&duplicate);ASSERT_NOT_NULL(d);
  ASSERT_FALSE(ledger_camt053_review(g_ledger->ib,g_ledger->cfg,camt_fixture,sizeof(camt_fixture)-1,p,error,sizeof(error)));
  ASSERT(strstr(error,"account")&&!p->count,"duplicate own account refused");
  ASSERT_TRUE(send_db_message(g_ledger->ib,dbDelete,TABLE_BANK_ACCOUNTS,(void*)(intptr_t)d->id));
  db_document_t draft={.doc_type_id=15,.bank_account_id=1,.exact_money=true};
  snprintf(draft.date,sizeof(draft.date),"2027-01-03");snprintf(draft.bank_transaction,sizeof(draft.bank_transaction),"QA1-BANK");
  const db_document_t *stored=(void*)send_db_message(g_ledger->ib,dbInsert,TABLE_DOCUMENTS,&draft);ASSERT_NOT_NULL(stored);
  int draft_id=stored->id;
  ASSERT_FALSE(ledger_camt053_review(g_ledger->ib,g_ledger->cfg,camt_fixture,sizeof(camt_fixture)-1,p,error,sizeof(error)));
  ASSERT(strstr(error,"already exists")&&!p->count,"existing bank evidence is ambiguous, not posted or silently matched");
  // Retained source reference alone must block the review. The underlying
  // current draft no longer contains it; immutable original key is global.
  db_document_t changed=*stored;changed.bank_transaction[0]=0;
  ASSERT_TRUE(db_schema_xml(g_ledger->ib,dbUpdate,TABLE_DOCUMENTS,&changed));
  db_posting_revision_t revision={.document_id=draft_id,.doc_type_id=15,.bank_account_id=987};
  snprintf(revision.action,sizeof(revision.action),"post");snprintf(revision.date,sizeof(revision.date),"2027-01-03");
  snprintf(revision.bank_transaction,sizeof(revision.bank_transaction),"QA1-BANK");
  ASSERT_TRUE(db_schema_xml(g_ledger->ib,dbInsert,TABLE_POSTING_REVISIONS,&revision));
  ASSERT_FALSE(ledger_camt053_review(g_ledger->ib,g_ledger->cfg,camt_fixture,sizeof(camt_fixture)-1,p,error,sizeof(error)));
  ASSERT(strstr(error,"already exists")&&!p->count,"retained source key remains reserved even across other account IDs");
  ASSERT_EQUAL(bank_preview_writes,0);
  free(p);bank_close_book();PASS();
}
static void test_country_gate(void){
  TEST("Only DE declares native V08 statement preview; 1C capability separate");
  ASSERT_TRUE(bank_open_book());
  const char *profiles[]={"de-2026","gb-2026","ie-2026","nz-2026","mt-2026","ru-2026"};
  database_t *old=g_ledger->cfg;
  for(size_t i=0;i<ARRAY_LEN(profiles);i++){
    char path[256];snprintf(path,sizeof(path),"apps/ledger/share/configurations/%s/configuration.lua",profiles[i]);
    database_t *cfg=ledger_open_configuration("preview_policy",path);ASSERT_NOT_NULL(cfg);g_ledger->cfg=cfg;
    ASSERT_EQUAL(ledger_camt053_allowed(cfg),i==0);ASSERT_EQUAL(ledger_command_allowed(ID_FILE_CAMT053_PREVIEW),i==0);
    ASSERT_EQUAL(ledger_import_formats(cfg),i==5?15:0);
    destroy_database(cfg);
  }
  g_ledger->cfg=old;bank_close_book();PASS();
}
int main(void){
  TEST_START("Ledger German read-only bank statement preview");
  test_env_init();ui_set_language("en");DB_CLASS(db_schema_xml);DB_CLASS(ledger_ib);
  test_bank_preview();test_bank_refused();test_country_gate();
  test_env_shutdown();TEST_END();
}
