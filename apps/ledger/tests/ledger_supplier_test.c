#include "test_framework.h"
#include "apps/ledger/ledger.h"
#include "apps/ledger/tests/test_databases.h"
#include <orion/user/file.h>
#define PROFILE "apps/ledger/share/configurations/de-2026/"
static ledger_t book;
static char *read_bytes(const char *path,size_t *size){
  FILE *f=fopen(path,"rb");if(!f)return NULL;
  if(fseek(f,0,SEEK_END)){fclose(f);return NULL;}
  long n=ftell(f);if(n<=0||fseek(f,0,SEEK_SET)){fclose(f);return NULL;}
  char *data=malloc((size_t)n+1);if(!data){fclose(f);return NULL;}
  bool ok=fread(data,1,(size_t)n,f)==(size_t)n;fclose(f);
  if(!ok){free(data);return NULL;}data[n]=0;*size=(size_t)n;return data;
}
static void *get_row(database_t *db,int table,int id){
  return (void*)send_db_message(db,dbFind,table,(void*)(intptr_t)id);
}
static int make_purchase(database_t *ib,database_t *cfg,int supplier,int item){
  db_document_t draft={.doc_type_id=16,.counterparty_id=supplier,.date="2027-01-03",.supply_date="2027-01-03",.tax_date="2027-01-03",.due_date="2027-01-03",.supply_kind="de_consultancy",.tax_scheme="ordinary",.comment="Original source QA-SUPPLIER-1"};
  const db_document_t *d=(const void*)send_db_message(ib,dbInsert,TABLE_DOCUMENTS,&draft);
  if(!d)return 0;int id=d->id;
  db_doc_line_t line={.document_id=id,.item_id=item,.vat_rate_id=1,.quantity=1.500,.price=13.37};
  if(!send_db_message(ib,dbInsert,TABLE_DOC_LINES,&line)||!ledger_post(ib,cfg,id))return 0;
  return id;
}
static bool reject_provider_write(void *context,const void *bytes,size_t size){
  (void)bytes;(void)size;(*(int*)context)++;return false;
}
static void test_received_supplier(void){
  TEST("Local native supplier receipt: exact source binding, immutable retained bytes, v11 reopen and recovery");
  DB_CLASS(db_schema_xml);DB_CLASS(ledger_ib);g_ledger=&book;
  memset(&book,0,sizeof(book));snprintf(book.configuration,sizeof(book.configuration),"de-2026");
  snprintf(book.config_dir,sizeof(book.config_dir),PROFILE);
  snprintf(book.share_dir,sizeof(book.share_dir),"apps/ledger/share");
  database_t *cfg=ledger_open_configuration("cfg",PROFILE "configuration.lua");
  database_t *ib=ledger_test_writable_seed("ib","ledger_ib",ledger_local_book_schema(),PROFILE "demo.xml");
  ASSERT(cfg&&ib,"open disposable exact local German book");book.cfg=cfg;book.ib=ib;register_database("cfg",cfg);register_database("ib",ib);
  char path[LEDGER_PATH_MAX],dir[LEDGER_PATH_MAX];
  snprintf(path,sizeof(path),"%s",ib->source_path);snprintf(dir,sizeof(dir),"%s",path);
  char *slash=strrchr(dir,'/');ASSERT_NOT_NULL(slash);*slash=0;
  snprintf(book.data_dir,sizeof(book.data_dir),"%s",dir);
  ASSERT_TRUE(ledger_script_open(book.config_dir,book.data_dir)&&ledger_repost_all(ib,cfg));
  db_organization_t org=*(db_organization_t*)get_row(ib,TABLE_ORGANIZATIONS,1);
  snprintf(org.registration_kind,sizeof(org.registration_kind),"vat");
  ASSERT_TRUE(send_db_message(ib,dbUpdate,TABLE_ORGANIZATIONS,&org));
  db_counterparty_t vendor={.name="Synthetic consultancy GmbH",.country_code="DE",.vat_id="DE999111222",.registration_kind="vat",.address="Synthetic supplier address"};
  const db_counterparty_t *party=(const void*)send_db_message(ib,dbInsert,TABLE_COUNTERPARTIES,&vendor);ASSERT_NOT_NULL(party);int supplier=party->id;
  db_item_t service={.name="Synthetic hourly consultancy",.sku="QA-CONSULT",.unit_id=4,.vat_rate_id=1,.kind="service"};
  const db_item_t *item=(const void*)send_db_message(ib,dbInsert,TABLE_ITEMS,&service);ASSERT_NOT_NULL(item);int item_id=item->id;
  int id=make_purchase(ib,cfg,supplier,item_id),other=make_purchase(ib,cfg,supplier,item_id);
  ASSERT(id>0&&other>0,"two actual exact purchases");ASSERT_TRUE(send_db_message(ib,dbSave,0,NULL));
  size_t source_size=0,pre_size=0;
  char *source=read_bytes("apps/ledger/tests/fixtures/de-supplier-original.xml",&source_size);
  char *pre=read_bytes(path,&pre_size);ASSERT(source&&pre&&strstr(pre,"orion-version=\"9\""),"ordinary local book before archive remains v9");
  db_supplier_original_t review,forged;
  ASSERT_TRUE(ledger_supplier_review(ib,cfg,id,(const unsigned char*)source,source_size,&review));
  ASSERT(!strcmp(review.source_number,"QA-SUPPLIER-1")&&review.counterparty_id==supplier&&review.posting_revision_id>0,"source ID and exact posted identity");
  size_t after_review_size=0;char *after_review=read_bytes(path,&after_review_size);
  ASSERT(after_review&&after_review_size==pre_size&&!memcmp(after_review,pre,pre_size),"review alone does not write the book");free(after_review);
  forged=review;forged.source_number[0]='X';
  ASSERT_FALSE(ledger_supplier_retain(ib,cfg,id,(const unsigned char*)source,source_size,&forged));
  char *bad=strstr(source,"23.87"); ASSERT_NOT_NULL(bad);bad[4]='8';
  ASSERT_FALSE(ledger_supplier_review(ib,cfg,id,(const unsigned char*)source,source_size,&forged));bad[4]='7';
  const char *from[]={"DE999111222","DE123456789","unitCode=\"HUR\"","<cbc:Percent>19</cbc:Percent>",
    "<cbc:InvoiceTypeCode>380</cbc:InvoiceTypeCode>","</cac:Price>","<cbc:ID>QA-SUPPLIER-1</cbc:ID>","</Invoice>"};
  const char *to[]={"DE999111223","DE123456788","unitCode=\"C62\"","<cbc:Percent>7</cbc:Percent>",
    "<cbc:InvoiceTypeCode>381</cbc:InvoiceTypeCode>","<cbc:BaseQuantity>2</cbc:BaseQuantity></cac:Price>",
    "<cbc:ID>QA-SUPPLIER-1</cbc:ID><cbc:ID>OTHER</cbc:ID>","<cac:AllowanceCharge/></Invoice>"};
  for(size_t n=0;n<sizeof(from)/sizeof(from[0]);n++){
    const char *pos=strstr(source,from[n]);ASSERT_NOT_NULL(pos);
    size_t off=(size_t)(pos-source),oldlen=strlen(from[n]),newlen=strlen(to[n]),changed_size=source_size-oldlen+newlen;
    char *changed=malloc(changed_size);ASSERT_NOT_NULL(changed);
    memcpy(changed,source,off);memcpy(changed+off,to[n],newlen);
    memcpy(changed+off+newlen,pos+oldlen,source_size-off-oldlen);
    bool accepted=ledger_supplier_review(ib,cfg,id,(const unsigned char*)changed,changed_size,&forged);
    free(changed);ASSERT_FALSE(accepted);
  }
  const char dtd[]="<!DOCTYPE Invoice [<!ENTITY untrusted SYSTEM \"file:///nonexistent-synthetic\">]>";
  char *untrusted=malloc(sizeof(dtd)-1+source_size);ASSERT_NOT_NULL(untrusted);
  memcpy(untrusted,dtd,sizeof(dtd)-1);memcpy(untrusted+sizeof(dtd)-1,source,source_size);
  bool dtd_accepted=ledger_supplier_review(ib,cfg,id,(const unsigned char*)untrusted,sizeof(dtd)-1+source_size,&forged);
  free(untrusted);ASSERT_FALSE(dtd_accepted);
  ASSERT_TRUE(ledger_supplier_retain(ib,cfg,id,(const unsigned char*)source,source_size,&review));
  ASSERT_TRUE(ledger_supplier_originals_validate(ib));ASSERT_TRUE(ledger_originals_validate(ib));
  db_supplier_original_t retained;
  ASSERT(ledger_supplier_original_find(ib,id,&retained)>0,"retained receipt is discoverable");
  ASSERT_EQUAL(ledger_count_references(ib,TABLE_ENTRIES,"document_id",id),2);
  ASSERT_FALSE(ledger_supplier_review(ib,cfg,other,(const unsigned char*)source,source_size,&forged));
  ASSERT_FALSE(send_db_message(ib,dbUpdate,TABLE_SUPPLIER_ORIGINALS,&retained));
  ASSERT_FALSE(send_db_message(ib,dbDelete,TABLE_SUPPLIER_ORIGINALS,(void*)(intptr_t)retained.id));
  size_t current_size=0;char *current=read_bytes(path,&current_size);
  ASSERT(current&&strstr(current,"orion-version=\"11\""),"first source receipt advances only this local book to v11");
  ASSERT(!db_schema_table_named(ledger_appwrite_book_schema(),"supplier_originals")&&ledger_appwrite_book_schema()->version==10,"native cloud projection excludes both local archive tables and refuses v11");
  db_schema_def_t old=*ledger_local_book_schema();old.version=10;old.table_count-=2;
  ASSERT_NULL(create_database_with_schema_readonly("old","db_schema_xml",&old,path));
  ASSERT_NULL(create_database_with_schema_readonly("cloud","db_schema_xml",ledger_appwrite_book_schema(),path));
  ASSERT_TRUE(ledger_supplier_profile_ok(ib,"de-2026"));ASSERT_FALSE(ledger_supplier_profile_ok(ib,"nz-2026"));
  database_t *cloud=create_database_with_schema("ib","ledger_ib",ledger_appwrite_book_schema(),"");
  ASSERT_NOT_NULL(cloud);int writes=0;
  ASSERT_FALSE(db_schema_xml_open_provider(cloud,current,current_size,reject_provider_write,&writes));
  database_discard_on_destroy(cloud);destroy_database(cloud);ASSERT_EQUAL(writes,0);
  // A forged v10 version tag with unknown v11 evidence cannot be silently loaded.
  char *version=strstr(current,"orion-version=\"11\"");ASSERT_NOT_NULL(version);
  version[strlen("orion-version=\"1")]='0';
  cloud=create_database_with_schema("ib","ledger_ib",ledger_appwrite_book_schema(),"");ASSERT_NOT_NULL(cloud);
  ASSERT_FALSE(db_schema_xml_open_provider(cloud,current,current_size,reject_provider_write,&writes));
  database_discard_on_destroy(cloud);destroy_database(cloud);ASSERT_EQUAL(writes,0);
  version[strlen("orion-version=\"1")]='1';
  static const char forged_root[]="<ib orion-version=\"10\"><supplier_originals><supplier_original id=\"1\"/></supplier_originals></ib>";
  cloud=create_database_with_schema("ib","ledger_ib",ledger_appwrite_book_schema(),"");ASSERT_NOT_NULL(cloud);
  ASSERT_FALSE(db_schema_xml_open_provider(cloud,forged_root,sizeof(forged_root)-1,reject_provider_write,&writes));
  database_discard_on_destroy(cloud);destroy_database(cloud);ASSERT_EQUAL(writes,0);


  char output[2048],output2[2048];
  snprintf(output,sizeof(output),"%s/supplier-source.xml",dir);
  snprintf(output2,sizeof(output2),"%s/supplier-source-reopened.xml",dir);
  ASSERT_TRUE(ledger_supplier_export(ib,retained.id,output));ASSERT_FALSE(ledger_supplier_export(ib,retained.id,output));
  size_t size=0;char *bytes=read_bytes(output,&size);
  ASSERT(bytes&&size==source_size&&!memcmp(bytes,source,size),"original source bytes, not regenerated output");free(bytes);
  database_discard_on_destroy(ib);destroy_database(ib);book.ib=ib=create_database_with_schema("ib","ledger_ib",ledger_local_book_schema(),path);
  ASSERT_NOT_NULL(ib);register_database("ib",ib);ASSERT_TRUE(ledger_originals_validate(ib));
  db_counterparty_t edited=*(db_counterparty_t*)get_row(ib,TABLE_COUNTERPARTIES,supplier);snprintf(edited.name,sizeof(edited.name),"Later master name");
  ASSERT_TRUE(send_db_message(ib,dbUpdate,TABLE_COUNTERPARTIES,&edited));
  ASSERT_TRUE(ledger_supplier_export(ib,retained.id,output2));bytes=read_bytes(output2,&size);
  ASSERT(bytes&&size==source_size&&!memcmp(bytes,source,size),"reopen and later master edit cannot alter retained source");free(bytes);
  char separate[2048],backup[2048];snprintf(separate,sizeof(separate),"%s/recovery.xml",dir);snprintf(backup,sizeof(backup),"%s/recovery.xml.bak",dir);
  ASSERT_TRUE(file_write_new(separate,current,current_size));ASSERT_TRUE(file_write_new(backup,pre,pre_size));
  ASSERT_NULL(db_schema_xml_open_backup("reviewed","ledger_ib",ledger_local_book_schema(),separate));
  remove(backup);ASSERT_TRUE(file_write_new(backup,current,current_size));
  database_t *recovered=db_schema_xml_open_backup("reviewed","ledger_ib",ledger_local_book_schema(),separate);
  ASSERT(recovered&&ledger_originals_validate(recovered),"preserving complete local v11 backup allowed");database_discard_on_destroy(recovered);destroy_database(recovered);
  char corrupt[2048];snprintf(corrupt,sizeof(corrupt),"%s/corrupt.xml",dir);
  char *chunk=strstr(current,"<supplier_original_chunk ");ASSERT_NOT_NULL(chunk);
  char *data=strstr(chunk,"data=\"");ASSERT_NOT_NULL(data);data[6]=data[6]=='A'?'B':'A';
  ASSERT_TRUE(file_write_new(corrupt,current,current_size));
  database_t *damaged=create_database_with_schema_readonly("reviewed","db_schema_xml",ledger_local_book_schema(),corrupt);
  ASSERT(damaged&&!ledger_originals_validate(damaged),"corrupted source bytes rejected on open");destroy_database(damaged);
  free(source);free(pre);free(current);ledger_script_close();database_discard_on_destroy(ib);destroy_database(ib);destroy_database(cfg);
  PASS();
}
#define V5_CHECK(x) do { if(!(x)){fprintf(stderr,"archive witness failure line %d: %s\n",__LINE__,#x);return 1;} }while(0)
static int verify_v5_archive(const char *input,const char *output){
  FILE *f=fopen(input,"rb");V5_CHECK(f && !fseek(f,0,SEEK_END));
  long size=ftell(f);V5_CHECK(size>0&&!fseek(f,0,SEEK_SET));char *xml=malloc((size_t)size);V5_CHECK(xml&&fread(xml,1,(size_t)size,f)==(size_t)size);fclose(f);
  DB_CLASS(db_schema_xml);DB_CLASS(ledger_ib);g_ledger=&book;
  snprintf(book.configuration,sizeof(book.configuration),"de-2026");
  snprintf(book.config_dir,sizeof(book.config_dir),"apps/ledger/share/configurations/de-2026");
  book.cfg=ledger_open_configuration("cfg","apps/ledger/share/configurations/de-2026/configuration.lua");V5_CHECK(book.cfg);
  book.ib=create_database_with_schema("ib","ledger_ib",ledger_local_book_schema(),"");V5_CHECK(book.ib);
  int writes=0;V5_CHECK(db_schema_xml_open_provider(book.ib,xml,(size_t)size,reject_provider_write,&writes));free(xml);V5_CHECK(!book.ib->source_path[0]);
  register_database("cfg",book.cfg);register_database("ib",book.ib);
  V5_CHECK(ledger_originals_validate(book.ib));V5_CHECK(ledger_supplier_originals_validate(book.ib));
  V5_CHECK(ledger_supplier_profile_ok(book.ib,"de-2026"));
  db_supplier_original_t receipt;V5_CHECK(ledger_supplier_original_find(book.ib,11,&receipt)==1);
  V5_CHECK(receipt.id==1&& receipt.posting_revision_id==10&&receipt.counterparty_id==5&&receipt.size==2711);
  V5_CHECK(!strcmp(receipt.sha256,"ce368c397d47a42ad169413e548c45849212acb2d3df9871a5e67bf2d09d7e8d"));
  const db_document_t *d=(void*)send_db_message(book.ib,dbFind,TABLE_DOCUMENTS,(void*)(intptr_t)11);
  V5_CHECK(d&&d->posted&&d->exact_money&&d->doc_type_id==16&&d->amount_minor==2006&&d->vat_minor==381&&d->total_minor==2387);
  const db_counterparty_t *party=(void*)send_db_message(book.ib,dbFind,TABLE_COUNTERPARTIES,(void*)(intptr_t)5);
  V5_CHECK(party&&!strcmp(party->name,"Synthetic renamed supplier after capture"));
  V5_CHECK(ledger_supplier_export(book.ib,receipt.id,output));
  V5_CHECK(!ledger_supplier_export(book.ib,receipt.id,output));
  V5_CHECK(writes==0);
  database_discard_on_destroy(book.ib);destroy_database(book.ib);destroy_database(book.cfg);
  printf("Native v11 provider opened read-only, exact 20.06 + 3.81 = 23.87, received source exported; zero writes.\n");
  return 0;
}

#undef V5_CHECK
int main(int argc,char **argv){
  if(argc==4&&!strcmp(argv[1],"--verify-v5-archive"))return verify_v5_archive(argv[2],argv[3]);
  if(argc!=1)return 2;
  TEST_START("Ledger local supplier original");test_received_supplier();TEST_END();
}
