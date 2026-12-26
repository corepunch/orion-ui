// Exercise the shared actual startup/settings picker in the ordinary headless native runtime.
#include "test_framework.h"
#include "test_env.h"
#include "apps/ledger/country_picker.h"
#include <orion/commdlg/commdlg.h>

typedef struct { bool observed, correct; } scope_witness_t;

static bool scope_select(window_t *w, int country, int workflow, const char *scope, const char *dates) {
  window_t *countries = get_window_item(w, ID_CHOOSE_COUNTRY_CONFIGURATION);
  window_t *reviews = get_window_item(w, ID_CHOOSE_COUNTRY_WORKFLOW);
  window_t *details = get_window_item(w, ID_CHOOSE_COUNTRY_SCOPE);
  window_t *window = get_window_item(w, ID_CHOOSE_COUNTRY_DATES);
  send_message(countries, cbSetCurrentValue, (uint32_t)country, NULL);
  send_message(w, evCommand, MAKEDWORD(countries->id, cbSelectionChange), countries);
  if (workflow >= 0) {
    if (!send_message(reviews, cbSetCurrentSelection, (uint32_t)workflow, NULL)) return false;
    send_message(w, evCommand, MAKEDWORD(reviews->id, cbSelectionChange), reviews);
  }
  return strstr(details->title, scope) && (!dates[0] ? !window->title[0] : strstr(window->title, dates) != NULL);
}

static void scope_observe(window_t *w, uint32_t msg, uint32_t wp, void *arg, void *userdata) {
  (void)msg; (void)wp; (void)arg;
  scope_witness_t *result = userdata;
  if (result->observed || !(w->flags & WINDOW_DIALOG) || !w->userdata) return;
  window_t *dates = get_window_item(w, ID_CHOOSE_COUNTRY_DATES);
  if (!dates || !dates->title[0]) return;
  result->observed = true;
  result->correct =
    scope_select(w, 4, 0, "Structured UBL only", "2027-01-01 · Reviewed through 2027-12-31") &&
    scope_select(w, 5, 2, "up to 14 days after completion", "2027-01-01 · Reviewed through 2027-12-31") &&
    scope_select(w, 6, 2, "no beverages, takeaway", "2026-01-01 · Reviewed through 2027-12-31") &&
    scope_select(w, 7, 1, "registered private B2B buyer notified", "2027-01-01 · Reviewed through 2027-12-31") &&
    scope_select(w, 8, 1, "Article 10 supplier", "2027-01-01 · Reviewed through 2027-12-31") &&
    scope_select(w, 4, 2, "Internal native evidence; cloud issuance unsupported.", "2027-01-01 · Reviewed through 2027-12-31") &&
    scope_select(w, 5, 3, "Internal native evidence; cloud issuance unsupported.", "2027-01-01 · Reviewed through 2027-12-31") &&
    scope_select(w, 6, 3, "Internal native evidence; cloud issuance unsupported.", "2027-01-01 · Reviewed through 2027-12-31") &&
    scope_select(w, 7, 2, "Internal native evidence; cloud issuance unsupported.", "2027-01-01 · Reviewed through 2027-12-31") &&
    scope_select(w, 8, 2, "Internal native evidence; cloud issuance unsupported.", "2027-01-01 · Reviewed through 2027-12-31") &&
    scope_select(w, 3, -1, "No dated workflow review is published", "") &&
    scope_select(w, 4, 0, "Structured UBL only", "2027-01-01 · Reviewed through 2027-12-31");
}

static void test_scope_picker(void) {
  TEST("profile picker refreshes canonical dated scope without changing the active configuration");
  ledger_t state = {0};
  g_ledger = &state;
  snprintf(state.configuration, sizeof(state.configuration), "%s", "de-2026");
  snprintf(state.share_dir, sizeof(state.share_dir), "%s", "apps/ledger/share");
  DB_CLASS(db_schema_xml);
  state.catalog = create_database_with_schema_readonly("catalog", "db_schema_xml", &ledger_catalog_schema,
    "apps/ledger/share/configurations/index.xml");
  ASSERT_NOT_NULL(state.catalog);
  register_database("catalog", state.catalog);
  scope_witness_t result = {0};
  register_window_hook(evMeasure, scope_observe, &result);
  const db_configuration_t *picked = ledger_pick_configuration(NULL);
  deregister_window_hook(evMeasure, scope_observe, &result);
  ASSERT_NULL(picked);
  ASSERT(result.observed && result.correct, "all public profiles and an empty reference expose the exact native scope");
  ASSERT_STR_EQUAL(state.configuration, "de-2026");
  ASSERT(!state.cfg && !state.ib, "the preview opened neither an active configuration nor a book");
  destroy_database(state.catalog);
  g_ledger = NULL;
  PASS();
}

int main(void) {
  TEST_START("Native Ledger country scope");
  test_env_init();
  test_scope_picker();
  test_env_shutdown();
  TEST_END();
}
