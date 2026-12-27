#ifndef LEDGER_ACCOUNT_ARCHIVE_WRITER_H
#define LEDGER_ACCOUNT_ARCHIVE_WRITER_H
#include "cloud_native.h"
#ifdef LEDGER_NATIVE_APPWRITE
#include <lua.h>
#include <stddef.h>

#define LEDGER_ACCOUNT_ARCHIVE_LINE (1024u*1024u)
#define LEDGER_ACCOUNT_ARCHIVE_BYTES (256u*1024u*1024u)
#define LEDGER_ACCOUNT_ARCHIVE_FORMAT "ledger-committed-account-v1"
typedef struct ledger_archive_hash ledger_archive_hash_t;
ledger_archive_hash_t *ledger_archive_hash_open(void);
bool ledger_archive_hash_update(ledger_archive_hash_t *hash,const void *bytes,size_t size);
bool ledger_archive_hash_finish(ledger_archive_hash_t *hash,char out[65]);
void ledger_archive_hash_close(ledger_archive_hash_t *hash);

typedef struct ledger_account_writer ledger_account_writer_t;
// Called only after explicit native selected-path + exact parent consent.
ledger_account_writer_t *ledger_account_writer_open(const char *selected);
bool ledger_account_manifest_valid(lua_State *L,const char *data,size_t len);
bool ledger_account_writer_append(ledger_account_writer_t *writer,const char *line,size_t length,bool manifest);
port_result_t ledger_account_writer_finish(ledger_account_writer_t *writer,const char *expected_sha);
void ledger_account_writer_close(ledger_account_writer_t *writer);
#ifdef LEDGER_ACCOUNT_ARCHIVE_WRITER_TEST
void ledger_account_writer_test_sync(bool (*sync_fn)(int,const char *));
#endif
#endif
#endif
