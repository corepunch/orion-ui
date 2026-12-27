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
static bool bank_preview_save(void *ctx,const void *bytes,size_t n){
  bank_preview_writes++;
  return ctx && *(bool *)ctx && bytes && n;
}
static result_t statement_account_proc(window_t *win,uint32_t msg,uint32_t wp,void *arg);
static result_t camt053_preview_proc(window_t *win,uint32_t msg,uint32_t wp,void *arg);
static char *bank_replace(const char *source,const char *needle,const char *replacement){
  const char *p=strstr(source,needle);if(!p)return NULL;
  size_t before=(size_t)(p-source),after=strlen(p+strlen(needle));
  char *out=malloc(before+strlen(replacement)+after+1);if(!out)return NULL;
  memcpy(out,source,before);memcpy(out+before,replacement,strlen(replacement));
  memcpy(out+before+strlen(replacement),p+strlen(needle),after+1);return out;
}
// Deliberately fake bank code and zero branch/account digits; never a real IBAN.
#define GB_TEST_IBAN "GB56ZZZZ00000000000000"
// Checksum-valid synthetic fixtures. IE BBAN is 4 letters + 6 + 8 digits;
// MT BBAN is 4 letters + 5 digits + 18 alphanumeric characters.
#define IE_TEST_IBAN "IE29ZZZZ00000000000000"
#define MT_TEST_IBAN "MT91ZZZZ000000000000000000000AZ"
typedef struct {
  const char *country,*config,*iban,*other,*capture;
} bank_profile_t;
static const bank_profile_t bank_profiles[]={
  {"DE","apps/ledger/share/configurations/de-2026","DE36000000000000000000","DE09000000000000000001","LEDGER_CAMT053_UI_FIXTURE"},
  {"GB","apps/ledger/share/configurations/gb-2026",GB_TEST_IBAN,"GB29ZZZZ00000000000001","LEDGER_CAMT053_GB_UI_FIXTURE"},
  {"IE","apps/ledger/share/configurations/ie-2026",IE_TEST_IBAN,"IE02ZZZZ00000000000001","LEDGER_CAMT053_IE_UI_FIXTURE"},
  {"MT","apps/ledger/share/configurations/mt-2026",MT_TEST_IBAN,"MT11ZZZZ00000000000000000000001","LEDGER_CAMT053_MT_UI_FIXTURE"},
};
static char *bank_country_fixture(const char *source,const bank_profile_t *profile){
  char *result=strdup(source);
  const char *from[]={bank_profiles[0].iban,bank_profiles[0].other,"EUR","+01:00"};
  const char *to[]={profile->iban,profile->other,"GBP","Z"};
  size_t changes=!strcmp(profile->country,"GB")?ARRAY_LEN(from):2;
  for(size_t i=0;i<changes;i++){
    if(!strcmp(from[i],to[i]))continue;
    while(result&&strstr(result,from[i])){
      char *next=bank_replace(result,from[i],to[i]);free(result);result=next;
    }
  }
  return result;
}
static bool bank_open_provider(const bank_profile_t *profile, bool *setup){
  memset(&bank_preview_book,0,sizeof(bank_preview_book));g_ledger=&bank_preview_book;bank_preview_writes=0;
  const char *config=profile->config,*iban=profile->iban,*country=profile->country;
  char path[256];snprintf(path,sizeof(path),"%s/configuration.lua",config);
  g_ledger->cfg=ledger_open_configuration("cfg",path);
  g_ledger->ib=create_database_with_schema("ib","ledger_ib",ledger_cloud_book_schema(),"");
  if(!g_ledger->cfg||!g_ledger->ib)return false;
  char xml[512];
  char account[192]="";
  if(!setup)snprintf(account,sizeof(account),"<bank_accounts><bank_account id=\"1\" organization_id=\"1\" number=\"%s\"/></bank_accounts>",iban);
  snprintf(xml,sizeof(xml),"<ib orion-version=\"11\"><organizations><organization id=\"1\" name=\"QA only\" country_code=\"%s\"/></organizations>%s</ib>",
     country,account);
  if(!db_schema_xml_open_provider(g_ledger->ib,xml,strlen(xml),bank_preview_save,setup))return false;
  register_database("cfg",g_ledger->cfg);register_database("ib",g_ledger->ib);return ledger_script_open(config,NULL);
}
static bool bank_open_book(const bank_profile_t *profile){return bank_open_provider(profile,NULL);}
static void bank_close_book(void){
  ledger_script_close();unregister_database("ib");unregister_database("cfg");database_discard_on_destroy(g_ledger->ib);
  destroy_database(g_ledger->ib);destroy_database(g_ledger->cfg);g_ledger=NULL;
}
static void test_statement_account(const bank_profile_t *profile){
  char title[144];
  snprintf(title,sizeof(title),"%s one own statement account: cancellation, validation, failed save and retry",profile->country);
  TEST(title);
  bool accept=false;
  ASSERT_TRUE(bank_open_provider(profile,&accept));
  database_t *ib=g_ledger->ib;
  void *org=(void*)send_db_message(ib,dbFind,TABLE_ORGANIZATIONS,(void*)(intptr_t)1);
  ASSERT_NOT_NULL(org);
  window_t *dialog=create_window_from_form(&ledger_statement_account_form,0,0,NULL,statement_account_proc,0,org);
  ASSERT_NOT_NULL(dialog);
  uint32_t result=UINT32_MAX;dialog->userdata2=&result;
  send_message(dialog,evCommand,MAKEDWORD(ID_STATEMENT_ACCOUNT_CANCEL,btnClicked),get_window_item(dialog,ID_STATEMENT_ACCOUNT_CANCEL));
  ASSERT(result==0&&!is_window(dialog)&&!bank_preview_writes&&!ib->dirty,"cancel without saving");
  dialog=create_window_from_form(&ledger_statement_account_form,0,0,NULL,statement_account_proc,0,org);
  ASSERT_NOT_NULL(dialog);result=UINT32_MAX;dialog->userdata2=&result;
  window_t *iban=get_window_item(dialog,ID_STATEMENT_ACCOUNT_IBAN);
  window_t *label=get_window_item(dialog,ID_STATEMENT_ACCOUNT_LABEL);
  window_t *submit=get_window_item(dialog,ID_STATEMENT_ACCOUNT_SUBMIT);
  window_t *hint=get_window_item(dialog,ID_STATEMENT_ACCOUNT_HINT);
  uint32_t add=MAKEDWORD(ID_STATEMENT_ACCOUNT_SUBMIT,btnClicked);
  ASSERT(iban&&label&&submit&&hint,"statement setup controls");
  const char *foreign=!strcmp(profile->country,"DE")?GB_TEST_IBAN:bank_profiles[0].iban;
  send_message(iban,edSetText,0,(void*)foreign);
  send_message(dialog,evCommand,add,submit);
  ASSERT(is_window(dialog)&&hint->title[0]&&!bank_preview_writes&&!ib->dirty,"refuse foreign IBAN before saving");
  char spaced[64];snprintf(spaced,sizeof(spaced),"%.4s %s",profile->iban,profile->iban+4);
  send_message(iban,edSetText,0,spaced);
  char too_long[161];memset(too_long,'x',sizeof(too_long)-1);too_long[160]=0;
  send_message(label,edSetText,0,too_long);
  send_message(dialog,evCommand,add,submit);
  ASSERT(is_window(dialog)&&!bank_preview_writes&&!ib->dirty,"never truncate a long account label");
  send_message(label,edSetText,0,"QA account");
  send_message(dialog,evCommand,add,submit);
  ASSERT(is_window(dialog)&&bank_preview_writes==1&&!ib->dirty,"failed provider save rolls back and keeps the dialog open");
  ASSERT_FALSE(send_db_message(ib,dbFind,TABLE_BANK_ACCOUNTS,(void*)(intptr_t)1));
  accept=true;
  send_message(dialog,evCommand,add,submit);
  ASSERT(result==1&&!is_window(dialog)&&bank_preview_writes==2&&!ib->dirty,"one accepted change on retry");
  const db_bank_account_t *saved=(const void*)send_db_message(ib,dbFind,TABLE_BANK_ACCOUNTS,(void*)(intptr_t)1);
  ASSERT(saved&&saved->organization_id==1&&!saved->counterparty_id&&!saved->currency_id&&
    !strcmp(saved->number,profile->iban)&&!strcmp(saved->name,"QA account"),"own canonical base-currency account");
  bank_close_book();PASS();
}
static void test_bank_preview(const bank_profile_t *profile){
  const char *country=profile->country;
  bool gb=!strcmp(country,"GB");
  char title[160];snprintf(title,sizeof(title),"%s native selected camt.053 V08 %s exact preview, real read-only dialog and online provider unchanged",country,gb?"GBP":"EUR");TEST(title);
  ASSERT_TRUE(bank_open_book(profile));
  char *fixture=bank_country_fixture(camt_fixture,profile);ASSERT_NOT_NULL(fixture);
  size_t fixture_size=strlen(fixture);
  ASSERT_TRUE(ledger_camt053_allowed(g_ledger->cfg));ASSERT_TRUE(ledger_command_allowed(ID_FILE_CAMT053_PREVIEW));
  g_ledger->demo_mode=true;ASSERT_FALSE(ledger_command_allowed(ID_FILE_CAMT053_PREVIEW));g_ledger->demo_mode=false;
  ledger_camt053_preview_t *p=calloc(1,sizeof(*p));ASSERT_NOT_NULL(p);
  char dir[128],path[256],error[512];
  ASSERT_TRUE(ledger_test_directory(dir,sizeof(dir)));snprintf(path,sizeof(path),"%s/camt053.xml",dir);
  FILE *fp=fopen(path,"wb");ASSERT_NOT_NULL(fp);ASSERT_EQUAL(fwrite(fixture,1,fixture_size,fp),fixture_size);ASSERT_EQUAL(fclose(fp),0);
  ASSERT(ledger_camt053_review_file(g_ledger->ib,g_ledger->cfg,path,p,error,sizeof(error)),error);
  ASSERT_STR_EQUAL(p->iban,profile->iban);ASSERT_EQUAL(p->own_account_id,1);ASSERT_EQUAL(p->count,3);ASSERT_STR_EQUAL(p->currency,gb?"GBP":"EUR");
  ASSERT_EQUAL(p->opening_minor,-2001);ASSERT_EQUAL(p->credit_minor,12346);ASSERT_EQUAL(p->debit_minor,4010);ASSERT_EQUAL(p->closing_minor,6335);
  ASSERT_EQUAL(p->entries[0].minor,12345);ASSERT_EQUAL(p->entries[1].minor,-4010);ASSERT_EQUAL(p->entries[2].minor,1);
  char *no_summary=bank_replace(fixture,CAMT_SUM,"");ASSERT_NOT_NULL(no_summary);
  ASSERT(ledger_camt053_review(g_ledger->ib,g_ledger->cfg,no_summary,strlen(no_summary),p,error,sizeof(error)),error);
  ASSERT_EQUAL(p->closing_minor,6335);free(no_summary);
  ASSERT(ledger_camt053_review_file(g_ledger->ib,g_ledger->cfg,path,p,error,sizeof(error)),error);
  ASSERT_STR_EQUAL(p->statement_id,"QA-STATEMENT");ASSERT_STR_EQUAL(p->entries[0].memo,"Synthetic & test");
  char *text=ledger_camt053_text(p);ASSERT_NOT_NULL(text);
  ASSERT(strstr(text,"-20.01")&&strstr(text,"+123.46")&&strstr(text,"-40.10")&&strstr(text,"63.35")&&strstr(text,"QA1-BANK"),"visible exact signed statement values");
  ASSERT(strstr(text,gb?"63.35 GBP":"63.35 EUR")&&!strstr(text,gb?" EUR":" GBP"),"preview displays only validated account currency");
  struct {const char *summary,*details;} state={gb?"QA-STATEMENT • GBP • 3 booked entries":"QA-STATEMENT • EUR • 3 booked entries",text};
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
  const char *capture=getenv(profile->capture);
  if(capture)ASSERT_TRUE(file_write_new(capture,fixture,fixture_size));
  free(fixture);free(p);remove(path);bank_close_book();PASS();
}
static void test_bank_refused(const bank_profile_t *profile){
  const char *country=profile->country;
  bool gb=!strcmp(country,"GB"),ie=!strcmp(country,"IE"),mt=!strcmp(country,"MT");
  char title[160];snprintf(title,sizeof(title),"%s statement parser refuses malformed, duplicate, unbooked, multi-account, FX and unbalanced evidence",country);TEST(title);
  ASSERT_TRUE(bank_open_book(profile));char *fixture=bank_country_fixture(camt_fixture,profile);ASSERT_NOT_NULL(fixture);size_t fixture_size=strlen(fixture);ledger_camt053_preview_t *p=calloc(1,sizeof(*p));ASSERT_NOT_NULL(p);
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
    {"<Amt Ccy=\"EUR\">123.45</Amt>","<Amt Ccy=\"USD\">123.45</Amt>","account-currency amount"},
    {"<Amt Ccy=\"EUR\">123.45</Amt>","<Amt Ccy=\"EUR\">123.456</Amt>","account-currency amount"},
    {"<Amt Ccy=\"EUR\">123.45</Amt>","<Amt Ccy=\"EUR\">-123.45</Amt>","account-currency amount"},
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
    {char *converted=bank_country_fixture(bad,profile);free(bad);bad=converted;ASSERT_NOT_NULL(bad);}
    bool ok=ledger_camt053_review(g_ledger->ib,g_ledger->cfg,bad,strlen(bad),p,error,sizeof(error));free(bad);
    if(ok||!strstr(error,cases[i].why))fprintf(stderr,"Case %zu wanted %s got %s\n",i,cases[i].why,error);
    ASSERT(!ok&&strstr(error,cases[i].why)&&p->count==0,"refuse without partial output");
  }
  ASSERT_FALSE(ledger_camt053_review(g_ledger->ib,g_ledger->cfg,fixture,LEDGER_CAMT053_MAX_BYTES+1,p,error,sizeof(error)));
  ASSERT(bank_preview_writes==0&&!g_ledger->ib->dirty,"all negative previews read-only");
  if(gb){
    // Valid MOD97 alone cannot turn the wrong national layout or currency into
    // this account. Check every level, including exact detail and master data.
    const char *old[]={GB_TEST_IBAN,GB_TEST_IBAN,GB_TEST_IBAN,"<Ccy>GBP</Ccy>","<Amt Ccy=\"GBP\">123.45","<TxAmt><Amt Ccy=\"GBP\">123.45"};
    const char *bad_values[]={"GB57ZZZZ00000000000000","GB18000000000000000000","DE36000000000000000000","<Ccy>EUR</Ccy>","<Amt Ccy=\"EUR\">123.45","<TxAmt><Amt Ccy=\"EUR\">123.45"};
    const db_bank_account_t *own=(void*)send_db_message(g_ledger->ib,dbFind,TABLE_BANK_ACCOUNTS,(void*)(intptr_t)1);ASSERT_NOT_NULL(own);
    db_bank_account_t changed=*own;
    for(size_t i=0;i<ARRAY_LEN(old);i++){
      // Match the source to a deliberately invalid master number as well, so
      // merely rejecting unknown account identity cannot mask bad validation.
      if(i<3){snprintf(changed.number,sizeof(changed.number),"%s",bad_values[i]);ASSERT_TRUE(db_schema_xml(g_ledger->ib,dbUpdate,TABLE_BANK_ACCOUNTS,&changed));}
      if(i==3){snprintf(changed.number,sizeof(changed.number),"%s",GB_TEST_IBAN);ASSERT_TRUE(db_schema_xml(g_ledger->ib,dbUpdate,TABLE_BANK_ACCOUNTS,&changed));}
      char *bad=bank_replace(fixture,old[i],bad_values[i]);ASSERT_NOT_NULL(bad);
      ASSERT_FALSE(ledger_camt053_review(g_ledger->ib,g_ledger->cfg,bad,strlen(bad),p,error,sizeof(error)));free(bad);
      ASSERT(!p->count&&!p->currency[0],"no partial preview for wrong GB checksum/layout/prefix/currency");
    }
  }
  {
    const db_bank_account_t *own=(void*)send_db_message(g_ledger->ib,dbFind,TABLE_BANK_ACCOUNTS,(void*)(intptr_t)1);ASSERT_NOT_NULL(own);
    db_bank_account_t changed=*own;
    const db_organization_t *org=(void*)send_db_message(g_ledger->ib,dbFind,TABLE_ORGANIZATIONS,(void*)(intptr_t)1);ASSERT_NOT_NULL(org);
    db_organization_t edited=*org;snprintf(edited.country_code,sizeof(edited.country_code),"%s",gb?"DE":"GB");
    ASSERT_TRUE(db_schema_xml(g_ledger->ib,dbUpdate,TABLE_ORGANIZATIONS,&edited));
    ASSERT_FALSE(ledger_camt053_review(g_ledger->ib,g_ledger->cfg,fixture,fixture_size,p,error,sizeof(error)));
    ASSERT(strstr(error,"country")&&!p->count,"mismatched company country refused");
    snprintf(edited.country_code,sizeof(edited.country_code),"%s",country);ASSERT_TRUE(db_schema_xml(g_ledger->ib,dbUpdate,TABLE_ORGANIZATIONS,&edited));
    db_currency_t wrong_currency={0};snprintf(wrong_currency.code,sizeof(wrong_currency.code),"%s",gb?"EUR":"GBP");
    const db_currency_t *inserted=(void*)send_db_message(g_ledger->ib,dbInsert,TABLE_CURRENCIES,&wrong_currency);ASSERT_NOT_NULL(inserted);
    changed.currency_id=inserted->id;
    ASSERT_TRUE(db_schema_xml(g_ledger->ib,dbUpdate,TABLE_BANK_ACCOUNTS,&changed));
    ASSERT_FALSE(ledger_camt053_review(g_ledger->ib,g_ledger->cfg,fixture,fixture_size,p,error,sizeof(error)));
    ASSERT(strstr(error,"account")&&!p->count,"nonbase master currency refused");
    db_currency_t correct_currency={0};snprintf(correct_currency.code,sizeof(correct_currency.code),"%s",gb?"GBP":"EUR");
    const db_currency_t *valid=(void*)send_db_message(g_ledger->ib,dbInsert,TABLE_CURRENCIES,&correct_currency);ASSERT_NOT_NULL(valid);
    changed.currency_id=valid->id;ASSERT_TRUE(db_schema_xml(g_ledger->ib,dbUpdate,TABLE_BANK_ACCOUNTS,&changed));
    ASSERT(ledger_camt053_review(g_ledger->ib,g_ledger->cfg,fixture,fixture_size,p,error,sizeof(error)),error);
    ASSERT(p->count==3&&!strcmp(p->currency,gb?"GBP":"EUR")&&p->closing_minor==6335,"explicit matching base-currency account accepted");
    changed.currency_id=0;ASSERT_TRUE(db_schema_xml(g_ledger->ib,dbUpdate,TABLE_BANK_ACCOUNTS,&changed));
  }
  if(ie||mt){
    const char *own_iban=profile->iban;
    // Both malformed national layouts below have valid ISO 13616 checksums.
    // Put the same bad number in the source and master record so a checksum
    // or account-identity mismatch cannot mask the country BBAN validation.
    const char *bad_layout=ie?"IE90ZZZ100000000000000":"MT75ZZZ100000000000000000000000";
    const char *bad_checksum=ie?"IE28ZZZZ00000000000000":"MT37ZZZZ00000000000000000000000";
    const db_bank_account_t *own=(void*)send_db_message(g_ledger->ib,dbFind,TABLE_BANK_ACCOUNTS,(void*)(intptr_t)1);ASSERT_NOT_NULL(own);
    db_bank_account_t changed=*own;
    const char *invalid[]={bad_layout,bad_checksum,
      ie?"IE35ZZZZ00000A00000000":"MT52ZZZZ0000A000000000000000000",
      ie?"IE53ZZZZ0000000000000":"MT78ZZZZ0000000000000000000000",
      ie?"IE80ZZZZ000000000000000":"MT26ZZZZ000000000000000000000000",
      GB_TEST_IBAN};
    for(size_t i=0;i<ARRAY_LEN(invalid);i++){
      snprintf(changed.number,sizeof(changed.number),"%s",invalid[i]);ASSERT_TRUE(db_schema_xml(g_ledger->ib,dbUpdate,TABLE_BANK_ACCOUNTS,&changed));
      char *bad=bank_replace(fixture,own_iban,invalid[i]);ASSERT_NOT_NULL(bad);
      ASSERT_FALSE(ledger_camt053_review(g_ledger->ib,g_ledger->cfg,bad,strlen(bad),p,error,sizeof(error)));free(bad);
      ASSERT(!p->count&&!p->currency[0],"reject bad checksum or malformed country BBAN even when master account matches");
    }
    // A distinct, checksum-valid domestic account must not be accepted as the
    // recorded own account; a counterparty-owned IBAN is never an own account.
    snprintf(changed.number,sizeof(changed.number),"%s",own_iban);ASSERT_TRUE(db_schema_xml(g_ledger->ib,dbUpdate,TABLE_BANK_ACCOUNTS,&changed));
    const char *foreign=profile->other;
    char *bad=bank_replace(fixture,own_iban,foreign);ASSERT_NOT_NULL(bad);
    ASSERT_FALSE(ledger_camt053_review(g_ledger->ib,g_ledger->cfg,bad,strlen(bad),p,error,sizeof(error)));free(bad);
    ASSERT(!p->count,"unrecorded foreign account refused");
    db_bank_account_t counterparty={.organization_id=1,.counterparty_id=2};snprintf(counterparty.number,sizeof(counterparty.number),"%s",foreign);
    const db_bank_account_t *inserted=(void*)send_db_message(g_ledger->ib,dbInsert,TABLE_BANK_ACCOUNTS,&counterparty);ASSERT_NOT_NULL(inserted);
    bad=bank_replace(fixture,own_iban,foreign);ASSERT_NOT_NULL(bad);
    ASSERT_FALSE(ledger_camt053_review(g_ledger->ib,g_ledger->cfg,bad,strlen(bad),p,error,sizeof(error)));free(bad);
    ASSERT(!p->count,"counterparty bank account is not an own account");
    ASSERT_TRUE(send_db_message(g_ledger->ib,dbDelete,TABLE_BANK_ACCOUNTS,(void*)(intptr_t)inserted->id));
    ASSERT(ledger_camt053_review(g_ledger->ib,g_ledger->cfg,fixture,fixture_size,p,error,sizeof(error)),error);
    ASSERT(p->count==3&&!strcmp(p->currency,"EUR")&&p->closing_minor==6335,"valid country IBAN accepted");
  }
  db_bank_account_t duplicate={.organization_id=1};
  snprintf(duplicate.number,sizeof(duplicate.number),"%s",profile->iban);
  const db_bank_account_t *d=(void*)send_db_message(g_ledger->ib,dbInsert,TABLE_BANK_ACCOUNTS,&duplicate);ASSERT_NOT_NULL(d);
  ASSERT_FALSE(ledger_camt053_review(g_ledger->ib,g_ledger->cfg,fixture,fixture_size,p,error,sizeof(error)));
  ASSERT(strstr(error,"account")&&!p->count,"duplicate own account refused");
  ASSERT_TRUE(send_db_message(g_ledger->ib,dbDelete,TABLE_BANK_ACCOUNTS,(void*)(intptr_t)d->id));
  db_document_t draft={.doc_type_id=15,.bank_account_id=1,.exact_money=true};
  snprintf(draft.date,sizeof(draft.date),"2027-01-03");snprintf(draft.bank_transaction,sizeof(draft.bank_transaction),"QA1-BANK");
  const db_document_t *stored=(void*)send_db_message(g_ledger->ib,dbInsert,TABLE_DOCUMENTS,&draft);ASSERT_NOT_NULL(stored);
  int draft_id=stored->id;
  ASSERT_FALSE(ledger_camt053_review(g_ledger->ib,g_ledger->cfg,fixture,fixture_size,p,error,sizeof(error)));
  ASSERT(strstr(error,"already exists")&&!p->count,"existing bank evidence is ambiguous, not posted or silently matched");
  // Retained source reference alone must block the review. The underlying
  // current draft no longer contains it; immutable original key is global.
  db_document_t changed=*stored;changed.bank_transaction[0]=0;
  ASSERT_TRUE(db_schema_xml(g_ledger->ib,dbUpdate,TABLE_DOCUMENTS,&changed));
  db_posting_revision_t revision={.document_id=draft_id,.doc_type_id=15,.bank_account_id=987};
  snprintf(revision.action,sizeof(revision.action),"post");snprintf(revision.date,sizeof(revision.date),"2027-01-03");
  snprintf(revision.bank_transaction,sizeof(revision.bank_transaction),"QA1-BANK");
  ASSERT_TRUE(db_schema_xml(g_ledger->ib,dbInsert,TABLE_POSTING_REVISIONS,&revision));
  ASSERT_FALSE(ledger_camt053_review(g_ledger->ib,g_ledger->cfg,fixture,fixture_size,p,error,sizeof(error)));
  ASSERT(strstr(error,"already exists")&&!p->count,"retained source key remains reserved even across other account IDs");
  ASSERT_EQUAL(bank_preview_writes,0);
  free(fixture);free(p);bank_close_book();PASS();
}
static void test_country_gate(void){
  TEST("DE, GB, IE and MT declare native V08 statement preview; 1C capability separate");
  ASSERT_TRUE(bank_open_book(&bank_profiles[0]));
  const char *profiles[]={"de-2026","gb-2026","ie-2026","nz-2026","mt-2026","ru-2026"};
  database_t *old=g_ledger->cfg;
  for(size_t i=0;i<ARRAY_LEN(profiles);i++){
    char path[256];snprintf(path,sizeof(path),"apps/ledger/share/configurations/%s/configuration.lua",profiles[i]);
    database_t *cfg=ledger_open_configuration("preview_policy",path);ASSERT_NOT_NULL(cfg);g_ledger->cfg=cfg;
    bool expected=i<3||i==4;
    ASSERT_EQUAL(ledger_camt053_allowed(cfg),expected);ASSERT_EQUAL(ledger_command_allowed(ID_FILE_CAMT053_PREVIEW),expected);
    ASSERT_EQUAL(ledger_import_formats(cfg),i==5?15:0);
    destroy_database(cfg);
  }
  g_ledger->cfg=old;bank_close_book();PASS();
}
int main(void){
  TEST_START("Ledger DE/GB/IE/MT read-only bank statement preview");
  test_env_init();ui_set_language("en");DB_CLASS(db_schema_xml);DB_CLASS(ledger_ib);
  for(size_t i=0;i<ARRAY_LEN(bank_profiles);i++){
    test_statement_account(&bank_profiles[i]);
    test_bank_preview(&bank_profiles[i]);test_bank_refused(&bank_profiles[i]);
  }
  test_country_gate();
  test_env_shutdown();TEST_END();
}
