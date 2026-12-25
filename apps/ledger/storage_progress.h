#ifndef LEDGER_STORAGE_PROGRESS_H
#define LEDGER_STORAGE_PROGRESS_H
#include "ledger.h"
// Drives only the modal event loop while a single bounded provider request runs.
// The job may access its private transport only; never UI or accounting objects.
bool ledger_storage_wait(window_t *parent,const char *label,bool (*run)(void *),void *context);
#endif
