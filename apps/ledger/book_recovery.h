#ifndef LEDGER_BOOK_RECOVERY_H
#define LEDGER_BOOK_RECOVERY_H
#include "ledger.h"
bool ledger_retired_profile(const char *code);
bool ledger_archive_bytes(const char *share,const char *code,const void *xml,size_t length,
                          const char *new_dir,char *error,size_t cap);
bool ledger_archive_local(const char *share,const char *code,const char *file,
                          const char *new_dir,char *error,size_t cap);
bool ledger_archive_private(const char *share,const char *code,const char *name,const char *email,
                            const char *password,const char *new_dir,char *error,size_t cap);
bool ledger_archive_prompt(const char *share,const char *code,const char *name,
                           const char *new_dir,char *error,size_t cap);
#endif
