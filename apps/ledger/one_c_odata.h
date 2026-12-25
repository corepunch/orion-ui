#ifndef LEDGER_ONE_C_ODATA_H
#define LEDGER_ONE_C_ODATA_H
#include "ledger.h"
// Read just the supported UNF catalogs: no 1C write endpoint and no cloud credentials.
bool ledger_odata_catalogs(const char *share,const char *url,const char *user,const char *pass,
                          char **xml,size_t *len,int *count,char *error,size_t capacity);
#endif
