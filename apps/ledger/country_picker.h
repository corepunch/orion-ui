#ifndef LEDGER_COUNTRY_PICKER_H
#define LEDGER_COUNTRY_PICKER_H
#include "ledger.h"

// Returns the catalog row selected after displaying its authored scope, or NULL on cancel.
const db_configuration_t *ledger_pick_configuration(window_t *parent);
// Names come only from the deployment-selected reviewed cloud sample config.
typedef struct { int configuration_id; char organization[160]; char country[160]; char code[32]; } ledger_demo_choice_t;
size_t ledger_demo_choices(database_t *catalog,const char *share,ledger_demo_choice_t *out,size_t cap);
const db_configuration_t *ledger_pick_demo(window_t *parent);
#endif
