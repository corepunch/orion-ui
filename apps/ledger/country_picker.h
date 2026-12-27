#ifndef LEDGER_COUNTRY_PICKER_H
#define LEDGER_COUNTRY_PICKER_H
#include "ledger.h"

// Returns the catalog row selected after displaying its authored scope, or NULL on cancel.
const db_configuration_t *ledger_pick_configuration(window_t *parent);
typedef struct { const db_configuration_t *profile; char organization[160]; } ledger_demo_choice_t;
ledger_demo_choice_t ledger_demo_choice(database_t *catalog,const char *reviewed,const char *name);
bool ledger_confirm_demo(window_t *parent,const ledger_demo_choice_t *demo);
#endif
