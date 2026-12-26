#ifndef LEDGER_STORAGE_PROVIDER_H
#define LEDGER_STORAGE_PROVIDER_H
#include "ledger.h"
typedef enum { LEDGER_STORAGE_LOCAL, LEDGER_STORAGE_APPWRITE } ledger_storage_kind_t;
typedef enum { LEDGER_LOCAL_LEGACY, LEDGER_LOCAL_OPEN, LEDGER_LOCAL_EMPTY, LEDGER_LOCAL_EXAMPLE } ledger_local_action_t;
typedef struct { ledger_storage_kind_t primary; bool import_1c; ledger_local_action_t local; char path[LEDGER_PATH_MAX]; bool demo; } ledger_storage_choice_t;
// Source formats and authoritative stores are different: one source may feed either store.
bool ledger_choose_storage(ledger_storage_choice_t *choice,bool importing);
bool ledger_choose_account(bool signup);
bool ledger_choose_local(ledger_storage_choice_t *choice);
// Sandbox-only consent for a writer that stages a sibling file. Does not publish or update anything.
bool ledger_authorize_atomic_path(window_t *parent, const char *file, bool book);
// Allocates a private new example folder; never reuses or overwrites a previous demo.
bool ledger_demo_book_path(const char *settings, const char *code, char *out, size_t cap);
#ifndef _WIN32
// Preflight only: compare the selected directory with the actual book parent.
bool ledger_local_book_folder_matches(const char *file, const char *selected);
#endif
database_t *ledger_open_storage(const ledger_storage_choice_t *choice,bool restore_backup);
void ledger_storage_closed(ledger_storage_kind_t primary);
#endif
