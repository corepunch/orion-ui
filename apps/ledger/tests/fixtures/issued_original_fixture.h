#ifndef LEDGER_ISSUED_ORIGINAL_FIXTURE_H
#define LEDGER_ISSUED_ORIGINAL_FIXTURE_H
// Real exact-cost stock and a new posted invoice. The bundled demo stock is
// deliberately legacy; never bypass the exact-stock rule to make an archive.
static int post_original_fixture(ledger_t *state, const db_document_t *source,
                                 const char *receipt_date,const char *sale_date,const char *number){
  if(!state||!source)return 0;
  database_t *ib=state->ib,*cfg=state->cfg;
  db_document_t draft=*source;
  int field=ledger_field(ib,TABLE_DOC_LINES,"document_id");
  result_node_t *rows=(void*)send_db_message(ib,dbFetch,MAKEDWORD(TABLE_DOC_LINES,field),(void*)(intptr_t)source->id);
  if(!rows)return 0;
  db_doc_line_t sale=**(db_doc_line_t**)rows->data;free_result_list(rows);
  const db_item_t *source_item=(const void*)send_db_message(ib,dbFind,TABLE_ITEMS,(void*)(intptr_t)sale.item_id);
  if(!source_item)return 0;
  db_item_t item=*source_item;item.id=0;
  snprintf(item.name,sizeof(item.name),"Synthetic original goods");
  snprintf(item.sku,sizeof(item.sku),"QA-ORIGINAL-STOCK");
  const db_item_t *created=(const void*)send_db_message(ib,dbInsert,TABLE_ITEMS,&item);
  if(!created)return 0;
  int item_id=created->id;
  db_document_t receipt={.doc_type_id=1,.counterparty_id=1,.warehouse_id=draft.warehouse_id};
  snprintf(receipt.date,sizeof(receipt.date),"%s",receipt_date);
  const db_document_t *b=(const void*)send_db_message(ib,dbInsert,TABLE_DOCUMENTS,&receipt);
  if(!b||!b->exact_money)return 0;
  int receipt_id=b->id;
  db_doc_line_t purchase={.document_id=receipt_id,.item_id=item_id,.vat_rate_id=sale.vat_rate_id,.quantity=2,.price=1};
  if(!send_db_message(ib,dbInsert,TABLE_DOC_LINES,&purchase)||!ledger_post(ib,cfg,receipt_id))return 0;
  draft.id=0;draft.posted=false;draft.correction_of=0;
  snprintf(draft.number,sizeof(draft.number),"%s",number?number:"");
  snprintf(draft.date,sizeof(draft.date),"%s",sale_date);
  snprintf(draft.tax_date,sizeof(draft.tax_date),"%s",sale_date);
  snprintf(draft.supply_date,sizeof(draft.supply_date),"%s",sale_date);
  snprintf(draft.due_date,sizeof(draft.due_date),"%s","2026-04-15");
  snprintf(draft.shipment_reference,sizeof(draft.shipment_reference),"QA shipment QA-01 %s",sale_date);
  const db_document_t *d=(const void*)send_db_message(ib,dbInsert,TABLE_DOCUMENTS,&draft);
  if(!d||!d->exact_money)return 0;
  int id=d->id;
  sale.id=0;sale.document_id=id;sale.item_id=item_id;sale.quantity=1;
  if(!send_db_message(ib,dbInsert,TABLE_DOC_LINES,&sale))return 0;
  return id; // actual native draft; the caller explicitly posts and verifies
}
#endif
