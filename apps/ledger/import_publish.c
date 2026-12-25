// One atomic publication boundary for every supported 1C input. The parsers
// interpret records; this wrapper only owns persistence to the chosen book.
#include "import_internal.h"

struct ledger_import_review_s {
  database_t *ib, *cfg;  // borrowed for the synchronous modal
  xmlDocPtr xml;         // owned; consumed once, or discarded on Cancel
  ledger_import_format_t kind;
};

ledger_import_review_t *ledger_import_review_open(database_t *ib, database_t *cfg,
    const char *path, ledger_import_format_t kind, ledger_import_summary_t *out) {
  if (!ib || !cfg || !path || !out || !ledger_import_allowed(cfg, kind)) return NULL;
  if (kind != LEDGER_IMPORT_EXCHANGE && kind != LEDGER_IMPORT_STAGE && kind != LEDGER_IMPORT_ONECD) return NULL;
  memset(out, 0, sizeof(*out));
  xmlDocPtr xml = xmlReadFile(path, NULL, XML_PARSE_NONET | XML_PARSE_NOBLANKS | XML_PARSE_HUGE);
  bool ok = kind == LEDGER_IMPORT_EXCHANGE ? ledger_ed_summary(xml, out) : ledger_stage_summary(xml, &out->stage);
  ledger_import_review_t *review = ok ? malloc(sizeof(*review)) : NULL;
  if (!review) {
    if (xml) xmlFreeDoc(xml);
    return NULL;
  }
  *review = (ledger_import_review_t){ .ib = ib, .cfg = cfg, .xml = xml, .kind = kind };
  return review;
}

void ledger_import_review_close(ledger_import_review_t *review) {
  if (!review) return;
  if (review->xml) xmlFreeDoc(review->xml);
  free(review);
}

typedef struct {
  ledger_import_format_t kind;
  const char *path;                  // command line / batch import
  ledger_import_review_t *review;    // confirmed desktop import
  const void *bytes; size_t length;  // in-memory read-only catalog service
} import_input_t;

static bool apply_input(const import_input_t *input, database_t *ib, database_t *cfg,
                        ledger_import_t *exchange, ledger_stage_import_t *stage) {
  if (input->review) {
    xmlDocPtr xml = input->review->xml;
    input->review->xml = NULL;
    return stage ? ledger_stage_take(ib, cfg, xml, stage) : ledger_ed_take(ib, cfg, xml, exchange);
  }
  switch (input->kind) {
    case LEDGER_IMPORT_EXCHANGE: return ledger_import_enterprisedata(ib, cfg, input->path, exchange);
    case LEDGER_IMPORT_STAGE: return ledger_import_stage(ib, cfg, input->path, stage);
    case LEDGER_IMPORT_ONECD: return ledger_import_converted_1cd(ib, cfg, input->path, stage);
    case LEDGER_IMPORT_ODATA: return ledger_import_stage_memory(ib, cfg, input->bytes, input->length, stage);
    default: return false;
  }
}

static bool publish_one_c(database_t *ib, database_t *cfg, const import_input_t *input,
                          ledger_import_t *exchange, ledger_stage_import_t *stage) {
  if (!ib || !cfg || (!stage) == (!exchange) || (input->kind == LEDGER_IMPORT_EXCHANGE) != (exchange != NULL)) return false;
  char *error = stage ? stage->error : exchange->error;
  size_t cap = stage ? sizeof(stage->error) : sizeof(exchange->error);
  if (!ledger_import_allowed(cfg, input->kind)) {
    snprintf(error, cap, "%s", ui_tr(LEDGER_IMPORT_DISABLED));
    return false;
  }
  if (!send_db_message(ib, dbBeginChanges, 0, NULL)) {
    snprintf(error, cap, "%s", ui_tr("Cannot start the import transaction."));
    return false;
  }
  bool ok = apply_input(input, ib, cfg, exchange, stage);
  if (ok && !send_db_message(ib, dbSave, 0, NULL)) {
    snprintf(error, cap, "%s", ui_tr("Import not confirmed. Changes were rolled back in this session. Reopen the book before retrying."));
    ok = false;
  }
  if (!ok) {
    send_db_message(ib, dbRevertChanges, 0, NULL);
    if (stage) ledger_apply_extensions(ib, cfg);
    return false;
  }
  return send_db_message(ib, dbCommitChanges, 0, NULL) != 0;
}

bool ledger_import_publish(database_t *ib, database_t *cfg, const char *path, ledger_import_t *exchange, ledger_stage_import_t *stage) {
  import_input_t in = { .kind = stage ? LEDGER_IMPORT_STAGE : LEDGER_IMPORT_EXCHANGE, .path = path };
  return path && publish_one_c(ib, cfg, &in, exchange, stage);
}
bool ledger_publish_catalog_stage(database_t *ib, database_t *cfg, const void *bytes, size_t n, ledger_stage_import_t *stage) {
  import_input_t in = { .kind = LEDGER_IMPORT_ODATA, .bytes = bytes, .length = n };
  return bytes && publish_one_c(ib, cfg, &in, NULL, stage);
}
bool ledger_publish_converted_1cd(database_t *ib, database_t *cfg, const char *path, ledger_stage_import_t *stage) {
  import_input_t in = { .kind = LEDGER_IMPORT_ONECD, .path = path };
  return path && publish_one_c(ib, cfg, &in, NULL, stage);
}
bool ledger_import_review_publish(database_t *ib, database_t *cfg, ledger_import_review_t *review,
                                  ledger_import_t *exchange, ledger_stage_import_t *stage) {
  if (!review || !review->xml || review->ib != ib || review->cfg != cfg) return false;
  import_input_t in = { .kind = review->kind, .review = review };
  return publish_one_c(ib, cfg, &in, exchange, stage);
}
