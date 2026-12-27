/* DE/EUR and GB/GBP read-only camt.053.001.08 preview. Not a complete ISO schema
 * validator, bank connection, authenticity check or posting/import writer. */
#include "ledger.h"
#include <libxml/parser.h>
#include <libxml/tree.h>
#include <orion/user/money.h>
#include <inttypes.h>
#include <limits.h>
#include <sys/stat.h>
#include <stdarg.h>
#ifndef _WIN32
#include <fcntl.h>
#include <unistd.h>
#endif

#define CAMT_NS "urn:iso:std:iso:20022:tech:xsd:camt.053.001.08"
static bool camt_named(xmlNodePtr x,const char *name){
  return x&&x->type==XML_ELEMENT_NODE&&x->ns&&x->ns->href&&
         !xmlStrcmp(x->ns->href,BAD_CAST CAMT_NS)&&!xmlStrcmp(x->name,BAD_CAST name);
}
static size_t camt_count(xmlNodePtr p,const char *name){
  size_t count=0;for(xmlNodePtr n=p?p->children:NULL;n;n=n->next)if(camt_named(n,name))count++;return count;
}
static xmlNodePtr camt_one(xmlNodePtr p,const char *name){
  xmlNodePtr found=NULL;
  for(xmlNodePtr n=p?p->children:NULL;n;n=n->next)if(camt_named(n,name)){if(found)return NULL;found=n;}
  return found;
}
static bool camt_only(xmlNodePtr p,const char *allowed){
  if(!p)return false;
  for(xmlNodePtr n=p->children;n;n=n->next)if(n->type==XML_ELEMENT_NODE){
    char token[96];
    if(!n->ns||xmlStrcmp(n->ns->href,BAD_CAST CAMT_NS)||
       snprintf(token,sizeof(token),"|%s|",(char*)n->name)>=(int)sizeof(token)||!strstr(allowed,token))return false;
  }
  return true;
}
static bool camt_tree(xmlNodePtr p,unsigned depth,size_t *nodes){
  for(xmlNodePtr n=p;n;n=n->next){
    if(++*nodes>20000||depth>32)return false;
    if(n->type==XML_ELEMENT_NODE){
      if(!n->ns||!n->ns->href||xmlStrcmp(n->ns->href,BAD_CAST CAMT_NS))return false;
      for(xmlAttrPtr a=n->properties;a;a=a->next){
        bool currency=!a->ns&&!xmlStrcmp(a->name,BAD_CAST "Ccy")&&camt_named(n,"Amt");
        // schemaLocation is inert metadata. We never perform schema loading.
        bool schema_hint=depth==0&&a->ns&&a->ns->href&&
          !xmlStrcmp(a->ns->href,BAD_CAST "http://www.w3.org/2001/XMLSchema-instance")&&
          !xmlStrcmp(a->name,BAD_CAST "schemaLocation");
        if(!currency&&!schema_hint)return false;
        for(xmlNodePtr v=a->children;v;v=v->next)if(v->type!=XML_TEXT_NODE)return false;
      }
      bool container=false;
      for(xmlNodePtr child=n->children;child;child=child->next)if(child->type==XML_ELEMENT_NODE)container=true;
      if(container)for(xmlNodePtr child=n->children;child;child=child->next)if(child->type==XML_TEXT_NODE)
        for(const xmlChar *t=child->content;t&&*t;t++)if(*t!=' '&&*t!='\t'&&*t!='\r'&&*t!='\n')return false;
      if(!camt_tree(n->children,depth+1,nodes))return false;
    }else if(n->type!=XML_TEXT_NODE&&n->type!=XML_COMMENT_NODE)return false;
  }
  return true;
}
static bool camt_leaf(xmlNodePtr n,char *out,size_t cap){
  if(!n||!n->children||n->children->next||n->children->type!=XML_TEXT_NODE)return false;
  const xmlChar *text=n->children->content;size_t len=text?xmlStrlen(text):0;
  if(!len||len>=cap)return false;
  for(size_t i=0;i<len;i++)if(text[i]<32||text[i]==127)return false;
  memcpy(out,text,len+1);return true;
}
static bool camt_text(xmlNodePtr p,const char *name,char *out,size_t cap){
  return camt_leaf(camt_one(p,name),out,cap);
}
static bool camt_eq(xmlNodePtr p,const char *name,const char *expected){
  char buf[64];return camt_text(p,name,buf,sizeof(buf))&&!strcmp(buf,expected);
}
static bool camt_currency(xmlNodePtr amount,const char *currency){
  if(!amount||!amount->properties||amount->properties->next)return false;
  xmlChar *value=xmlGetProp(amount,BAD_CAST "Ccy");
  bool ok=value&&!xmlStrcmp(value,BAD_CAST currency);xmlFree(value);return ok;
}
static bool camt_minor_decimal(xmlNodePtr n,const char *currency,int64_t *minor){
  char text[48];if(!n||(currency?!camt_currency(n,currency):n->properties!=NULL)||!camt_leaf(n,text,sizeof(text)))return false;
  size_t digits=0,fraction=0;bool point=false;
  for(const char *p=text;*p;p++){
    if(*p=='.'&&!point&&digits){point=true;continue;}
    if(*p<'0'||*p>'9')return false;
    if(point)fraction++;else digits++;
  }
  return digits&&(!point||fraction)&&fraction<=2&&money_parse_decimal(text,2,minor)&&*minor>=0;
}
static bool camt_amount(xmlNodePtr p,const char *currency,int64_t *minor){
  int64_t n;
  if(!camt_minor_decimal(camt_one(p,"Amt"),currency,&n))return false;
  if(camt_eq(p,"CdtDbtInd","CRDT"))*minor=n;
  else if(camt_eq(p,"CdtDbtInd","DBIT"))*minor=-n;
  else return false;
  return true;
}
static bool camt_add(int64_t *a,int64_t b){
  if((b>0&&*a>INT64_MAX-b)||(b<0&&*a<INT64_MIN-b))return false;
  *a+=b;return true;
}
static bool camt_date(xmlNodePtr p,const char *name,char out[11]){
  xmlNodePtr d=camt_one(p,name);
  return camt_only(d,"|Dt|")&&camt_text(d,"Dt",out,11)&&ledger_valid_date(out);
}
static bool camt_datetime(xmlNodePtr p,const char *name,char out[32]){
  if(!camt_text(p,name,out,32))return false;
  size_t n=strlen(out);if(n!=19&&n!=20&&n!=25)return false;
  char date[11];memcpy(date,out,10);date[10]=0;
  if(!ledger_valid_date(date)||out[10]!='T'||out[13]!=':'||out[16]!=':')return false;
  for(int i=11;i<19;i++)if(i!=13&&i!=16&&(out[i]<'0'||out[i]>'9'))return false;
  int h=(out[11]-'0')*10+out[12]-'0',m=(out[14]-'0')*10+out[15]-'0',s=(out[17]-'0')*10+out[18]-'0';
  if(h>23||m>59||s>59)return false;
  if(n==20)return out[19]=='Z';
  if(n==25){
    if((out[19]!='+'&&out[19]!='-')||out[22]!=':')return false;
    for(int i=20;i<25;i++)if(i!=22&&(out[i]<'0'||out[i]>'9'))return false;
    int zh=(out[20]-'0')*10+out[21]-'0',zm=(out[23]-'0')*10+out[24]-'0';
    return zm<60&&(zh<14||(zh==14&&!zm));
  }
  return true;
}
static bool camt_previous_day(const char *from,const char *prior){
  if(!ledger_valid_date(from)||!ledger_valid_date(prior)||strcmp(prior,from)>=0)return false;
  int y,m,d,py,pm,pd;
  if(sscanf(from,"%d-%d-%d",&y,&m,&d)!=3||sscanf(prior,"%d-%d-%d",&py,&pm,&pd)!=3)return false;
  if(d>1)return py==y&&pm==m&&pd==d-1;
  int days[]={31,28,31,30,31,30,31,31,30,31,30,31};
  if(--m==0){m=12;y--;}
  return py==y&&pm==m&&pd==days[m-1]+(m==2&&y%4==0&&(y%100!=0||y%400==0));
}
bool ledger_camt053_iban(const char *text,const char *country,char out[LEDGER_IBAN_MAX+1]){
  // SWIFT IBAN Registry. GB and IE share a BBAN layout. Only MT permits
  // alphanumeric account digits following the five-digit sort code.
  bool mt=!strcmp(country,"MT"),de=!strcmp(country,"DE");
  if(!mt&&!de&&strcmp(country,"IE")&&strcmp(country,"GB"))return false;
  size_t length=mt?31:22;
  size_t n=0;for(const char *p=text;*p;p++){
    if(*p==' ')continue;
    if(n>=length||((*p<'0'||*p>'9')&&(*p<'A'||*p>'Z')))return false;
    out[n++]=*p;
  }
  out[n]=0;if(n!=length||strncmp(out,country,2))return false;
  for(size_t i=2;i<n;i++){
    if(mt&&i>=13)break;
    bool letter=!de&&i>=4&&i<8;
    if(letter!=(out[i]>='A'))return false;
  }
  int mod=0;
  // ISO 13616: move the first four chars to the end and expand A..Z to 10..35.
  for(size_t i=0;i<n;i++){
    char c=out[(i+4)%n];
    mod=(c>='A'?(mod*100+c-'A'+10):(mod*10+c-'0'))%97;
  }
  return mod==1;
}
static bool camt_account(database_t *ib,const char *iban,const char *country,const char *currency_code,int *own){
  result_node_t *rows=(void*)send_db_message(ib,dbFetch,MAKEDWORD(TABLE_BANK_ACCOUNTS,0),NULL);
  bool ok=!ib->error[0];int count=0;
  for(result_node_t *n=rows;n;n=n->next){
    const db_bank_account_t *a=*(db_bank_account_t**)n->data;char normalized[LEDGER_IBAN_MAX+1];
    if(!a||!ledger_camt053_iban(a->number,country,normalized)||strcmp(iban,normalized))continue;
    count++;
    const db_currency_t *currency=a->currency_id?(const void*)send_db_message(ib,dbFind,TABLE_CURRENCIES,(void*)(intptr_t)a->currency_id):NULL;
    if(a->organization_id!=1||a->counterparty_id||
       (a->currency_id&&(!currency||strcmp(currency->code,currency_code)))||a->id<=0)ok=false;
    else *own=a->id;
  }
  free_result_list(rows);
  return ok&&count==1&&*own>0;
}
static bool camt_detail(xmlNodePtr n,const char *provider_ref,const char *currency,int64_t entry_minor,char detail[141]){
  if(camt_count(n,"NtryDtls")!=1)return false;
  xmlNodePtr d=camt_one(n,"NtryDtls");if(!d)return false;
  if(!camt_only(d,"|TxDtls|")||camt_count(d,"TxDtls")!=1)return false;
  xmlNodePtr tx=camt_one(d,"TxDtls");
  // Narrow one-to-one transaction: an required exact matching account-currency amount,
  // identifiers and unstructured memo. Never interpret batches, FX or charges.
  if(!camt_only(tx,"|Refs|RmtInf|AmtDtls|")||camt_count(tx,"Refs")>1||camt_count(tx,"RmtInf")>1||camt_count(tx,"AmtDtls")>1)return false;
  xmlNodePtr amounts=camt_one(tx,"AmtDtls");
  if(!amounts)return false;
  {
    xmlNodePtr original=camt_one(amounts,"TxAmt");int64_t amount=0;
    if(!camt_only(amounts,"|TxAmt|")||!camt_only(original,"|Amt|")||
       !camt_minor_decimal(camt_one(original,"Amt"),currency,&amount)||amount!=(entry_minor<0?-entry_minor:entry_minor))return false;
  }
  xmlNodePtr refs=camt_one(tx,"Refs");
  if(!refs)return false;
  {
    if(!camt_only(refs,"|AcctSvcrRef|EndToEndId|InstrId|TxId|"))return false;
    const char *names[]={"AcctSvcrRef","EndToEndId","InstrId","TxId"};
    for(size_t i=0;i<ARRAY_LEN(names);i++)if(camt_count(refs,names[i])){
      char ref[129];if(!camt_text(refs,names[i],ref,sizeof(ref)))return false;
    }
    if(!camt_eq(refs,"AcctSvcrRef",provider_ref))return false;
  }
  xmlNodePtr rem=camt_one(tx,"RmtInf");
  return !rem||(camt_only(rem,"|Ustrd|")&&camt_count(rem,"Ustrd")==1&&camt_text(rem,"Ustrd",detail,141));
}
static bool camt_summary_group(xmlNodePtr group,size_t count,int64_t sum,bool total,int64_t net){
  if(!camt_only(group,total?"|NbOfNtries|Sum|TtlNetNtry|":"|NbOfNtries|Sum|"))return false;
  char number[16];int64_t amount;size_t parsed=0;
  if(!camt_text(group,"NbOfNtries",number,sizeof(number))||
     !camt_minor_decimal(camt_one(group,"Sum"),NULL,&amount)||amount!=sum)return false;
  for(const char *p=number;*p;p++){if(*p<'0'||*p>'9'||parsed>LEDGER_CAMT053_MAX_ENTRIES)return false;parsed=parsed*10+(*p-'0');}
  if(parsed!=count)return false;
  if(total&&camt_count(group,"TtlNetNtry")){
    xmlNodePtr n=camt_one(group,"TtlNetNtry");
    if(!camt_only(n,"|Amt|CdtDbtInd|")||!camt_minor_decimal(camt_one(n,"Amt"),NULL,&amount))return false;
    if(camt_eq(n,"CdtDbtInd","DBIT"))amount=-amount;else if(!camt_eq(n,"CdtDbtInd","CRDT"))return false;
    if(amount!=net)return false;
  }
  return true;
}
static bool camt_summary(xmlNodePtr summary,const ledger_camt053_preview_t *p){
  size_t credits=0,debits=0;int64_t sum=p->credit_minor,net=p->credit_minor;
  for(size_t i=0;i<p->count;i++)if(p->entries[i].minor>0)credits++;else debits++;
  if(!camt_only(summary,"|TtlNtries|TtlCdtNtries|TtlDbtNtries|")||
     !camt_add(&sum,p->debit_minor)||!camt_add(&net,-p->debit_minor))return false;
  // A supplied summary must be complete within the qualified subset.
  return camt_summary_group(camt_one(summary,"TtlNtries"),p->count,sum,true,net)&&
         camt_summary_group(camt_one(summary,"TtlCdtNtries"),credits,p->credit_minor,false,0)&&
         camt_summary_group(camt_one(summary,"TtlDbtNtries"),debits,p->debit_minor,false,0);
}
static bool camt_error(char *error,size_t cap,const char *text){
  if(error&&cap)snprintf(error,cap,"%s",ui_tr(text));return false;
}
static bool camt_unsafe_markup(const void *bytes,size_t size){
  // Restrict input to NUL-free XML before libxml2 sees it, explicitly deny
  // entity declarations even if a process-global parser default changes.
  if(memchr(bytes,0,size))return true;
  const unsigned char *p=bytes;
  for(size_t i=0;i+8<=size;i++)if(p[i]=='<'&&p[i+1]=='!'){
    if((i+9<=size&&!memcmp(p+i,"<!DOCTYPE",9))||!memcmp(p+i,"<!ENTITY",8))return true;
  }
  return false;
}
// Only the primary service reference can identify an existing movement.
// A secondary reference collision or any partial match is ambiguous.
static bool camt_evidence(database_t *ib,database_t *cfg,ledger_camt053_preview_t *p){
  bool overlap=false;
  for(int pass=0;pass<2;pass++){
    int table=pass?TABLE_POSTING_REVISIONS:TABLE_DOCUMENTS;
    result_node_t *rows=(void*)send_db_message(ib,dbFetch,MAKEDWORD(table,0),NULL);
    bool ok=!ib->error[0];
    for(result_node_t *node=rows;node&&ok;node=node->next){
      const db_document_t *d=pass?NULL:*(db_document_t**)node->data;
      const db_posting_revision_t *rev=pass?*(db_posting_revision_t**)node->data:NULL;
      if(!d&&!rev){ok=false;break;}
      const char *key=d?d->bank_transaction:rev->bank_transaction;
      if(!key[0])continue;
      for(size_t i=0;i<p->count;i++){
        ledger_camt053_entry_t *line=&p->entries[i];
        if(strcmp(key,line->reference)){
          if(!strcmp(key,line->entry_reference)){ok=false;break;}
          continue;
        }
        overlap=true;
        if(d){
          if(line->document_id||!d->posted||d->id<=0||d->bank_account_id!=p->own_account_id)ok=false;
          else line->document_id=d->id;
        }else{
          if(line->revision_id||rev->id<=0||!line->document_id||rev->document_id!=line->document_id)ok=false;
          else line->revision_id=rev->id;
        }
        break;
      }
    }
    free_result_list(rows);
    if(!ok)return false;
  }
  if(!overlap)return true;
  for(size_t i=0;i<p->count;i++)if(!p->entries[i].revision_id)return false;
  p->ledger_matched=ledger_bank_statement_matches(ib,cfg,p);
  return p->ledger_matched;
}

bool ledger_camt053_review(database_t *ib,database_t *cfg,const void *bytes,size_t size,ledger_camt053_preview_t *out,char *error,size_t cap){
  if(!out)return false;memset(out,0,sizeof(*out));
  const char *country=ledger_camt053_country(cfg);
  if(!ib||!country)return camt_error(error,cap,"camt.053 preview is not supported by this configuration.");
  const char *currency=!strcmp(country,"GB")?"GBP":"EUR";
  if(!bytes||!size||size>LEDGER_CAMT053_MAX_BYTES)return camt_error(error,cap,"Statement is empty or exceeds the preview size limit.");
  if(camt_unsafe_markup(bytes,size))return camt_error(error,cap,"Malformed XML, DTD/entity or unsupported camt.053 namespace.");
  xmlDocPtr doc=xmlReadMemory(bytes,(int)size,NULL,"UTF-8",XML_PARSE_NONET|XML_PARSE_NOERROR|XML_PARSE_NOWARNING|XML_PARSE_COMPACT);
  xmlNodePtr root=doc?xmlDocGetRootElement(doc):NULL;size_t nodes=0;
  const char *why="Malformed XML, DTD/entity or unsupported camt.053 namespace.";
  bool ok=false;size_t rejected_entry=0;
  if(!doc||doc->intSubset||doc->extSubset||!camt_named(root,"Document")||!camt_tree(root,0,&nodes))goto done;
  const db_organization_t *org=(const void*)send_db_message(ib,dbFind,TABLE_ORGANIZATIONS,(void*)(intptr_t)1);
  if(!org||strcmp(org->country_code,country)){why="Statement preview requires a company in the selected country.";goto done;}
  xmlNodePtr msg=camt_one(root,"BkToCstmrStmt"),stmt=camt_one(msg,"Stmt"),header=camt_one(msg,"GrpHdr");
  why="Exactly one complete statement and message header are supported.";
  if(!camt_only(root,"|BkToCstmrStmt|")||!camt_only(msg,"|GrpHdr|Stmt|")||!stmt||!header||
     !camt_only(header,"|MsgId|CreDtTm|")||!camt_text(header,"MsgId",out->message_id,sizeof(out->message_id))||
     !camt_text(stmt,"Id",out->statement_id,sizeof(out->statement_id)))goto done;
  char created[32];if(!camt_datetime(header,"CreDtTm",created))goto done;
  why="Unsupported statement fields, multiple accounts or missing explicit statement period.";
  if(!camt_only(stmt,"|Id|ElctrncSeqNb|LglSeqNb|CreDtTm|FrToDt|Acct|Bal|Ntry|TxsSummry|")||
     camt_count(stmt,"TxsSummry")>1||camt_count(stmt,"ElctrncSeqNb")>1||camt_count(stmt,"LglSeqNb")>1||
     camt_count(stmt,"CreDtTm")>1)goto done;
  if(camt_count(stmt,"CreDtTm")&&!camt_datetime(stmt,"CreDtTm",created))goto done;
  xmlNodePtr period=camt_one(stmt,"FrToDt");
  if(!camt_only(period,"|FrDtTm|ToDtTm|")||!camt_datetime(period,"FrDtTm",out->from)||
     !camt_datetime(period,"ToDtTm",out->to)||strncmp(out->from,out->to,19)>0||
     strcmp(out->from+19,out->to+19))goto done; // source civil comparison requires identical offset
  char from[11],to[11];memcpy(from,out->from,10);from[10]=0;memcpy(to,out->to,10);to[10]=0;
  xmlNodePtr acct=camt_one(stmt,"Acct"),aid=camt_one(acct,"Id");char iban[LEDGER_IBAN_MAX+1];
  why="Statement must identify exactly one recorded own account by country IBAN and base currency.";
  if(!camt_only(acct,"|Id|Ccy|Nm|Svcr|")||camt_count(acct,"Nm")>1||camt_count(acct,"Svcr")>1||!camt_only(aid,"|IBAN|")||
     !camt_eq(acct,"Ccy",currency)||!camt_text(aid,"IBAN",iban,sizeof(iban))||
     !ledger_camt053_iban(iban,country,out->iban)||!camt_account(ib,out->iban,country,currency,&out->own_account_id))goto done;
  memcpy(out->currency,currency,4);
  why="Missing, duplicate, non-booked or inconsistent opening/closing balances.";
  if(camt_count(stmt,"Bal")!=2)goto done;
  bool opening=false,closing=false;
  for(xmlNodePtr n=stmt->children;n;n=n->next)if(camt_named(n,"Bal")){
    xmlNodePtr tp=camt_one(n,"Tp"),code=camt_one(tp,"CdOrPrtry");
    int64_t value;char date[11];
    if(!camt_only(n,"|Tp|Amt|CdtDbtInd|Dt|")||!camt_only(tp,"|CdOrPrtry|")||
       !camt_only(code,"|Cd|")||!camt_amount(n,currency,&value)||!camt_date(n,"Dt",date))goto done;
    if(camt_eq(code,"Cd","OPBD")&&!opening&&(!strcmp(date,from)||camt_previous_day(from,date))){
      opening=true;out->opening_minor=value;memcpy(out->opening_date,date,11);
    }else if(camt_eq(code,"Cd","CLBD")&&!closing&&!strcmp(date,to)){
      closing=true;out->closing_minor=value;memcpy(out->closing_date,date,11);
    }else goto done;
  }
  if(!opening||!closing)goto done;
  if(camt_count(stmt,"Ntry")>LEDGER_CAMT053_MAX_ENTRIES){why="Statement exceeds the supported entry count.";goto done;}
  int64_t running=out->opening_minor;
  for(xmlNodePtr n=stmt->children;n;n=n->next)if(camt_named(n,"Ntry")){
    ledger_camt053_entry_t *e=&out->entries[out->count];rejected_entry=out->count+1;
    why="Unsupported entry: aggregation, FX, charges, reversal or unreviewed fields.";
    if(!camt_only(n,"|NtryRef|Amt|CdtDbtInd|Sts|BookgDt|ValDt|AcctSvcrRef|BkTxCd|NtryDtls|AddtlNtryInf|")||
       camt_count(n,"NtryRef")>1||camt_count(n,"AddtlNtryInf")>1||camt_count(n,"ValDt")>1||
       camt_count(n,"BkTxCd")!=1)goto done;
    why="An entry has missing or unbooked status, invalid account-currency amount or date outside the statement.";
    xmlNodePtr status=camt_one(n,"Sts");
    if(!camt_only(status,"|Cd|")||!camt_eq(status,"Cd","BOOK")||!camt_amount(n,currency,&e->minor)||
       !e->minor||!camt_date(n,"BookgDt",e->booking_date)||strcmp(e->booking_date,from)<0||strcmp(e->booking_date,to)>0)goto done;
    char value_date[11];if(camt_count(n,"ValDt")&&!camt_date(n,"ValDt",value_date))goto done;
    why="Missing or ambiguous unique bank entry reference.";
    if(!camt_text(n,"AcctSvcrRef",e->reference,sizeof(e->reference))||e->reference[0]==' '||e->reference[strlen(e->reference)-1]==' '||
       !strcmp(e->reference,"NOTPROVIDED")||
       (camt_count(n,"NtryRef")&&!camt_text(n,"NtryRef",e->entry_reference,sizeof(e->entry_reference))))goto done;
    for(size_t i=0;i<out->count;i++)if(!strcmp(e->reference,out->entries[i].reference)||
       !strcmp(e->reference,out->entries[i].entry_reference)||
       (e->entry_reference[0]&&(!strcmp(e->entry_reference,out->entries[i].entry_reference)||
                                !strcmp(e->entry_reference,out->entries[i].reference))))goto done;
    why="Unsupported entry details: batch/aggregated movement, FX, charges or ambiguous transaction reference.";
    if(!camt_detail(n,e->reference,currency,e->minor,e->memo))goto done;
    if(camt_count(n,"AddtlNtryInf")){
      char additional[141];if(!camt_text(n,"AddtlNtryInf",additional,sizeof(additional)))goto done;
      if(!e->memo[0])memcpy(e->memo,additional,strlen(additional)+1);
    }
    why="Signed amount or total exceeds the exact supported range.";
    if(!camt_add(&running,e->minor))goto done;
    if(e->minor>0){if(!camt_add(&out->credit_minor,e->minor))goto done;}
    else if(!camt_add(&out->debit_minor,-e->minor))goto done;
    out->count++;
  }
  rejected_entry=0;
  why="Bank transaction summary count, amount or net movement is inconsistent.";
  xmlNodePtr summary=camt_one(stmt,"TxsSummry");
  if(summary&&!camt_summary(summary,out))goto done;
  why="Opening balance plus booked entries does not equal the closing balance.";
  if(running!=out->closing_minor)goto done;
  why="A reference already exists in this book. Check the full period, account, amounts, dates and reversals.";
  if(!camt_evidence(ib,cfg,out))goto done;
  ok=true;
done:
  if(doc)xmlFreeDoc(doc);
  if(!ok){memset(out,0,sizeof(*out));if(error&&cap&&rejected_entry)snprintf(error,cap,"%s %zu: %s",ui_tr("Entry"),rejected_entry,ui_tr(why));else camt_error(error,cap,why);return false;}
  if(error&&cap)error[0]=0;
  return true;
}


bool ledger_camt053_review_file(database_t *ib,database_t *cfg,const char *path,ledger_camt053_preview_t *out,char *error,size_t cap){
  if(!out)return false;memset(out,0,sizeof(*out));
  if(!ledger_camt053_allowed(cfg))return camt_error(error,cap,"camt.053 preview is not supported by this configuration.");
  struct stat st;
  if(!path||!*path||stat(path,&st)||!S_ISREG(st.st_mode)||st.st_size<=0||st.st_size>LEDGER_CAMT053_MAX_BYTES)
    return camt_error(error,cap,"Select a regular XML statement within the preview size limit.");
  unsigned char *bytes=malloc(LEDGER_CAMT053_MAX_BYTES+1);
  FILE *fp=NULL;
#ifdef _WIN32
  if(bytes)fp=fopen(path,"rb");
#else
  // The chosen path could be swapped between stat/open; avoid blocking on a
  // FIFO/device and validate the actual opened handle before reading.
  int fd=bytes?open(path,O_RDONLY|O_NONBLOCK|O_NOFOLLOW):-1;
  if(fd>=0){
    if(!fstat(fd,&st)&&S_ISREG(st.st_mode)&&st.st_size>0&&st.st_size<=LEDGER_CAMT053_MAX_BYTES)
      fp=fdopen(fd,"rb");
    if(!fp)close(fd);
  }
#endif
  size_t length=fp?fread(bytes,1,LEDGER_CAMT053_MAX_BYTES+1,fp):0;
  bool read=fp&&!ferror(fp)&&length>0&&length<=LEDGER_CAMT053_MAX_BYTES;
  if(fp)fclose(fp);
  bool ok=read?ledger_camt053_review(ib,cfg,bytes,length,out,error,cap):
    camt_error(error,cap,"Statement could not be read within the preview size limit.");
  free(bytes);return ok;
}
static void camt_format_minor(char out[48],int64_t value){
  uint64_t n=value<0?(uint64_t)(-(value+1))+1:(uint64_t)value;
  snprintf(out,48,"%s%" PRIu64 ".%02" PRIu64,value<0?"-":"",n/100,n%100);
}
static bool camt_append(char *text,size_t cap,size_t *used,const char *format,...){
  va_list ap;va_start(ap,format);int n=vsnprintf(text+*used,cap-*used,format,ap);va_end(ap);
  if(n<0||(size_t)n>=cap-*used)return false;*used+=(size_t)n;return true;
}
char *ledger_camt053_text(const ledger_camt053_preview_t *p){
  if(!p||!p->iban[0]||(strcmp(p->currency,"EUR")&&strcmp(p->currency,"GBP"))||p->count>LEDGER_CAMT053_MAX_ENTRIES)return NULL;
  size_t cap=2048+p->count*640,used=0;char *text=malloc(cap);
  if(!text)return NULL;
  char open[48],close[48],credit[48],debit[48];
  camt_format_minor(open,p->opening_minor);camt_format_minor(close,p->closing_minor);
  camt_format_minor(credit,p->credit_minor);camt_format_minor(debit,-p->debit_minor);
  if(!camt_append(text,cap,&used,"%s\n%s: %s\n%s: %s\n%s: %s (%s, #%d)\n%s: %s – %s\n%s: %s %s (%s)\n%s: +%s %s\n%s: %s %s\n%s: %s %s (%s)\n%s: %zu\n%s\n\n",
       ui_tr("camt.053.001.08 — booked movements only"),ui_tr("Message"),p->message_id,ui_tr("Statement"),p->statement_id,
       ui_tr("Own account"),p->iban,p->currency,p->own_account_id,ui_tr("Source civil period"),p->from,p->to,
       ui_tr("Opening booked balance"),open,p->currency,p->opening_date,ui_tr("Credits"),credit,p->currency,ui_tr("Debits"),debit,p->currency,
       ui_tr("Closing booked balance"),close,p->currency,p->closing_date,ui_tr("Booked entries"),p->count,
       p->ledger_matched?ui_tr("All booked entries and balances match the Bank Ledger for this period. Bank authenticity is unverified."):
       ui_tr("Statement totals agree. No Ledger postings were matched. Bank authenticity is unverified.")))goto fail;
  for(size_t i=0;i<p->count;i++){
    const ledger_camt053_entry_t *e=&p->entries[i];char amount[48];camt_format_minor(amount,e->minor);
    if(!camt_append(text,cap,&used,"%zu. %s  %s%s %s  %s\n%s%s%s\n",i+1,e->booking_date,e->minor>0?"+":"",amount,p->currency,e->reference,
         e->entry_reference,e->entry_reference[0]&&e->memo[0]?" · ":"",e->memo))goto fail;
    if(p->ledger_matched&&!camt_append(text,cap,&used,"%s #%d · %s #%d\n",
       ui_tr("Document"),e->document_id,ui_tr("Posting revision"),e->revision_id))goto fail;
  }
  return text;
fail:free(text);return NULL;
}
