// Exact read-only management reports. Use persisted journal evidence, never
// a recalculation or a floating-point transient report table.
#include "ledger.h"
#include <inttypes.h>
#include <limits.h>
#include <math.h>
#include <orion/script/template.h>

typedef struct {
  const db_document_t *doc;
  const db_posting_revision_t *rev;
  const db_reversal_link_t *original, *reverse;
  size_t first, count;
} management_doc_t;
typedef struct {
  const db_entry_t *entry;
  const db_revision_entry_t *snapshot;
  management_doc_t *doc;
  int64_t minor, bank_balance;
} management_entry_t;
typedef struct {
  const db_account_t *account;
  int64_t opening, debit, credit, closing;
} management_balance_t;
typedef struct {
  database_t *ib, *cfg;
  const db_setting_t *settings;
  const db_organization_t *org;
  const db_report_setting_t *period;
  const db_period_lock_t *lock;
  management_doc_t *docs;
  management_entry_t *entries;
  const db_revision_entry_t **snapshots;
  management_balance_t *balances;
  size_t doc_count, entry_count, snapshot_count, balance_count;
  int64_t totals[6];
  bool journal, bank;
  management_balance_t *bank_account;
} management_t;

static result_node_t *management_fetch(database_t *db,int table){
  return (void *)send_db_message(db,dbFetch,MAKEDWORD(table,0),NULL);
}
static bool management_singleton(database_t *db,int table,const void **out){
  result_node_t *rows=management_fetch(db,table);bool ok=!db->error[0]&&(!rows||!rows->next);
  *out=ok&&rows?*(void**)rows->data:NULL;
  free_result_list(rows);return ok;
}
static int management_cmp(int a,int b){return (a>b)-(a<b);}
static int management_doc_order(const void *a,const void *b){
  return management_cmp(((const management_doc_t*)a)->doc->id,((const management_doc_t*)b)->doc->id);
}
static int management_balance_order(const void *a,const void *b){
  return management_cmp(((const management_balance_t*)a)->account->id,((const management_balance_t*)b)->account->id);
}
static int management_entry_order(const void *a,const void *b){
  const management_entry_t *x=a,*y=b;
  int c=management_cmp(x->entry->document_id,y->entry->document_id);
  return c?c:management_cmp(x->entry->id,y->entry->id);
}
static int management_date_order(const void *a,const void *b){
  const management_entry_t *x=a,*y=b;
  int c=strcmp(x->entry->date,y->entry->date);
  return c?c:management_cmp(x->entry->id,y->entry->id);
}
static int management_snapshot_order(const void *a,const void *b){
  const db_revision_entry_t *x=*(const db_revision_entry_t *const *)a,*y=*(const db_revision_entry_t *const *)b;
  int c=management_cmp(x->revision_id,y->revision_id);
  return c?c:management_cmp(x->id,y->id);
}
static management_doc_t *management_doc(management_t *r,int id){
  size_t lo=0,hi=r->doc_count;
  while(lo<hi){size_t mid=lo+(hi-lo)/2;if(r->docs[mid].doc->id<id)lo=mid+1;else hi=mid;}
  return lo<r->doc_count&&r->docs[lo].doc->id==id?&r->docs[lo]:NULL;
}
static management_balance_t *management_account(management_t *r,int id){
  size_t lo=0,hi=r->balance_count;
  while(lo<hi){size_t mid=lo+(hi-lo)/2;if(r->balances[mid].account->id<id)lo=mid+1;else hi=mid;}
  return lo<r->balance_count&&r->balances[lo].account->id==id?&r->balances[lo]:NULL;
}
static size_t management_snapshot_start(management_t *r,int revision){
  size_t lo=0,hi=r->snapshot_count;
  while(lo<hi){size_t mid=lo+(hi-lo)/2;if(r->snapshots[mid]->revision_id<revision)lo=mid+1;else hi=mid;}
  return lo;
}
static bool management_in_cutoff(const management_t *r,const char *date){
  return !r->period->date_to[0]||strcmp(date,r->period->date_to)<=0;
}
static bool management_before(const management_t *r,const char *date){
  return r->period->date_from[0]&&strcmp(date,r->period->date_from)<0;
}
static bool management_add(int64_t *a,int64_t b){
  if((b>0&&*a>INT64_MAX-b)||(b<0&&*a<INT64_MIN-b))return false;
  *a+=b;return true;
}
static bool management_sub(int64_t *a,int64_t b){
  if(b==INT64_MIN)return false;
  return management_add(a,-b);
}
// Exact typed minor units are the sole supported source. Never infer cents.
static bool management_minor(const db_entry_t *e,int64_t *out){
  if(!e->exact_money||!isfinite(e->amount))return false;
  *out=e->amount_minor;
  return e->amount==(double)*out/100.0;
}
#define SAME_DIMENSION(f) (x->f==y->f)
#define SAME_SIDE(s) (SAME_DIMENSION(s##_id)&&SAME_DIMENSION(s##_subconto_id)&&SAME_DIMENSION(s##_subconto2_id)&&SAME_DIMENSION(s##_subconto3_id)&&SAME_DIMENSION(s##_tax_set)&&SAME_DIMENSION(s##_tax_minor)&&SAME_DIMENSION(s##_permanent_minor)&&SAME_DIMENSION(s##_temporary_minor))
static bool management_match(const db_revision_entry_t *x,const db_entry_t *y){
  return SAME_SIDE(debit)&&SAME_SIDE(credit)&&SAME_DIMENSION(currency_id)&&SAME_DIMENSION(quantity)&&
    SAME_DIMENSION(currency_amount)&&SAME_DIMENSION(amount)&&SAME_DIMENSION(exact_money)&&
    SAME_DIMENSION(amount_minor)&&SAME_DIMENSION(quantity_milli)&&!strcmp(x->date,y->date)&&!strcmp(x->content,y->content);
}
#undef SAME_SIDE
#define INVERSE_SIDE(a,b) (x->a##_id==y->b##_id&&x->a##_subconto_id==y->b##_subconto_id&&x->a##_subconto2_id==y->b##_subconto2_id&&x->a##_subconto3_id==y->b##_subconto3_id&&x->a##_tax_set==y->b##_tax_set&&x->a##_tax_minor==y->b##_tax_minor&&x->a##_permanent_minor==y->b##_permanent_minor&&x->a##_temporary_minor==y->b##_temporary_minor)
static bool management_inverse(const db_entry_t *x,const db_entry_t *y){
  return INVERSE_SIDE(debit,credit)&&INVERSE_SIDE(credit,debit)&&SAME_DIMENSION(currency_id)&&SAME_DIMENSION(quantity)&&
    SAME_DIMENSION(currency_amount)&&SAME_DIMENSION(amount)&&SAME_DIMENSION(exact_money)&&
    SAME_DIMENSION(amount_minor)&&SAME_DIMENSION(quantity_milli);
}
#undef INVERSE_SIDE
#undef SAME_DIMENSION
static bool management_revision_matches(const management_doc_t *d){
  const db_document_t *x=d->doc;const db_posting_revision_t *y=d->rev;
  return y&&y->id>0&&!strcmp(y->action,"post")&&y->recorded_utc[0]&&x->number[0]&&
    y->doc_type_id==x->doc_type_id&&!strcmp(y->date,x->date)&&!strcmp(y->number,x->number)&&
    y->amount==x->amount&&y->vat==x->vat&&y->total==x->total&&y->exact_money==x->exact_money&&
    (x->exact_money&&y->lines_captured&&y->amount_minor==x->amount_minor&&y->vat_minor==x->vat_minor&&y->total_minor==x->total_minor);
}
static bool management_collect(management_t *r){
  result_node_t *rows=NULL;
  const void *record=NULL;
  if(!management_singleton(r->cfg,TABLE_SETTINGS,&record))return false;
  r->settings=record;const db_setting_t *s=r->settings;
  if(!management_singleton(r->ib,TABLE_ORGANIZATIONS,&record))return false;
  r->org=record;
  // A report must not create even a missing report-settings row. The UI
  // normally creates one; no stored selection means all dates.
  static const db_report_setting_t empty_period={.id=1};
  if(!r->period&&g_ledger&&g_ledger->report_session_book==r->ib)r->period=&g_ledger->report_session;
  if(!r->period){
    if(!management_singleton(r->ib,TABLE_REPORT_SETTINGS,&record))return false;
    r->period=record?record:&empty_period;
  }
  if(!management_singleton(r->ib,TABLE_PERIOD_LOCKS,&record))return false;
  r->lock=record;
  if(!s||s->id!=1||!r->org||r->org->id!=1||!r->org->name[0]||r->period->id!=1||(r->lock&&r->lock->id!=1)||(!strcmp(s->code,"gb-2026")?strcmp(s->currency_code,"GBP"):
     !strcmp(s->code,"nz-2026")?strcmp(s->currency_code,"NZD"):
     (!strcmp(s->code,"ie-2026")||!strcmp(s->code,"mt-2026")||!strcmp(s->code,"de-2026"))?strcmp(s->currency_code,"EUR"):1))return false;
  if(r->lock&&r->lock->closed_through[0]&&!ledger_valid_date(r->lock->closed_through))return false;
  if((r->period->date_from[0]&&!ledger_valid_date(r->period->date_from))||
     (r->period->date_to[0]&&!ledger_valid_date(r->period->date_to))||
     (r->period->date_from[0]&&r->period->date_to[0]&&strcmp(r->period->date_from,r->period->date_to)>0))return false;
  rows=management_fetch(r->ib,TABLE_DOCUMENTS);
  if(r->ib->error[0])goto fail;
  r->doc_count=count_result_list(rows);
  r->docs=calloc(r->doc_count?r->doc_count:1,sizeof(*r->docs));if(!r->docs)goto fail;
  size_t i=0;
  for(result_node_t *n=rows;n;n=n->next){const db_document_t*d=*(db_document_t**)n->data;if(!d||d->id<=0)goto fail;r->docs[i++].doc=d;}
  free_result_list(rows);rows=NULL;
  qsort(r->docs,r->doc_count,sizeof(*r->docs),management_doc_order);
  for(i=1;i<r->doc_count;i++)if(r->docs[i-1].doc->id==r->docs[i].doc->id)goto fail;
  rows=management_fetch(r->cfg,TABLE_ACCOUNTS);
  if(r->cfg->error[0])goto fail;
  r->balance_count=count_result_list(rows);
  if(!r->balance_count)goto fail;
  r->balances=calloc(r->balance_count?r->balance_count:1,sizeof(*r->balances));if(!r->balances)goto fail;
  i=0;for(result_node_t*n=rows;n;n=n->next){const db_account_t *a=*(db_account_t**)n->data;if(!a||a->id<=0||!a->code[0])goto fail;r->balances[i++].account=a;}
  free_result_list(rows);rows=NULL;
  qsort(r->balances,r->balance_count,sizeof(*r->balances),management_balance_order);
  for(i=1;i<r->balance_count;i++)if(r->balances[i-1].account->id==r->balances[i].account->id)goto fail;
  rows=management_fetch(r->ib,TABLE_POSTING_REVISIONS);
  if(r->ib->error[0])goto fail;
  for(result_node_t *n=rows;n;n=n->next){
    const db_posting_revision_t *v=*(db_posting_revision_t**)n->data;if(!v||v->id<=0)goto fail;
    management_doc_t*d=management_doc(r,v->document_id);if(!d)goto fail;
    if(!d->rev||v->id>d->rev->id)d->rev=v;
  }
  free_result_list(rows);rows=NULL;
  rows=management_fetch(r->ib,TABLE_REVISION_ENTRIES);
  if(r->ib->error[0])goto fail;
  r->snapshot_count=count_result_list(rows);
  r->snapshots=calloc(r->snapshot_count?r->snapshot_count:1,sizeof(*r->snapshots));if(!r->snapshots)goto fail;
  i=0;for(result_node_t*n=rows;n;n=n->next){const db_revision_entry_t *v=*(db_revision_entry_t**)n->data;if(!v||v->id<=0||v->revision_id<=0)goto fail;r->snapshots[i++]=v;}
  free_result_list(rows);rows=NULL;qsort(r->snapshots,r->snapshot_count,sizeof(*r->snapshots),management_snapshot_order);
  rows=management_fetch(r->ib,TABLE_REVERSAL_LINKS);
  if(r->ib->error[0])goto fail;
  for(result_node_t*n=rows;n;n=n->next){
    const db_reversal_link_t *link=*(db_reversal_link_t**)n->data;if(!link||link->id<=0)goto fail;
    management_doc_t *a=management_doc(r,link->original_id),*b=management_doc(r,link->reversal_id);
    if(!a||!b||a==b||a->original||b->reverse||!a->doc->posted||!b->doc->posted||a->doc->correction_of||
       b->doc->correction_of!=a->doc->id||strcmp(b->doc->date,a->doc->date)<0||!a->rev||a->rev->id!=link->revision_id)goto fail;
    a->original=link;b->reverse=link;
  }
  free_result_list(rows);rows=NULL;
  rows=management_fetch(r->ib,TABLE_ENTRIES);
  if(r->ib->error[0])goto fail;
  size_t capacity=count_result_list(rows);
  r->entries=calloc(capacity?capacity:1,sizeof(*r->entries));if(!r->entries)goto fail;
  for(result_node_t*n=rows;n;n=n->next){
    const db_entry_t*e=*(db_entry_t**)n->data;if(!e||e->id<=0)goto fail;management_doc_t*d=management_doc(r,e->document_id);
    if(!d)goto fail;
    if(!d->doc->posted)continue; // Drafts, including manual draft rows, are deliberately excluded.
    if(!ledger_valid_date(e->date)||strcmp(e->date,d->doc->date))goto fail;
    if(!management_in_cutoff(r,e->date))continue;
    int64_t minor;
    if(e->source_line||e->source_inactive||e->source_period[0]||e->source_amount_exact||
       e->debit_quantity_set||e->credit_quantity_set||e->debit_quantity_milli||e->credit_quantity_milli||
       e->source_currencies_set||e->currency_id||e->debit_currency_id||e->credit_currency_id||
       e->currency_amount!=0||e->debit_currency_amount!=0||e->credit_currency_amount!=0||
       !isfinite(e->quantity)||e->quantity!=(double)e->quantity_milli/1000.0||
       !management_account(r,e->debit_id)||!management_account(r,e->credit_id)||!management_minor(e,&minor)||minor==INT64_MIN)goto fail;
    r->entries[r->entry_count++]=(management_entry_t){.entry=e,.doc=d,.minor=minor};
  }
  free_result_list(rows);rows=NULL;qsort(r->entries,r->entry_count,sizeof(*r->entries),management_entry_order);
  for(i=0;i<r->entry_count;i++){
    management_doc_t*d=r->entries[i].doc;if(!d->count)d->first=i;d->count++;
  }
  for(i=0;i<r->doc_count;i++){
    management_doc_t*d=&r->docs[i];if(!d->doc->posted)continue;
    if(!ledger_valid_date(d->doc->date))goto fail;
    if(!management_in_cutoff(r,d->doc->date))continue;
    if(!d->count||!management_revision_matches(d)||d->doc->currency_id||d->doc->import_source[0]||
       (!!d->doc->correction_of!=!!d->reverse))goto fail;
    size_t start=management_snapshot_start(r,d->rev->id);
    for(size_t j=0;j<d->count;j++){
      if(start+j>=r->snapshot_count||r->snapshots[start+j]->revision_id!=d->rev->id||
         !management_match(r->snapshots[start+j],r->entries[d->first+j].entry))goto fail;
      r->entries[d->first+j].snapshot=r->snapshots[start+j];
    }
    if(start+d->count<r->snapshot_count&&r->snapshots[start+d->count]->revision_id==d->rev->id)goto fail;
    if(d->reverse){
      management_doc_t*a=management_doc(r,d->reverse->original_id);
      if(!a||a->count!=d->count||!management_revision_matches(a))goto fail;
      for(size_t j=0;j<d->count;j++)if(!management_inverse(r->entries[a->first+j].entry,r->entries[d->first+j].entry))goto fail;
    }
  }
  for(i=0;i<r->entry_count;i++){
    management_entry_t *e=&r->entries[i];
    management_balance_t *dr=management_account(r,e->entry->debit_id),*cr=management_account(r,e->entry->credit_id);
    if(management_before(r,e->entry->date)){
      if(!management_add(&dr->opening,e->minor)||!management_sub(&cr->opening,e->minor))goto fail;
    }else if(!management_add(&dr->debit,e->minor)||!management_add(&cr->credit,e->minor))goto fail;
  }
  for(i=0;i<r->balance_count;i++){
    management_balance_t *b=&r->balances[i];b->closing=b->opening;
    if(!management_add(&b->closing,b->debit)||!management_sub(&b->closing,b->credit)||
       b->opening==INT64_MIN||b->closing==INT64_MIN)goto fail;
    int64_t nums[]={b->opening>0?b->opening:0,b->opening<0?-b->opening:0,b->debit,b->credit,
      b->closing>0?b->closing:0,b->closing<0?-b->closing:0};
    for(size_t j=0;j<6;j++)if(!management_add(&r->totals[j],nums[j]))goto fail;
  }
  if(r->totals[0]!=r->totals[1]||r->totals[2]!=r->totals[3]||r->totals[4]!=r->totals[5])goto fail;
  qsort(r->entries,r->entry_count,sizeof(*r->entries),management_date_order);
  if(r->bank){
    // Explicit national configuration role. Only the reviewed domestic GL
    // bank account is admissible, never a cash or foreign-currency account.
    management_balance_t *bank=management_account(r,s->bank_account_id);
    bool de=!strcmp(s->code,"de-2026");
    if(!bank||bank->account->currency||strcmp(bank->account->code,de?"1200":"1000")||
       (de&&s->cash_account_id==s->bank_account_id))goto fail;
    r->bank_account=bank;
    int64_t running=bank->opening;
    for(i=0;i<r->entry_count;i++){
      management_entry_t *v=&r->entries[i];const db_entry_t *e=v->entry;
      if(management_before(r,e->date))continue;
      bool dr=e->debit_id==bank->account->id, cr=e->credit_id==bank->account->id;
      if(dr&&!management_add(&running,v->minor))goto fail;
      if(cr&&!management_sub(&running,v->minor))goto fail;
      v->bank_balance=running;
    }
    if(running!=bank->closing)goto fail;
  }
  return true;
fail:
  free_result_list(rows);return false;
}
static void management_free(management_t*r){free(r->docs);free(r->entries);free(r->snapshots);free(r->balances);}

// The domestic GL has no per-IBAN subledger. Every bank movement contributing
// to either balance must therefore be attributable to this exact account.
static bool management_statement_matches(const management_t *r,const ledger_camt053_preview_t *p){
  const management_balance_t *bank=r->bank_account;
  if(bank->opening!=p->opening_minor||bank->closing!=p->closing_minor||
     bank->debit!=p->credit_minor||bank->credit!=p->debit_minor)return false;
  const db_bank_account_t *account=(const void*)send_db_message(r->ib,dbFind,TABLE_BANK_ACCOUNTS,
                                                               (void*)(intptr_t)p->own_account_id);
  if(!account||account->currency_id||account->organization_id!=1||account->counterparty_id)return false;
  size_t matched=0;
  for(size_t i=0;i<r->entry_count;i++){
    const management_entry_t *v=&r->entries[i];
    bool incoming=v->entry->debit_id==bank->account->id;
    if(!incoming&&v->entry->credit_id!=bank->account->id)continue;
    const db_document_t *d=v->doc->doc;
    const db_posting_revision_t *rev=v->doc->rev;
    if(v->doc->count!=1||v->doc->original||v->doc->reverse||
       !ledger_bank_posting_matches(r->cfg,d,v->entry)||
       d->bank_account_id!=account->id||rev->bank_account_id!=account->id||
       rev->counterparty_id!=d->counterparty_id||strcmp(rev->bank_account_number,account->number)||
       strcmp(rev->bank_transaction,d->bank_transaction))return false;
    if(management_before(r,d->date))continue;
    size_t j=0;
    while(j<p->count&&p->entries[j].document_id!=d->id)j++;
    if(j==p->count)return false;
    const ledger_camt053_entry_t *line=&p->entries[j];
    if(line->revision_id!=rev->id||strcmp(line->reference,rev->bank_transaction)||
       strcmp(line->booking_date,d->date)||line->minor!=(incoming?v->minor:-v->minor))return false;
    matched++;
  }
  return matched==p->count;
}

bool ledger_bank_statement_matches(database_t *ib,database_t *cfg,const ledger_camt053_preview_t *p){
  // Ledger stores civil dates only. A partial day cannot prove the period.
  if(!p->count||strncmp(p->from+10,"T00:00:00",9)||strncmp(p->to+10,"T23:59:59",9))return false;
  db_report_setting_t period={.id=1};
  memcpy(period.date_from,p->from,10);memcpy(period.date_to,p->to,10);
  management_t r={.ib=ib,.cfg=cfg,.bank=true,.period=&period};
  bool ok=management_collect(&r)&&management_statement_matches(&r,p);
  management_free(&r);
  return ok;
}

static bool management_amount(char*out,size_t sz,int64_t value){
  uint64_t n=value<0?(uint64_t)(-(value+1))+1:(uint64_t)value;
  return snprintf(out,sz,"%s%" PRIu64 ".%02" PRIu64,value<0?"-":"",n/100,n%100)<(int)sz;
}
static bool management_text(char*out,size_t sz,const char*value){return snprintf(out,sz,"%s",value)<(int)sz;}
static bool management_number(char*out,size_t sz,int value){return snprintf(out,sz,"%d",value)<(int)sz;}
static bool management_value(void *userdata,int row,const char*name,char*out,size_t sz){
  management_t*r=userdata;
  // The DE Bank Ledger shares the English template. The German journal
  // and trial balance use the same amounts and localized period labels.
  bool german=!r->bank&&!strcmp(r->settings->code,"de-2026");
  if(!strcmp(name,"org.name"))return management_text(out,sz,r->org->name);
  if(!strcmp(name,"cfg.name"))return management_text(out,sz,r->settings->name);
  if(!strcmp(name,"currency"))return management_text(out,sz,r->settings->currency_code);
  if(!strcmp(name,"period.date_from"))return management_text(out,sz,r->period->date_from[0]?r->period->date_from:(german?"Beginn":"Beginning"));
  if(!strcmp(name,"period.date_to"))return management_text(out,sz,r->period->date_to[0]?r->period->date_to:(german?"Alle Daten":"All dates"));
  if(!strcmp(name,"period.closed_through"))return management_text(out,sz,r->lock&&r->lock->closed_through[0]?r->lock->closed_through:(german?"Nicht abgeschlossen":"Not closed"));
  static const char *names[]={"opening_dr","opening_cr","debit_turnover","credit_turnover","closing_dr","closing_cr"};
  if(!strncmp(name,"totals.",7))for(size_t i=0;i<6;i++)if(!strcmp(name+7,names[i]))return management_amount(out,sz,r->totals[i]);
  if(r->bank&&!strncmp(name,"bank.",5)){
    const management_balance_t *b=r->bank_account;
    if(!strcmp(name,"bank.code"))return management_text(out,sz,b->account->code);
    if(!strcmp(name,"bank.name"))return management_text(out,sz,b->account->name);
    if(!strcmp(name,"bank.opening"))return management_amount(out,sz,b->opening);
    if(!strcmp(name,"bank.receipts"))return management_amount(out,sz,b->debit);
    if(!strcmp(name,"bank.payments"))return management_amount(out,sz,b->credit);
    if(!strcmp(name,"bank.closing"))return management_amount(out,sz,b->closing);
    return false;
  }
  if(row<=0)return false;
  size_t i=(size_t)row-1;
  if(!r->journal&&!r->bank){
    if(i>=r->balance_count)return false;
    management_balance_t*b=&r->balances[i];
    if(!strcmp(name,"account.code"))return management_text(out,sz,b->account->code);
    if(!strcmp(name,"account.name"))return management_text(out,sz,b->account->name);
    int64_t nums[]={b->opening>0?b->opening:0,b->opening<0?-b->opening:0,b->debit,b->credit,b->closing>0?b->closing:0,b->closing<0?-b->closing:0};
    for(size_t j=0;j<6;j++)if(!strcmp(name,names[j]))return management_amount(out,sz,nums[j]);
    return false;
  }
  if(i>=r->entry_count)return false;
  management_entry_t *v=&r->entries[i];const db_entry_t*e=v->entry;management_doc_t*d=v->doc;
  if(r->bank){
    int account=r->bank_account->account->id;
    if(!strcmp(name,"receipt"))return management_amount(out,sz,e->debit_id==account?v->minor:0);
    if(!strcmp(name,"payment"))return management_amount(out,sz,e->credit_id==account?v->minor:0);
    if(!strcmp(name,"balance"))return management_amount(out,sz,v->bank_balance);
  }
  if(!strcmp(name,"entry_id"))return management_number(out,sz,e->id);
  if(!strcmp(name,"document_id"))return management_number(out,sz,d->doc->id);
  if(!strcmp(name,"revision_id"))return management_number(out,sz,d->rev->id);
  if(!strcmp(name,"revision_entry_id"))return management_number(out,sz,v->snapshot->id);
  if(!strcmp(name,"date"))return management_text(out,sz,e->date);
  if(!strcmp(name,"number"))return management_text(out,sz,d->doc->number);
  if(!strcmp(name,"content"))return management_text(out,sz,e->content);
  if(!strcmp(name,"debit"))return management_text(out,sz,management_account(r,e->debit_id)->account->code);
  if(!strcmp(name,"credit"))return management_text(out,sz,management_account(r,e->credit_id)->account->code);
  if(!strcmp(name,"amount"))return management_amount(out,sz,v->minor);
  if(!strcmp(name,"reversal")){
    if(d->reverse)return snprintf(out,sz,german?"Storno von Beleg #%d / Revision #%d":"Reverses document #%d / revision #%d",d->reverse->original_id,d->reverse->revision_id)<(int)sz;
    if(d->original){management_doc_t *other=management_doc(r,d->original->reversal_id);if(other&&management_in_cutoff(r,other->doc->date))return snprintf(out,sz,german?"Storniert durch Beleg #%d":"Reversed by document #%d",other->doc->id)<(int)sz;}
    return management_text(out,sz,"");
  }
  return false;
}
static bool management_rows(void*userdata,const char*name,int parent,script_template_emit_t emit,void*target){
  management_t*r=userdata;(void)parent;
  if(r->bank&&!strcmp(name,"bank_rows")){
    int account=r->bank_account->account->id;
    for(size_t i=0;i<r->entry_count;i++){
      const db_entry_t *e=r->entries[i].entry;
      if(!management_before(r,e->date)&&(e->debit_id==account||e->credit_id==account))emit((int)i+1,target);
    }
    return true;
  }
  if(!r->journal&&!r->bank&&!strcmp(name,"balances")){for(size_t i=0;i<r->balance_count;i++){management_balance_t*b=&r->balances[i];if(b->opening||b->debit||b->credit||b->closing)emit((int)i+1,target);}return true;}
  if(r->journal&&!strcmp(name,"journal_rows")){for(size_t i=0;i<r->entry_count;i++)if(!management_before(r,r->entries[i].entry->date))emit((int)i+1,target);return true;}
  return false;
}
bool ledger_management_report_form(database_t *cfg,const db_print_form_t *form){
  const void *record=NULL;
  if(!form||form->doc_type_id||!cfg||!management_singleton(cfg,TABLE_SETTINGS,&record)||!record)return false;
  const db_setting_t *settings=record;
  bool de=!strcmp(settings->code,"de-2026");
  return ((!strcmp(form->report,"exact_balances")&&
        !strcmp(form->template,de?"summen-und-saldenliste.html":"trial-balance.html"))||
     (!strcmp(form->report,"exact_journal")&&
        !strcmp(form->template,de?"buchungsjournal.html":"general-journal.html"))||
     (!strcmp(form->report,"exact_bank")&&!strcmp(form->template,"bank-ledger.html")));
}
bool ledger_management_report_render(const db_print_form_t *form,const char *template_text,char **out,char *error,size_t cap){
  if(!g_ledger||!g_ledger->ib||!out||!error||!cap)return false;
  if(!ledger_management_report_form(g_ledger->cfg,form)){
    snprintf(error,cap,"%s",ui_tr("Invalid print template path."));
    return false;
  }
  management_t r={.ib=g_ledger->ib,.cfg=g_ledger->cfg,.journal=!strcmp(form->report,"exact_journal"),.bank=!strcmp(form->report,"exact_bank")};
  *out=NULL;
  bool ok=management_collect(&r);
  if(ok){const script_template_source_t source={&r,management_value,management_rows,NULL};
    ok=script_template_render(template_text,"html",&source,out,error,cap);}
  if(!ok&&!error[0])snprintf(error,cap,"%s",ui_tr("Management report unavailable: missing, inconsistent, unsupported or out-of-range posting evidence. No incomplete report was exported."));
  management_free(&r);return ok;
}
