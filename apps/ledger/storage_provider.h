#ifndef LEDGER_STORAGE_PROVIDER_H
#define LEDGER_STORAGE_PROVIDER_H
#include "ledger.h"
typedef enum { LEDGER_STORAGE_LOCAL, LEDGER_STORAGE_APPWRITE } ledger_storage_kind_t;
typedef struct { ledger_storage_kind_t primary; bool import_1c; bool demo; } ledger_storage_choice_t;
// Source formats and authoritative stores are different: one source may feed either store.
bool ledger_choose_storage(ledger_storage_choice_t *choice,bool importing);
bool ledger_choose_account(bool signup);
void ledger_onboarding_logo(window_t *dialog,uint32_t msg,int id);
// Sandbox-only consent for a writer that stages a sibling file. Does not publish or update anything.
bool ledger_authorize_atomic_path(window_t *parent, const char *file, bool book);
#ifndef _WIN32
// Preflight only: compare the selected directory with the actual book parent.
bool ledger_local_book_folder_matches(const char *file, const char *selected);
#endif
database_t *ledger_open_storage(const ledger_storage_choice_t *choice,bool restore_backup);
void ledger_storage_closed(ledger_storage_kind_t primary);
#endif
