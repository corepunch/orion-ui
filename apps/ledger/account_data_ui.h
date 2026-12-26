#ifndef LEDGER_ACCOUNT_DATA_UI_H
#define LEDGER_ACCOUNT_DATA_UI_H
#include "ledger.h"

// True only when the user explicitly asks to export the currently open book.
bool ledger_account_data_open(window_t *parent, bool appwrite_book);
#endif
