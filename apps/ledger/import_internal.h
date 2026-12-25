// Private import/parser boundary. The *_take functions always free their supplied document.
#ifndef LEDGER_IMPORT_INTERNAL_H
#define LEDGER_IMPORT_INTERNAL_H
#include "ledger.h"
#include <libxml/parser.h>
bool ledger_ed_summary(xmlDocPtr, ledger_import_summary_t *);
bool ledger_stage_summary(xmlDocPtr, ledger_stage_header_t *);
bool ledger_ed_take(database_t *,database_t *,xmlDocPtr,ledger_import_t *);
bool ledger_stage_take(database_t *,database_t *,xmlDocPtr,ledger_stage_import_t *);
#endif
