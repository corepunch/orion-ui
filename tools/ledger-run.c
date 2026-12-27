// Headless host for trusted local Lua. Business operations live in share/automation.
#include "apps/ledger/ledger.h"
#include "apps/ledger/service_jurisdictions.h"
#include <platform/platform.h>
#include <errno.h>
#include <limits.h>

ledger_t *g_ledger;
#include "apps/ledger/config_data.c"
#include "apps/ledger/ledger_ib.c"
#include "apps/ledger/inventory.c"
#include "apps/ledger/ledger_script.c"
#include "apps/ledger/posting.c"
#include "apps/ledger/management_report.c"
#include "apps/ledger/print.c"
#include "apps/ledger/payload.c"
#include "apps/ledger/issued_original.c"
#include "apps/ledger/supplier_original.c"
#include "apps/ledger/bank_statement.c"
#include "apps/ledger/home.c"

#ifdef LEDGER_TRUSTED_INTENT_PROTOTYPE
// The worker exists only in explicitly gated builds. The sandbox owns the
// input/output channels; no user-controlled destination, path or script.
static bool trusted_emit_result(const char *path) {
  FILE *f=fopen(path,"rb");
  if(!f)return false;
  bool ok=fseek(f,0,SEEK_END)==0;
  long size=ok?ftell(f):-1;
  ok=size>0&&size<=128*1024&&fseek(f,0,SEEK_SET)==0;
  unsigned char buffer[4096];
  long left=size;
  while(ok&&left>0){
    size_t n=left<(long)sizeof(buffer)?(size_t)left:sizeof(buffer);
    if(fread(buffer,1,n,f)!=n||fwrite(buffer,1,n,stdout)!=n)ok=false;
    left-=(long)n;
  }
  if(fclose(f)!=0)ok=false;
  return ok&&fflush(stdout)==0;
}
#endif

int main(int argc, char **argv) {
  // Offline public release metadata, no company, accounting data or network access.
  if(argc==3 && !strcmp(argv[1],"--print-business-profile")) {
    const ledger_builtin_t *r=service_bundle_record(ledger_builtin_profiles,argv[2]);
    if(!r)return 2;
    fputs(r->text,stdout);return 0;
  }
  ledger_t state = {0};
  g_ledger = &state;
  const char *configuration = "ru-2026", *data = NULL, *script = NULL, *request = NULL, *share = NULL;
  const char *profile_file=NULL;
  const char *intent=NULL,*actor=NULL,*event_date=NULL,*reason=NULL;
  int intent_document=0,intent_form=0;
  bool write = false, trusted_result = false;
  for (int i = 1; i < argc; i++) {
    if (!strcmp(argv[i], "--write")) write = true;
    else if (!strcmp(argv[i],"--trusted-result")&&!trusted_result)trusted_result=true;
    else if (i + 1 < argc && !strcmp(argv[i], "--config")) configuration = argv[++i];
    else if (i + 1 < argc && !strcmp(argv[i], "--data")) data = argv[++i];
    else if (i + 1 < argc && !strcmp(argv[i], "--script")) script = argv[++i];
    else if (i + 1 < argc && !strcmp(argv[i], "--request")) request = argv[++i];
    else if (i + 1 < argc && !strcmp(argv[i], "--business-profile") && !profile_file) profile_file=argv[++i];
    else if (i + 1 < argc && !strcmp(argv[i], "--share")) share = argv[++i];
    else if(i+1<argc&&!strcmp(argv[i],"--trusted-intent")&&!intent)intent=argv[++i];
    else if(i+1<argc&&!strcmp(argv[i],"--verified-actor")&&!actor)actor=argv[++i];
    else if(i+1<argc&&!strcmp(argv[i],"--event-date")&&!event_date)event_date=argv[++i];
    else if(i+1<argc&&!strcmp(argv[i],"--reason")&&!reason)reason=argv[++i];
    else if(i+1<argc&&(!strcmp(argv[i],"--document-id")||!strcmp(argv[i],"--form-id"))){
      bool doc=!strcmp(argv[i],"--document-id");char *end=NULL;
      const char *raw=argv[++i];errno=0;long value=strtol(raw,&end,10);
      if(errno||!end||*end||value<=0||value>INT_MAX||(doc?intent_document:intent_form))return 2;
      if(doc)intent_document=(int)value;else intent_form=(int)value;
    }
    else { fprintf(stderr, "Usage: ledger-run --data DIR (--script FILE | --request FILE [--business-profile LOCK]) [--config CODE] [--share DIR] [--write]\n"); return 2; }
  }
#ifndef LEDGER_TRUSTED_INTENT_PROTOTYPE
  if(intent||trusted_result)return 2;  // never available in standard public/headless builds
#endif
  bool trusted_nz=intent&&!strcmp(configuration,"nz-2026")&&
    (!strcmp(intent,"post")||!strcmp(intent,"issue-original")||!strcmp(intent,"cancel-unpaid"));
  if(intent){
    if(!trusted_nz||!write||script||request||profile_file||!intent_document||!actor||strncmp(actor,"appwrite:",9)||
       !actor[9]||strlen(actor)>=sizeof(state.archive_actor))return 2;
    if(!strcmp(intent,"post")&&(intent_form||event_date||reason))return 2;
    if(!strcmp(intent,"issue-original")&&(!intent_form||event_date||reason))return 2;
    if(!strcmp(intent,"cancel-unpaid")&&(intent_form||!event_date||!reason))return 2;
    snprintf(state.archive_actor,sizeof(state.archive_actor),"%s",actor);
    state.trusted_transient_intent=true;
    snprintf(state.configuration,sizeof(state.configuration),"%s",configuration);
  }else if(actor||event_date||reason||intent_form||intent_document||trusted_result)return 2;
  if (!data || ((!!script + !!request + !!intent)!=1) || strchr(configuration, '/') || strchr(configuration, '\\') ||
      (request && !ledger_request_config(configuration))) {
    fprintf(stderr, "[ledger-run] --data and exactly one of --script or --request are required; request mode requires a published Ledger jurisdiction\n");
    if (request) puts("{\"ok\":false,\"error\":\"invalid invocation\"}"); return 2;
  }
  // Fail before even creating a new book/directory. A read-only profile is
  // a ceiling, independent of the authorized caller's role and --write.
  const ledger_builtin_t *selected=service_profile_from_file(profile_file);
  if (!selected || (profile_file && !request)) {
    if(request) puts("{\"ok\":false,\"error\":\"unrecognized shipped profile lock\"}");
    return 2;
  }
  if(selected->read_only) write=false;
  char default_share[LEDGER_PATH_MAX * 2];
  if (!share) {
    snprintf(default_share, sizeof(default_share), "%s/../share/ledger", ui_get_exe_dir());
    if (!axPathExists(default_share)) snprintf(default_share, sizeof(default_share), "%s/../../apps/ledger/share", ui_get_exe_dir());
    share = default_share;
  }
  if (snprintf(state.config_dir, sizeof(state.config_dir), "%s/configurations/%s", share, configuration) >= (int)sizeof(state.config_dir) ||
      snprintf(state.data_dir, sizeof(state.data_dir), "%s", data) >= (int)sizeof(state.data_dir)) return 2;
  char cfg_path[LEDGER_PATH_MAX * 2], ib_path[LEDGER_PATH_MAX * 2];
  snprintf(cfg_path, sizeof(cfg_path), "%s/configuration.lua", state.config_dir);
  snprintf(ib_path, sizeof(ib_path), "%s/infobase.xml", data);
  if (!axPathExists(cfg_path) || (write && !axMkDir(data) && !axPathExists(data))) {
    fprintf(stderr, "[ledger-run] configuration or data directory unavailable\n");
    if (request) puts("{\"ok\":false,\"error\":\"data unavailable\"}"); return 1;
  }
  DB_CLASS(db_schema_xml);
  DB_CLASS(ledger_ib);
  bool fresh = !axPathExists(ib_path);
  if(intent&&fresh)return 2;
  if (request && fresh && !write) {
    puts("{\"ok\":false,\"error\":\"new infobase requires write mode\"}"); return 0;
  }
  state.cfg = ledger_open_configuration("cfg",cfg_path);
  if ((request||intent) && state.cfg) {
    const db_setting_t *settings=(const void*)send_db_message(state.cfg,dbFind,TABLE_SETTINGS,(void*)(intptr_t)1);
    if(!settings || strcmp(settings->code,configuration)) {
      destroy_database(state.cfg);puts("{\"ok\":false,\"error\":\"configuration identity mismatch\"}");return 2;
    }
  }
  state.ib = create_database_with_schema("ib", "ledger_ib", &ledger_ib_schema, ib_path);
  if (!state.cfg || !state.ib || !ledger_supplier_profile_ok(state.ib,configuration) || !ledger_originals_validate(state.ib)) {
    fprintf(stderr, "[ledger-run] cannot open databases\n");
    if (request) puts("{\"ok\":false,\"error\":\"cannot open databases\"}");
    if (state.ib) database_discard_on_destroy(state.ib);
    destroy_database(state.ib); destroy_database(state.cfg); return 1;
  }
  register_database("cfg", state.cfg);
  register_database("ib", state.ib);
  if (request && fresh) {
    state.ib->dirty = true;
    if (!send_db_message(state.ib, dbSave, 0, NULL)) {
      fprintf(stderr, "[ledger-run] cannot initialize infobase\n");
      database_discard_on_destroy(state.ib); destroy_database(state.ib); destroy_database(state.cfg);
      return 1;
    }
  }
  char error[1024] = "cannot open script runtime";
  char *response = request ? calloc(1, 1024 * 1024) : NULL;
  bool ok = ledger_script_open(state.config_dir, state.data_dir);
  if(ok&&intent){
    db_issued_original_t evidence;
    if(!strcmp(intent,"post")){
      ledger_recalc_document(state.ib,state.cfg,intent_document);
      ok=ledger_post(state.ib,state.cfg,intent_document);
    }
    else if(!strcmp(intent,"issue-original"))ok=ledger_original_issue(intent_document,intent_form,&evidence,error,sizeof(error));
    else ok=issue_full_supply_correction(&nz_correction,intent_document,event_date,reason,&evidence,error,sizeof(error),true);
  }else if(ok)ok=request?response&&ledger_script_service_with_profile(selected->text,request,write,response,1024 * 1024):
                    ledger_script_run(script,write,error,sizeof(error));
  if (!ok && !request) fprintf(stderr, "[ledger-run] %s\n", error);
  if (ok && write && state.ib->dirty && !send_db_message(state.ib, dbSave, 0, NULL)) {
    fprintf(stderr, "[ledger-run] cannot save infobase\n"); ok = false;
    if (response) response[0] = '\0';
  }
#ifdef LEDGER_TRUSTED_INTENT_PROTOTYPE
  if(ok&&trusted_result&&!trusted_emit_result(ib_path))ok=false;
#endif
  bool delivered = request && response && response[0];
  if (request) puts(delivered ? response : "{\"ok\":false,\"error\":\"request failed\"}");
  free(response);
  state.ib->dirty = false;  // save only explicitly above, never from a failing run
  state.cfg->dirty = false;
  ledger_script_close();
  destroy_database(state.ib);
  destroy_database(state.cfg);
  return ok || delivered ? 0 : 1;
}
