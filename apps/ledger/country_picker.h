#ifndef LEDGER_COUNTRY_PICKER_H
#define LEDGER_COUNTRY_PICKER_H
#include "ledger.h"

// Returns the catalog row selected after displaying its authored scope, or NULL on cancel.
const db_configuration_t *ledger_pick_configuration(window_t *parent);
#endif
