#include "test_framework.h"
#include "apps/ledger/storage_provider.h"

#ifndef _WIN32
#include <sys/stat.h>
#include <unistd.h>

static void test_exact_folder_grant_preflight(void) {
  TEST("the selected directory must be the exact book parent before a sandboxed local book opens");
  char container[] = "/tmp/ledger-parent-XXXXXX";
  ASSERT(mkdtemp(container), "private synthetic test directory");
  char book_dir[128], other[128], alias[128], intended_book[180], nonexistent[180];
  snprintf(book_dir, sizeof(book_dir), "%s/Book folder", container);
  snprintf(other, sizeof(other), "%s/Other folder", container);
  snprintf(alias, sizeof(alias), "%s/Alias", container);
  snprintf(intended_book, sizeof(intended_book), "%s/company.xml", book_dir);
  snprintf(nonexistent, sizeof(nonexistent), "%s/absent", container);
  ASSERT(mkdir(book_dir, 0700) == 0 && mkdir(other, 0700) == 0 && symlink(book_dir, alias) == 0,
    "synthetic path aliases and directories");
  ASSERT(ledger_local_book_folder_matches(intended_book, book_dir), "selected parent admits a new book");
  ASSERT(ledger_local_book_folder_matches(intended_book, alias), "same directory identity, not text equality");
  ASSERT(!ledger_local_book_folder_matches(intended_book, other), "different folder refused");
  ASSERT(!ledger_local_book_folder_matches(intended_book, container), "broader ancestor not accepted");
  ASSERT(!ledger_local_book_folder_matches(intended_book, nonexistent), "missing folder refused");
  ASSERT(!ledger_local_book_folder_matches(intended_book, intended_book), "file selection is not a folder grant");
  ASSERT(!ledger_local_book_folder_matches("company.xml", book_dir), "a relative path is not a native selection");
  ASSERT(!ledger_local_book_folder_matches(book_dir, book_dir), "a directory itself is not a selected book");
  ASSERT(access(intended_book, F_OK) != 0, "preflight does not create any file");
  ASSERT(unlink(alias) == 0 && rmdir(other) == 0 && rmdir(book_dir) == 0 && rmdir(container) == 0,
    "no hidden writes or artifacts remained in the selected folders");
  PASS();
}
#endif

int main(void) {
  TEST_START("Ledger local book directory consent");
#ifndef _WIN32
  test_exact_folder_grant_preflight();
#endif
  TEST_END();
}
