#ifndef LEDGER_GUEST_SAVE_CHECK_H
#define LEDGER_GUEST_SAVE_CHECK_H

#include <libxml/parser.h>
#include "apps/ledger/cloud_native.h"

// Opt-in only. A new anonymous session is created by the real welcome flow.
typedef struct { int rows, documents, entries; } guest_totals_t;

static bool guest_matches(const ledger_t *ledger, const char *name, const guest_totals_t *expected) {
  void *xml=NULL;
  size_t len=0;
  char error[256]={0};
  if(!ledger_cloud_native_login(ledger->share_dir,ledger->configuration,"","","",
                                LEDGER_BOOK_DEMO,&xml,&len,error,sizeof(error)))return false;
  xmlDocPtr doc=xmlReadMemory(xml,(int)len,NULL,NULL,XML_PARSE_NONET);
  free(xml);
  if(!doc)return false;
  xmlNodePtr root=xmlDocGetRootElement(doc);
  int documents=0,entries=0,rows=0;
  bool matched=false;
  for(xmlNodePtr table=xmlFirstElementChild(root);table;table=xmlNextElementSibling(table)){
    for(xmlNodePtr row=xmlFirstElementChild(table);row;row=xmlNextElementSibling(row)){
      rows++;
      if(xmlStrEqual(table->name,BAD_CAST "documents"))documents++;
      if(xmlStrEqual(table->name,BAD_CAST "entries"))entries++;
      if(!xmlStrEqual(table->name,BAD_CAST "counterparties"))continue;
      xmlChar *id=xmlGetProp(row,BAD_CAST "id"),*value=xmlGetProp(row,BAD_CAST "name");
      if(xmlStrEqual(id,BAD_CAST "1"))matched=xmlStrEqual(value,BAD_CAST name);
      xmlFree(id);xmlFree(value);
    }
  }
  xmlFreeDoc(doc);
  fprintf(stderr,"Guest reopen: %d rows, %d documents, %d entries, field match=%d\n",rows,documents,entries,matched);
  return matched && rows==expected->rows && documents==expected->documents && entries==expected->entries;
}

static bool guest_save_check(const ledger_t *ledger, const char *profile, bool (*await_save_slot)(void)) {
  database_t *ib=ledger->ib;
  if(!ib || !ledger->demo_mode || !ledger_cloud_native_demo_active() ||
     (profile && strcmp(ledger->configuration,profile)) ||
     ib->source_path[0] || ledger->data_dir[0] || ib->dirty)return false;
  guest_totals_t expected;
  if(!strcmp(ledger->configuration,"de-2026"))expected=(guest_totals_t){146,10,48};
  else if(!strcmp(ledger->configuration,"ru-2026"))expected=(guest_totals_t){192,16,58};
  else return false;
  const db_counterparty_t *row=(const void *)send_db_message(ib,dbFind,TABLE_COUNTERPARTIES,(void *)(intptr_t)1);
  if(!row)return false;
  db_counterparty_t original=*row,edit=original;
  snprintf(edit.name,sizeof(edit.name),"Guest QA round trip");
  if(!strcmp(original.name,edit.name) || !send_db_message(ib,dbUpdate,TABLE_COUNTERPARTIES,&edit))return false;
  if(!await_save_slot() || !send_db_message(ib,dbSave,0,NULL))return false;
  bool matched=guest_matches(ledger,edit.name,&expected);
  if(!await_save_slot() || !send_db_message(ib,dbUpdate,TABLE_COUNTERPARTIES,&original) || !send_db_message(ib,dbSave,0,NULL))return false;
  return guest_matches(ledger,original.name,&expected) && matched;
}

#endif
