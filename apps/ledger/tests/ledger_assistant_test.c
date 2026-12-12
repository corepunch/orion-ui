// Assistant integration checks use the repository's existing public demo XML.
// No customer records or accounting balances are embedded in this test.
#include "test_framework.h"
#include "test_env.h"
#include "apps/ledger/ledger.h"
#include "apps/ledger/tests/test_databases.h"
#include <orion/script/script.h>
#include <orion/script/script_internal.h>
#include <lauxlib.h>
#include <orion/kernel/renderer.h>
#include <orion/user/skinned_sprite.h>
#define SHARE "build/share/ledger"
#define ASSISTANT_SHARE SHARE "/addons/assistant"
static ledger_t state;
static void open_configuration(const char *code) {
  if (g_ledger->ib) { unregister_database("ib"); destroy_database(g_ledger->ib); }
  if (g_ledger->cfg) { unregister_database("cfg"); destroy_database(g_ledger->cfg); }
  snprintf(g_ledger->configuration,sizeof(g_ledger->configuration),"%s",code);
  snprintf(g_ledger->config_dir,sizeof(g_ledger->config_dir),SHARE "/configurations/%s",code);
  char path[LEDGER_PATH_MAX*2];
  snprintf(path,sizeof(path),"%s/configuration.xml",g_ledger->config_dir);
  g_ledger->cfg=create_database_with_schema_readonly("cfg","db_schema_xml",&ledger_cfg_schema,path);
  register_database("cfg",g_ledger->cfg);
  ledger_script_close(); ledger_script_open(g_ledger->config_dir,"build");
  snprintf(path,sizeof(path),"%s/demo.xml",g_ledger->config_dir);
  g_ledger->ib=ledger_test_infobase(path);
  register_database("ib",g_ledger->ib);
  ledger_repost_all(g_ledger->ib,g_ledger->cfg);
}
static int count_rows(const char *name,int table) {
  result_node_t *rows=(result_node_t*)send_db_message(get_database_by_name(name),dbFetch,MAKEDWORD(table,0),NULL);
  int count=count_result_list(rows); free_result_list(rows); return count;
}
static void set_text(script_page_t *page,const char *name,const char *text) {
  send_message(script_page_control(page,name),edSetText,0,(void*)text);
}
static void assert_assistant_record_ids(database_t *assistant, const bool *source_ids, bool *seen, int max_id, int expected) {
  result_node_t *rows = (void *)send_db_message(assistant, dbFetch, MAKEDWORD(0, 0), NULL);
  int count = 0;
  for (result_node_t *n = rows; n; n = n->next) {
    char value[32] = "";
    db_get_field_text(assistant, 0, *(void **)n->data, "record_id", value, sizeof(value));
    int id = atoi(value);
    ASSERT(id > 0 && id <= max_id, "assistant item identity is a valid infobase record id");
    ASSERT(source_ids[id], "assistant identity belongs to the imported infobase table");
    ASSERT_FALSE(seen[id]);
    seen[id] = true;
    count++;
  }
  free_result_list(rows);
  ASSERT_EQUAL(count, expected);
  for (int id = 1; id <= max_id; id++) ASSERT(seen[id] == source_ids[id], "assistant returns each source identity exactly once");
}
static void snapshot_table(database_t *db, int table, size_t record_size, int *count, void **out) {
  result_node_t *rows = (void *)send_db_message(db, dbFetch, MAKEDWORD(table, 0), NULL);
  *count = count_result_list(rows);
  *out = calloc((size_t)(*count ? *count : 1), record_size);
  ASSERT_NOT_NULL(*out);
  int i = 0;
  for (result_node_t *n = rows; n; n = n->next) memcpy((char *)*out + (size_t)i++ * record_size, *(void **)n->data, record_size);
  free_result_list(rows);
}
static void test_imported_1cd_assistant(void) {
  TEST("assistant: imported 1CD catalog identities and read-only queries");
  const char *paths[] = {"apps/ledger/tests/fixtures/onecd/catalog.xml", getenv("LEDGER_TEST_1CD_XML")};
  int cases = paths[1] && paths[1][0] ? 2 : 1;
  char error[512] = "", config[LEDGER_PATH_MAX * 2];
  ledger_script_close();
  if (g_ledger->ib) { unregister_database("ib"); destroy_database(g_ledger->ib); }
  if (g_ledger->cfg) { unregister_database("cfg"); destroy_database(g_ledger->cfg); }
  snprintf(g_ledger->configuration, sizeof(g_ledger->configuration), "ru-2003");
  snprintf(g_ledger->config_dir, sizeof(g_ledger->config_dir), SHARE "/configurations/ru-2003");
  snprintf(config, sizeof(config), "%s/configuration.xml", g_ledger->config_dir);
  g_ledger->cfg = create_database_with_schema_readonly("cfg", "db_schema_xml", &ledger_cfg_schema, config);
  ASSERT_NOT_NULL(g_ledger->cfg);
  register_database("cfg", g_ledger->cfg);
  ASSERT_TRUE(ledger_script_open(g_ledger->config_dir, "build"));
  for (int i = 0; i < cases; i++) {
    g_ledger->ib = ledger_test_infobase(SHARE "/configurations/ru-2003/demo.xml");
    register_database("ib", g_ledger->ib);
    int before_items = count_rows("ib", TABLE_ITEMS), before_parties = count_rows("ib", TABLE_COUNTERPARTIES);
    int before_docs = count_rows("ib", TABLE_DOCUMENTS), before_entries = count_rows("ib", TABLE_ENTRIES);
    ledger_import_t imported;
    ASSERT_TRUE(ledger_import_enterprisedata(g_ledger->ib, g_ledger->cfg, paths[i], &imported));
    ASSERT(imported.items + imported.counterparties + imported.matched > 0, "1CD catalog contains supported records");
    if (i == 0) {
      db_item_t *sample = NULL;
      result_node_t *items = (void *)send_db_message(g_ledger->ib, dbFetch, MAKEDWORD(TABLE_ITEMS, 0), NULL);
      for (result_node_t *n = items; n; n = n->next) {
        db_item_t *item = *(db_item_t **)n->data;
        if (!strcmp(item->sku, "ICD001")) sample = item;
      }
      free_result_list(items);
      ASSERT(sample && !strcmp(sample->name, "1CD Sample Item"), "fixture import preserves the sample item's identity fields");
    }
    int item_count = count_rows("ib", TABLE_ITEMS);
    ASSERT_EQUAL(item_count, before_items + imported.items);
    int snapshot_counts[4] = {0};
    int snapshot_tables[] = {TABLE_ITEMS, TABLE_COUNTERPARTIES, TABLE_DOCUMENTS, TABLE_ENTRIES};
    size_t snapshot_sizes[] = {sizeof(db_item_t), sizeof(db_counterparty_t), sizeof(db_document_t), sizeof(db_entry_t)};
    void *snapshots[4];
    for (int t = 0; t < 4; t++) snapshot_table(g_ledger->ib, snapshot_tables[t], snapshot_sizes[t], &snapshot_counts[t], &snapshots[t]);
    g_ledger->ib->dirty = false;
    script_page_t *page = script_page_open(ASSISTANT_SHARE "/assistant", error, sizeof(error));
    ASSERT(page != NULL, "assistant page opens for imported catalog");
    ASSERT_NOT_NULL(script_page_create(page, NULL));
    g_ledger->ib->dirty = false;
    set_text(page, "command", "show items");
    ASSERT_TRUE(script_page_perform(page, "submit"));
    ASSERT_STR_EQUAL(script_page_message(page), "");
    database_t *assistant = get_database_by_name("assistant");
    ASSERT_NOT_NULL(assistant);
    int max_id = 0;
    result_node_t *items = (void *)send_db_message(g_ledger->ib, dbFetch, MAKEDWORD(TABLE_ITEMS, 0), NULL);
    for (result_node_t *n = items; n; n = n->next) {
      int id = (*(db_item_t **)n->data)->id;
      if (id > max_id) max_id = id;
    }
    free_result_list(items);
    bool *source_ids = calloc((size_t)max_id + 1, sizeof(bool)), *seen = calloc((size_t)max_id + 1, sizeof(bool));
    ASSERT_NOT_NULL(source_ids); ASSERT_NOT_NULL(seen);
    items = (void *)send_db_message(g_ledger->ib, dbFetch, MAKEDWORD(TABLE_ITEMS, 0), NULL);
    for (result_node_t *n = items; n; n = n->next) source_ids[(*(db_item_t **)n->data)->id] = true;
    free_result_list(items);
    assert_assistant_record_ids(assistant, source_ids, seen, max_id, item_count);
    if (i == 0) {
      db_item_t *sample = NULL;
      result_node_t *items = (void *)send_db_message(g_ledger->ib, dbFetch, MAKEDWORD(TABLE_ITEMS, 0), NULL);
      for (result_node_t *n = items; n; n = n->next) {
        db_item_t *item = *(db_item_t **)n->data;
        if (!strcmp(item->sku, "ICD001")) sample = item;
      }
      free_result_list(items);
      ASSERT_NOT_NULL(sample);
      ASSERT(seen[sample->id], "assistant row retains the imported item's database identity");
    }
    free(source_ids); free(seen);
    set_text(page, "command", "show customers");
    ASSERT_TRUE(script_page_perform(page, "submit"));
    int party_count = count_rows("ib", TABLE_COUNTERPARTIES), max_party_id = 0;
    result_node_t *parties = (void *)send_db_message(g_ledger->ib, dbFetch, MAKEDWORD(TABLE_COUNTERPARTIES, 0), NULL);
    for (result_node_t *n = parties; n; n = n->next) {
      int id = (*(db_counterparty_t **)n->data)->id;
      if (id > max_party_id) max_party_id = id;
    }
    free_result_list(parties);
    source_ids = calloc((size_t)max_party_id + 1, sizeof(bool)); seen = calloc((size_t)max_party_id + 1, sizeof(bool));
    ASSERT_NOT_NULL(source_ids); ASSERT_NOT_NULL(seen);
    parties = (void *)send_db_message(g_ledger->ib, dbFetch, MAKEDWORD(TABLE_COUNTERPARTIES, 0), NULL);
    for (result_node_t *n = parties; n; n = n->next) source_ids[(*(db_counterparty_t **)n->data)->id] = true;
    free_result_list(parties);
    assert_assistant_record_ids(assistant, source_ids, seen, max_party_id, party_count);
    free(source_ids); free(seen);
    ASSERT_EQUAL(count_rows("ib", TABLE_ITEMS), item_count);
    ASSERT_EQUAL(count_rows("ib", TABLE_COUNTERPARTIES), before_parties + imported.counterparties);
    ASSERT_EQUAL(count_rows("ib", TABLE_DOCUMENTS), before_docs);
    ASSERT_EQUAL(count_rows("ib", TABLE_ENTRIES), before_entries);
    for (int t = 0; t < 4; t++) {
      int after_count = 0;
      void *after = NULL;
      snapshot_table(g_ledger->ib, snapshot_tables[t], snapshot_sizes[t], &after_count, &after);
      ASSERT_EQUAL(after_count, snapshot_counts[t]);
      ASSERT(memcmp(after, snapshots[t], (size_t)after_count * snapshot_sizes[t]) == 0, "assistant queries leave source records unchanged");
      free(after); free(snapshots[t]);
    }
    script_page_close(page);
    unregister_database("ib"); destroy_database(g_ledger->ib); g_ledger->ib = NULL;
  }
  ledger_script_close();
  unregister_database("cfg"); destroy_database(g_ledger->cfg); g_ledger->cfg = NULL;
  PASS();
}
static void test_document_relation(script_page_t *page) {
  result_node_t *docs = (result_node_t *)send_db_message(g_ledger->ib, dbFetch, MAKEDWORD(TABLE_DOCUMENTS, 0), NULL);
  int party = 0, expected = 0;
  for (result_node_t *n = docs; n; n = n->next) {
    const db_document_t *doc = *(db_document_t **)n->data;
    if (!party && doc->counterparty_id) party = doc->counterparty_id;
  }
  ASSERT(party != 0, "demo documents must reference a counterparty");
  for (result_node_t *n = docs; n; n = n->next) {
    const db_document_t *doc = *(db_document_t **)n->data;
    if (doc->counterparty_id == party && doc->posted) expected++;
  }
  free_result_list(docs);
  set_text(page, "command", "show customers");
  ASSERT_TRUE(script_page_perform(page, "submit"));
  database_t *assistant = get_database_by_name("assistant");
  result_node_t *choices = (result_node_t *)send_db_message(assistant, dbFetch, 0, NULL);
  int ordinal = 0, index = 0;
  for (result_node_t *n = choices; n; n = n->next) {
    char value[32] = "";
    db_get_field_text(assistant, 0, *(void **)n->data, "record_id", value, sizeof(value));
    index++;
    if (atoi(value) == party) ordinal = index;
  }
  free_result_list(choices);
  ASSERT(ordinal > 0, "related counterparty is available in the assistant scope");
  char command[128];
  snprintf(command, sizeof(command), "show posted documents for %d", ordinal);
  set_text(page, "command", command);
  ASSERT_TRUE(script_page_perform(page, "submit"));
  ASSERT_STR_EQUAL(script_page_message(page), "");
  ASSERT_EQUAL(count_rows("assistant", 0), expected);
  set_text(page, "command", "sort by amount descending");
  ASSERT_TRUE(script_page_perform(page, "submit"));
  ASSERT_EQUAL(count_rows("assistant", 0), expected);
}
static void test_assistant_models(void) {
  TEST("Assistant models expose every action, put props away and support transparent exits");
  const char *names[] = {"tally", "quill", "pip", "dot"};
  const char *samples[] = {"RESTPOSE", "WAVE", "GETWIZARDY", "HIDE", "SHOW"};
  lua_State *L = script_state_new(ASSISTANT_SHARE, "assistant-motions");
  ASSERT_NOT_NULL(L);
  char error[256] = "";
  ASSERT_EQUAL(luaL_loadfilex(L, ASSISTANT_SHARE "/motions.lua", "t"), LUA_OK);
  ASSERT(script_call(L, 0, 1, error, sizeof(error), NULL), error);
  ASSERT_EQUAL(luaL_loadfilex(L, "apps/ledger/tests/fixtures/office_assistant/animations.lua", "t"), LUA_OK);
  ASSERT(script_call(L, 0, 1, error, sizeof(error), NULL), error);
  lua_pushnil(L);
  while (lua_next(L, -2)) {
    const char *name = lua_tostring(L, -2);
    lua_getfield(L, -4, name);
    ASSERT(lua_toboolean(L, -1), name);
    lua_pop(L, 2);
  }
  lua_pop(L, 1);
  for (size_t i = 0; i < ARRAY_LEN(names); i++) {
    char path[256];
    snprintf(path, sizeof(path), ASSISTANT_SHARE "/assets/%s.mdl", names[i]);
    skinned_sprite_t *model = skinned_sprite_load(path);
    ASSERT_NOT_NULL(model);
    sprite_clip_t clip;
    int count = 0;
    lua_pushnil(L);
    while (lua_next(L, -2)) {
      const char *name = lua_tostring(L, -2);
      ASSERT_TRUE(skinned_sprite_clip(model, name, &clip));
      ASSERT_EQUAL(clip.interval, 40);
      ASSERT(!strcmp(name, "RESTPOSE") ? clip.count == 1 : clip.count > 1, "valid clip timing");
      count++;
      lua_pop(L, 1);
    }
    ASSERT_EQUAL(count, 48);
    irect16_t rest = {0}, stage = R(0, 0, 180, 116);
    for (size_t k = 0; k < ARRAY_LEN(samples); k++) {
      ASSERT_TRUE(skinned_sprite_clip(model, samples[k], &clip));
      int frames[] = {clip.first, clip.first + clip.count/2, clip.first + clip.count - 1};
      for (int j = 0; j < (k ? 3 : 1); j++) {
        ASSERT_TRUE(skinned_sprite_frame(model, frames[j]));
        irect16_t bounds = skinned_sprite_bounds(model, stage);
        bool blank = (j == 0 && !strcmp(samples[k], "SHOW")) || (j == 2 && !strcmp(samples[k], "HIDE"));
        if (!k) {
          rest = bounds;
          irect16_t wide = skinned_sprite_bounds(model, R(7, 11, 280, 116));
          ASSERT_EQUAL(wide.x, rest.x + 57);
          ASSERT_EQUAL(wide.y, rest.y + 11);
          ASSERT_EQUAL(wide.w, rest.w);
          ASSERT_EQUAL(wide.h, rest.h);
        }
        if (blank) { ASSERT_EQUAL(bounds.w, 0); continue; }
        ASSERT(bounds.w > 0 && bounds.h > 0, "pose contains geometry");
        ASSERT(bounds.x >= 0 && bounds.y >= 0 && bounds.x+bounds.w <= stage.w &&
               bounds.y+bounds.h <= stage.h, "pose fits its stage");
        if (j != 1) { ASSERT_EQUAL(memcmp(&rest, &bounds, sizeof(rest)), 0); }
        else if (!strcmp(samples[k], "GETWIZARDY")) {
          ASSERT(bounds.y < rest.y && bounds.h > rest.h, "the hat extends above the character");
        }
      }
    }
    skinned_sprite_free(model);
  }
  script_state_close(L);
  PASS();
}

static void test_assistant(void) {
  TEST("assistant: Lua grammar and contextual commands, then actual six-country datasource queries");
  char error[2048] = "";
  lua_State *L = script_state_new(ASSISTANT_SHARE, "assistant-spec");
  ASSERT_NOT_NULL(L);
  const char *specs[] = {"assistant_test.lua", "assistant_examples.lua", "assistant_dialogue_test.lua", "assistant_dictionary_test.lua",
                         "assistant_palette_test.lua", "assistant_budget_test.lua", "assistant_diagnostics_test.lua", "assistant_workflow_test.lua"};
  for (size_t i = 0; i < ARRAY_LEN(specs); i++) {
    char path[256];
    snprintf(path, sizeof(path), "apps/ledger/tests/%s", specs[i]);
    bool ok = luaL_loadfilex(L, path, "t") == LUA_OK;
    if (ok) ok = script_call(L, 0, 0, error, sizeof(error), NULL);
    ASSERT(ok, error[0] ? error : "assistant grammar test failed");
  }
  script_state_close(L);
  const char *configurations[] = {"ru-2026", "de-2026", "gb-2026", "ie-2026", "nz-2026", "mt-2026"};
  for (size_t i = 0; i < ARRAY_LEN(configurations); i++) {
    open_configuration(configurations[i]);
    script_page_t *page = script_page_open(ASSISTANT_SHARE "/assistant", error, sizeof(error));
    ASSERT(page != NULL, error);
    ASSERT_NOT_NULL(script_page_create(page, NULL));
    ASSERT_STR_EQUAL(script_page_message(page), "");
    window_t *heading = script_page_control(page, "heading");
    window_t *summary = script_page_control(page, "summary");
    window_t *more = script_page_control(page, "more");
    window_t *palette = script_page_control(page, "palette");
    ASSERT_NOT_NULL(palette);
    ASSERT_TRUE(window_is_class(palette, "TableView"));
    ASSERT_NULL(script_page_control(page, "choice1"));
    ASSERT_NULL(script_page_control(page, "results"));
    window_t *command = script_page_control(page, "command");
    window_t *failure = script_page_control(page, "error");
    ASSERT_EQUAL((uint32_t)send_message(command, edGetList, 0, NULL), palette->id);
    // The palette balloon: the question, the field, then the answer and its groups.
    ASSERT_STR_EQUAL(heading->title, "What would you like to do?");
    ASSERT_STR_EQUAL(summary->title, "");
    ASSERT_EQUAL(summary->frame.h, 0);
    ASSERT_EQUAL(failure->frame.h, 0);
    ASSERT_EQUAL(command->frame.y, heading->frame.y + heading->frame.h + 6);
    int greeting_height = get_root_window(summary)->frame.h;
    set_text(page, "command", "покажи клиентов");
    ASSERT_TRUE(script_page_perform(page, "submit"));
    ASSERT_STR_EQUAL(script_page_message(page), "");
    int count = count_rows("assistant", 0);
    ASSERT_EQUAL(count, count_rows("ib", TABLE_COUNTERPARTIES));
    ASSERT(count > 0, "the demo has counterparties");
    ASSERT(strstr(summary->title, "Found:") == summary->title, "the balloon text reports the query");
    // At most six records, then the commands that belong to counterparties.
    ASSERT_EQUAL(count_rows("assistant", 1), MIN(count, 6) + 2);
    ASSERT_EQUAL(more->title[0] != 0, count > 6);
    ASSERT(palette->frame.h > 0 && palette->frame.y > command->frame.y, "the groups come after the field and the answer");
    ASSERT_EQUAL((int)send_message(palette, RVM_GETSELECTION, 0, NULL), 0);
    int answer_height = get_root_window(summary)->frame.h;
    ASSERT(answer_height > greeting_height, "the bubble grows for a real answer");
    if (!i) {
      set_text(page, "command", "/animate getwizardy");
      ASSERT_TRUE(script_page_perform(page, "submit"));
      ASSERT_STR_EQUAL(script_page_message(page), "");
      ASSERT_STR_EQUAL(command->title, "");
      ASSERT_EQUAL(count_rows("assistant", 0), count);
      ASSERT_EQUAL(get_root_window(summary)->frame.h, answer_height);
    }
    // Choosing a record row is the same as typing its row number.
    char typed[sizeof(command->title)];
    snprintf(typed, sizeof(typed), "unsent text");
    set_text(page, "command", typed);
    if (!i) {
      window_t *picker = script_page_control(page, "companion");
      ASSERT_NOT_NULL(picker);
      ASSERT_STR_EQUAL(picker->title, "Gallery…");
      char tooltip[256];
      ASSERT_TRUE(send_message(picker, evGetTooltipText, 0, tooltip));
      ASSERT_STR_EQUAL(tooltip, "Choose assistant");
      script_page_t *gallery = script_page_open(ASSISTANT_SHARE "/gallery", error, sizeof(error));
      ASSERT(gallery != NULL, error);
      ASSERT_NOT_NULL(script_page_create(gallery, NULL));
      window_t *name = script_page_control(gallery, "character");
      ASSERT_STR_EQUAL(name->title, "Tally");
      ASSERT_TRUE(script_page_perform(gallery, "back"));
      ASSERT_STR_EQUAL(name->title, "Dot");
      const char *choices[] = {"Tally", "Quill", "Pip", "Dot"};
      for (size_t j = 0; j < ARRAY_LEN(choices); j++) {
        ASSERT_TRUE(script_page_perform(gallery, "next"));
        ASSERT_STR_EQUAL(name->title, choices[j]);
        ASSERT_TRUE(script_page_perform(gallery, "play"));
        ASSERT_EQUAL(script_page_result(gallery), 0);
        ASSERT_EQUAL(g_ledger->assistant_index, 1);
      }
      ASSERT_TRUE(script_page_perform(gallery, "accept"));
      ASSERT_EQUAL(script_page_result(gallery), 4);
      g_ledger->assistant_index = script_page_result(gallery);
      script_page_close(gallery);
      ASSERT_TRUE(script_page_perform(page, "switch_character"));
      ASSERT_STR_EQUAL(command->title, typed);
      ASSERT_EQUAL(count_rows("assistant", 0), count);
      gallery = script_page_open(ASSISTANT_SHARE "/gallery", error, sizeof(error));
      ASSERT(gallery != NULL, error);
      window_t *dialog = script_page_create(gallery, NULL);
      ASSERT_NOT_NULL(dialog);
      ASSERT_STR_EQUAL(script_page_control(gallery, "character")->title, "Dot");
      ASSERT_TRUE(script_page_perform(gallery, "next"));
      window_t *cancel = script_page_control(gallery, "cancel");
      send_message(dialog, evCommand, MAKEDWORD(cancel->id, btnClicked), cancel);
      ASSERT_EQUAL(script_page_result(gallery), 0);
      ASSERT_EQUAL(g_ledger->assistant_index, 4);
      script_page_close(gallery);
      g_ledger->assistant_index = 1;
    }
    // No Ledger main window here, so the row reaches the open request and the
    // host declines it; the companion test below opens a record for real.
    ASSERT_TRUE(script_page_perform_from(page, "choose", "palette"));
    ASSERT_STR_EQUAL(summary->title, "Could not open the record.");
    ASSERT_STR_EQUAL(command->title, typed);
    ASSERT_EQUAL(count_rows("assistant", 0), count);
    ASSERT_FALSE(script_page_perform_from(page, "choose", "submit"));
    ASSERT_STR_EQUAL(script_page_message(page), "That row is not in the current list.");
    ASSERT_TRUE(script_page_perform(page, "help"));
    if (count > 4) ASSERT(get_root_window(summary)->frame.h < answer_height, "the bubble shrinks again for a shorter message");
    ASSERT_EQUAL(count_rows("assistant", 1), 4);
    int row_y = 0;
    while (row_y < palette->frame.h && (int)send_message(palette, RVM_HITTEST, MAKEDWORD(20, row_y), NULL) != 1) row_y++;
    ASSERT_TRUE(row_y < palette->frame.h);
    int click_x = (window_screen_x(palette) + 20) * UI_WINDOW_SCALE;
    int click_y = (window_screen_y(palette) + row_y) * UI_WINDOW_SCALE;
    const uint32_t sequence[] = {kEventLeftButtonDown, kEventLeftButtonUp,
      kEventLeftButtonDown, kEventLeftDoubleClick, kEventLeftButtonUp};
    for (size_t event = 0; event < ARRAY_LEN(sequence); event++) {
      ui_event_t click = {.message = sequence[event], .x = click_x, .y = click_y};
      dispatch_message(&click);
    }
    ASSERT_EQUAL(count_rows("assistant", 0), count);
    ASSERT(strstr(summary->title, "Found:") == summary->title, "double-click runs the example without opening a replacement result");
    ASSERT_STR_EQUAL(command->title, "");
    // A request the grammar does not know may still name a command.
    set_text(page, "command", "new doc");
    ASSERT_TRUE(script_page_perform(page, "submit"));
    ASSERT_EQUAL(count_rows("assistant", 1), 2);   // New Document, New Payroll Document
    ASSERT_STR_EQUAL(summary->title, "These commands match your request.");
    set_text(page, "command", "покажи клиентов и удали всех");
    ASSERT_TRUE(script_page_perform(page, "submit"));
    ASSERT_EQUAL(count_rows("assistant", 0), count);
    ASSERT_EQUAL(count_rows("ib", TABLE_COUNTERPARTIES), count);
    ASSERT_FALSE(window_has_state(palette, WINDOW_STATE_VISIBLE));
    window_t *actions = script_page_control(page, "actions");
    ASSERT_EQUAL(actions->frame.y, summary->frame.y + summary->frame.h + 6);
    ASSERT_EQUAL(more->frame.h, 0);
    set_text(page, "command", "покажи документы");
    ASSERT_TRUE(script_page_perform(page, "submit"));
    ASSERT_EQUAL(count_rows("assistant", 0), count_rows("ib", TABLE_DOCUMENTS));
    test_document_relation(page);
    set_text(page, "command", "show debtors over 999999999");
    ASSERT_TRUE(script_page_perform(page, "submit"));
    ASSERT_EQUAL(count_rows("assistant", 0), 0);
    ASSERT(strstr(summary->title, "Found: 0.") == summary->title, "an empty filtered list does not claim that nobody owes the company");
    set_text(page, "command", "who do we owe");
    ASSERT_TRUE(script_page_perform(page, "submit"));
    ASSERT(strstr(summary->title, "We owe") == summary->title, "payables topic is answered");
    ASSERT(count_rows("assistant", 0) > 0, "topic publishes its own record scope");
    set_text(page, "command", "over 999999999");
    ASSERT_TRUE(script_page_perform(page, "submit"));
    ASSERT_EQUAL(count_rows("assistant", 0), 0);
    set_text(page, "command", "how much money");
    ASSERT_TRUE(script_page_perform(page, "submit"));
    set_text(page, "command", "open first");
    ASSERT_TRUE(script_page_perform(page, "submit"));
    ASSERT_STR_EQUAL(summary->title, "List objects of this type first.");
    set_text(page, "command", "taxes in 2025");
    ASSERT_TRUE(script_page_perform(page, "submit"));
    ASSERT(strstr(summary->title, "That question includes a filter") == summary->title, "topic cannot silently ignore a period");
    set_text(page, "command", "закрыт ли месяц");
    ASSERT_TRUE(script_page_perform(page, "submit"));
    ASSERT(!strcmp(summary->title, "Every finished month is closed.") || !strcmp(summary->title, "Closing needs attention."), "closing question remains supported");
    if (i >= 2) {
      set_text(page, "command", "show debtors");
      ASSERT_TRUE(script_page_perform(page, "submit"));
      ASSERT_EQUAL(count_rows("assistant", 0), 1);
    }
    script_page_close(page);
    ASSERT_NULL(get_database_by_name("assistant"));
  }
  open_configuration("de-2026");
  const char *languages[] = {"de", "ru", UI_PSEUDO_LANGUAGE};
  for (size_t i = 0; i < ARRAY_LEN(languages); i++) {
    ui_set_language(languages[i]);
    script_page_t *page = script_page_open(ASSISTANT_SHARE "/assistant", error, sizeof(error));
    ASSERT(page != NULL, error);
    ASSERT_NOT_NULL(script_page_create(page, NULL));
    window_t *help = script_page_control(page, "help");
    window_t *picker = script_page_control(page, "companion");
    window_t *close = script_page_control(page, "collapse");
    ASSERT_NOT_NULL(picker);
    ASSERT(picker->title[0] != 0, "translated gallery command");
    ASSERT(help->frame.x+help->frame.w <= picker->frame.x && picker->frame.x+picker->frame.w <= close->frame.x,
           "localized buttons leave room for the character selector");
    ASSERT(close->frame.x+close->frame.w <= close->parent->frame.w, "the action row fits the bubble");
    script_page_close(page);
  }
  ui_set_language("en");
  ledger_open_assistant();
  database_t *assistant = get_database_by_name("assistant");
  ASSERT_NOT_NULL(assistant);
  ledger_open_assistant();
  ASSERT(get_database_by_name("assistant") == assistant, "opening again reuses the modeless page");
  ledger_close_assistant();
  ASSERT_NULL(get_database_by_name("assistant"));
  PASS();
}

static window_t *assistant_window(void) {
  for (window_t *win = g_ui_runtime.windows; win; win = win->next)
    if (!strcmp(win->title, "Ledger — Assistant")) return win;
  return NULL;
}

static window_t *control_with_text(window_t *win, const char *text) {
  if (!strcmp(win->title, text)) return win;
  for (window_t *child = win->children; child; child = child->next) {
    window_t *found = control_with_text(child, text);
    if (found) return found;
  }
  return NULL;
}

static window_t *control_with_prefix(window_t *win, const char *prefix) {
  if (!strncmp(win->title, prefix, strlen(prefix))) return win;
  for (window_t *child = win->children; child; child = child->next) {
    window_t *found = control_with_prefix(child, prefix);
    if (found) return found;
  }
  return NULL;
}


static void test_assistant_companion(void) {
  TEST("Assistant: greeting without focus theft, click-through, conversation and window lifecycle");
  ui_update_screen_size(1280, 800);
  window_t *main = create_window_from_form(&ledger_main_window_form, 20, 40, NULL, ledger_main_proc, 0, NULL);
  ASSERT_NOT_NULL(main);
  set_focus(main);
  ledger_show_assistant();
  window_t *companion = assistant_window();
  ASSERT_NOT_NULL(companion);
  ASSERT_TRUE(window_has_state(companion, WINDOW_STATE_VISIBLE));
  ASSERT(g_ui_runtime.focused == main, "automatic greeting keeps focus in Ledger");
  ASSERT_EQUAL(titlebar_height(companion), 0);
  ASSERT(companion->frame.w <= 420 && companion->frame.h < 340, "greeting fits a compact bubble, its tips and the mascot");
  ASSERT_NOT_NULL(control_with_text(companion, "Close"));
  window_t *bubble = companion->children;
  ASSERT_TRUE(window_is_class(bubble, "SpeechBubble"));
  ASSERT_TRUE(window_has_state(bubble, WINDOW_STATE_VISIBLE));
  ASSERT_EQUAL(companion->frame.x + companion->frame.w, 1280 - 12);
  ASSERT_EQUAL(companion->frame.y + companion->frame.h, 800 - 12);
  int old_x = companion->frame.x, old_y = companion->frame.y;
  move_window(main, main->frame.x + 30, main->frame.y + 20);
  ASSERT_EQUAL(companion->frame.x, old_x);
  ASSERT_EQUAL(companion->frame.y, old_y);
  resize_window(main, main->frame.w - 80, main->frame.h - 40);
  ASSERT_EQUAL(companion->frame.x, old_x);
  ASSERT_EQUAL(companion->frame.y, old_y);
  ui_update_screen_size(1320, 820);
  send_message(companion, evDisplayChange, 0, NULL);
  ASSERT_EQUAL(companion->frame.x, old_x + 40);
  ASSERT_EQUAL(companion->frame.y, old_y + 20);
  ui_update_screen_size(1280, 800);
  send_message(companion, evDisplayChange, 0, NULL);

  ledger_open_assistant();
  ASSERT(assistant_window() == companion, "menu and shortcut reuse the companion");
  window_t *command = g_ui_runtime.focused;
  send_message(command, edSetText, 0, "show customers");
  window_t *submit = find_default_button(companion);
  ASSERT_NOT_NULL(submit);
  send_message(companion, evCommand, MAKEDWORD(submit->id, btnClicked), submit);
  int count = count_rows("assistant", 0);
  ASSERT_EQUAL(count, count_rows("ib", TABLE_COUNTERPARTIES));
  ASSERT(g_ui_runtime.focused == command, "sending keeps the command field focused");
  // The field drives the result list: Down moves its selection while typing
  // stays in the field, and Enter opens the selected row in Ledger.
  send_message(command, edSetText, 0, "show documents");
  send_message(companion, evCommand, MAKEDWORD(submit->id, btnClicked), submit);
  window_t *palette = NULL;
  for (window_t *c = companion->children->children; c && !palette; c = c->next)
    if (window_is_class(c, "TableView")) palette = c;
  ASSERT_NOT_NULL(palette);
  window_t *client = get_window_item(main, ID_MAIN_WINDOW_DOCUMENTS_CLIENT);
  ASSERT_NOT_NULL(client);
  ASSERT_NULL(mdi_active_document(client));
  send_message(command, evKeyDown, AX_KEY_DOWNARROW, NULL);
  ASSERT_EQUAL((int)send_message(palette, RVM_GETSELECTION, 0, NULL), 1);
  ASSERT(g_ui_runtime.focused == command, "the arrows leave the focus in the field");
  send_message(command, evKeyDown, AX_KEY_ENTER, NULL);
  ASSERT_NOT_NULL(control_with_prefix(companion, "Opened record: "));
  window_t *opened = mdi_active_document(client);
  ASSERT(opened != NULL, "the row opens as a Ledger document");
  destroy_window(opened);
  set_focus(command);
  send_message(command, edSetText, 0, "show customers");
  send_message(companion, evCommand, MAKEDWORD(submit->id, btnClicked), submit);
  ASSERT_EQUAL(count_rows("assistant", 0), count);

  // The bottom-right control is the mascot, below the speech bubble.
  window_t *mascot = find_window(companion->frame.x + companion->frame.w - 70,
                                 companion->frame.y + companion->frame.h - 45);
  ASSERT_NOT_NULL(mascot);
  ASSERT_EQUAL(mascot->context_menu_count, 1);
  ASSERT_STR_EQUAL(mascot->context_menu[0].label, "Choose Assistant…");
  ASSERT_EQUAL(mascot->context_menu[0].id, control_with_text(companion, "Gallery…")->id);
  ASSERT(get_root_window(mascot) == companion, "the mascot remains clickable");
  send_message(command, edSetText, 0, "over fifty thousand");
  ipoint16_t bubble_point = {window_screen_x(bubble) + 50, window_screen_y(bubble) + 80};
  send_message(companion, evCommand, MAKEDWORD(mascot->id, btnClicked), mascot);
  ASSERT_FALSE(window_has_state(bubble, WINDOW_STATE_VISIBLE));
  ASSERT_EQUAL(companion->frame.h, mascot->frame.h);
  ASSERT(g_ui_runtime.focused == main, "collapsing returns keyboard input to Ledger");
  window_t *underneath = find_window(bubble_point.x, bubble_point.y);
  ASSERT(underneath && get_root_window(underneath) == main,
         "collapsed speech bubble does not intercept the Ledger workspace");
  ASSERT_EQUAL(count_rows("assistant", 0), count);
  send_message(companion, evCommand, MAKEDWORD(mascot->id, btnClicked), mascot);
  ASSERT_TRUE(window_has_state(bubble, WINDOW_STATE_VISIBLE));
  char text[128] = "";
  send_message(command, edGetText, sizeof(text), text);
  ASSERT_STR_EQUAL(text, "over fifty thousand");
  ASSERT(g_ui_runtime.focused == command, "reopening focuses the input after showing the bubble");
  const uint32_t double_click[] = {kEventLeftButtonDown, kEventLeftButtonUp,
    kEventLeftButtonDown, kEventLeftDoubleClick, kEventLeftButtonUp};
  for (int collapsed = 0; collapsed < 2; collapsed++) {
    if (collapsed) send_message(companion, evCommand, MAKEDWORD(mascot->id, btnClicked), mascot);
    for (size_t i = 0; i < ARRAY_LEN(double_click); i++) {
      ui_event_t event = {.message = double_click[i],
        .x = (window_screen_x(mascot) + mascot->frame.w / 2) * UI_WINDOW_SCALE,
        .y = (window_screen_y(mascot) + mascot->frame.h / 2) * UI_WINDOW_SCALE};
      dispatch_message(&event);
    }
    ASSERT_TRUE(window_has_state(bubble, WINDOW_STATE_VISIBLE));
    ASSERT(g_ui_runtime.focused == command, "double-click opens the conversation and focuses input");
    send_message(command, edGetText, sizeof(text), text);
    ASSERT_STR_EQUAL(text, "over fifty thousand");
    ASSERT_EQUAL(count_rows("assistant", 0), count);
  }
  send_message(companion, evCommand, MAKEDWORD(submit->id, btnClicked), submit);
  ASSERT(count_rows("assistant", 0) <= count, "the follow-up still filters the existing customer scope");
  underneath = find_window(companion->frame.x + 30, companion->frame.y + companion->frame.h - 30);
  ASSERT(!underneath || get_root_window(underneath) != companion,
         "transparent space beside the mascot does not block the document");
  int filtered_count = count_rows("assistant", 0);
  send_message(companion, evClose, 0, NULL);
  ASSERT_FALSE(window_has_state(companion, WINDOW_STATE_VISIBLE));
  send_message(main, evCommand, MAKEDWORD(ID_HELP_ASSISTANT, kMenuBarNotificationItemClick), NULL);
  ASSERT_TRUE(window_has_state(companion, WINDOW_STATE_VISIBLE));
  ASSERT(assistant_window() == companion, "restoring a hidden assistant retains the same conversation");
  ASSERT_EQUAL(count_rows("assistant", 0), filtered_count);
  send_message(command, edSetText, 0, "show customers");
  database_t *assistant = get_database_by_name("assistant");
  for (int i = 0; i < 3; i++) {
    send_message(companion, evClose, 0, NULL);
    ASSERT_FALSE(window_has_state(companion, WINDOW_STATE_VISIBLE));
    ASSERT(g_ui_runtime.focused == main, "closing returns keyboard input to Ledger");
    send_message(main, evCommand, MAKEDWORD(ID_HELP_ASSISTANT, kAcceleratorNotification), NULL);
    ASSERT_TRUE(window_has_state(companion, WINDOW_STATE_VISIBLE));
    ASSERT_TRUE(window_has_state(bubble, WINDOW_STATE_VISIBLE));
    ASSERT(assistant_window() == companion, "closing and reopening reuse the companion");
    ASSERT(get_database_by_name("assistant") == assistant, "closing preserves the conversation model");
    send_message(command, edGetText, sizeof(text), text);
    ASSERT_STR_EQUAL(text, "show customers");
    ASSERT(g_ui_runtime.focused == command, "restoring focuses the input");
  }
  destroy_window(main);
  ASSERT_NULL(assistant_window());
  ASSERT_NULL(get_database_by_name("assistant"));
  PASS();
}

static void test_modeless_documents(void) {
  TEST("Ledger MDI: two real documents, independent Save/Cancel, drafts and assistant isolation");
  open_configuration("ru-2026");
  int ids[2] = {0}, count = 0;
  result_node_t *rows = (result_node_t *)send_db_message(g_ledger->ib, dbFetch, TABLE_DOCUMENTS, NULL);
  for (result_node_t *n = rows; n && count < 2; n = n->next) {
    const db_document_t *doc = *(db_document_t **)n->data;
    const db_doc_type_t *type = (const db_doc_type_t *)send_db_message(g_ledger->cfg, dbFind, TABLE_DOC_TYPES, (void *)(intptr_t)doc->doc_type_id);
    if (type && !strcmp(type->form, "document")) ids[count++] = doc->id;
  }
  free_result_list(rows); ASSERT_EQUAL(count, 2);
  db_posting_revision_t orphan = { .document_id = 999999 };
  snprintf(orphan.action, sizeof(orphan.action), "post");
  const db_posting_revision_t *saved_orphan = (const void *)db_schema_xml(g_ledger->ib, dbInsert, TABLE_POSTING_REVISIONS, &orphan);
  ASSERT_NOT_NULL(saved_orphan); int orphan_id = saved_orphan->id;
  db_revision_entry_t orphan_entry = { .revision_id = orphan_id, .debit_id = 1, .credit_id = 2, .amount = 12.34 };
  ASSERT_TRUE(db_schema_xml(g_ledger->ib, dbInsert, TABLE_REVISION_ENTRIES, &orphan_entry));
  window_t *frame = create_window_from_form(&ledger_main_window_form, 10, 30, NULL, ledger_main_proc, 0, NULL);
  ASSERT_NOT_NULL(frame);
  ledger_command(ID_VIEW_HOME);
  ledger_command(ID_DOC_ENTRIES);
  ASSERT_EQUAL(page_host_selection(frame), ID_VIEW_JOURNAL);
  ASSERT_EQUAL(send_message(get_window_item(frame, ID_JOURNAL_PAGE_DETAILS), tcGetSelection, 0, NULL), 1);
  window_t *documents = get_window_item(frame, ID_JOURNAL_PAGE_DOCUMENTS);
  window_t *history = get_window_item(frame, ID_JOURNAL_PAGE_POSTING_HISTORY);
  window_t *entries = get_window_item(frame, ID_JOURNAL_PAGE_REVISION_ENTRIES);
  ASSERT_NOT_NULL(documents); ASSERT_NOT_NULL(history); ASSERT_NOT_NULL(entries);
  int document_count = (int)send_message(documents, RVM_GETITEMCOUNT, 0, NULL);
  ASSERT(document_count >= 2, "journal has documents to inspect");
  int history_rows = 0;
  for (int row = 0; row < 2; row++) {
    const db_document_t *doc = (const void *)send_message(documents, tvGetRecord, (uint32_t)row, NULL);
    ASSERT_NOT_NULL(doc);
    int field = db_schema_field_index(db_schema_table(g_ledger->ib->schema, TABLE_POSTING_REVISIONS), "document_id");
    result_node_t *revisions = (void *)send_db_message(g_ledger->ib, dbFetch, MAKEDWORD(TABLE_POSTING_REVISIONS, field), (void *)(intptr_t)doc->id);
    int expected = count_result_list(revisions); free_result_list(revisions);
    history_rows += expected;
    send_message(documents, RVM_SETSELECTION, (uint32_t)row, NULL);
    tableview_handle_master_selection(frame, documents);
    ASSERT_EQUAL(send_message(history, RVM_GETITEMCOUNT, 0, NULL), expected);
    if (expected) {
      const db_posting_revision_t *revision = (const void *)send_message(history, tvGetRecord, 0, NULL);
      ASSERT_NOT_NULL(revision);
      int entry_field = db_schema_field_index(db_schema_table(g_ledger->ib->schema, TABLE_REVISION_ENTRIES), "revision_id");
      result_node_t *saved_entries = (void *)send_db_message(g_ledger->ib, dbFetch, MAKEDWORD(TABLE_REVISION_ENTRIES, entry_field), (void *)(intptr_t)revision->id);
      int entry_count = count_result_list(saved_entries); free_result_list(saved_entries);
      send_message(history, RVM_SETSELECTION, 0, NULL);
      tableview_handle_master_selection(frame, history);
      ASSERT_EQUAL(send_message(entries, RVM_GETITEMCOUNT, 0, NULL), entry_count);
    }
  }
  ASSERT(history_rows > 0, "posting history contains a saved snapshot");
  ledger_command(ID_VIEW_REPORTS);
  window_t *all_history = get_window_item(frame, ID_REPORTS_PAGE_ALL_POSTING_HISTORY);
  window_t *all_entries = get_window_item(frame, ID_REPORTS_PAGE_ALL_REVISION_ENTRIES);
  ASSERT_NOT_NULL(all_history); ASSERT_NOT_NULL(all_entries);
  int orphan_row = -1, all_count = (int)send_message(all_history, RVM_GETITEMCOUNT, 0, NULL);
  for (int row = 0; row < all_count; row++) {
    const db_posting_revision_t *revision = (const void *)send_message(all_history, tvGetRecord, (uint32_t)row, NULL);
    if (revision && revision->id == orphan_id) orphan_row = row;
  }
  ASSERT(orphan_row >= 0, "all history includes a snapshot without a current document");
  send_message(all_history, RVM_SETSELECTION, (uint32_t)orphan_row, NULL);
  tableview_handle_master_selection(frame, all_history);
  ASSERT_EQUAL(send_message(all_entries, RVM_GETITEMCOUNT, 0, NULL), 1);
  ledger_command(ID_VIEW_JOURNAL);
  window_t *client = get_window_item(frame, ID_MAIN_WINDOW_DOCUMENTS_CLIENT);
  ASSERT_NOT_NULL(client);
  ASSERT_TRUE(ledger_open_record("documents", ids[0])); window_t *a = mdi_active_document(client);
  ASSERT_TRUE(ledger_open_record("documents", ids[1])); window_t *b = mdi_active_document(client);
  ASSERT_NOT_NULL(a); ASSERT_NOT_NULL(b); ASSERT(a != b, "documents have separate windows");
  ASSERT_TRUE(window_is_enabled(frame));
  ASSERT(a->mdi_client == client && b->mdi_client == client, "both documents belong to the common MDI client");
  ASSERT(db_dialog_database(a) != db_dialog_database(b), "each editor owns a separate working copy");
  ASSERT_TRUE(ledger_open_record("documents", ids[0])); ASSERT(mdi_active_document(client) == a, "opening again activates the existing document");
  send_message(get_window_item(a, ID_DOCUMENT_COMMENT), edSetText, 0, "Saved from document A");
  send_message(get_window_item(b, ID_DOCUMENT_COMMENT), edSetText, 0, "Discarded from document B");
  ASSERT_TRUE(db_form_save(a, false)); ASSERT_TRUE(is_window(a));
  db_document_t *stored = (db_document_t *)send_db_message(g_ledger->ib, dbFind, TABLE_DOCUMENTS, (void *)(intptr_t)ids[0]);
  ASSERT_STR_EQUAL(stored->comment, "Saved from document A");
  send_message(get_window_item(a, ID_DOCUMENT_COMMENT), edSetText, 0, "Saved again from document A");
  ASSERT_TRUE(db_form_save(a, false));
  ASSERT_STR_EQUAL(stored->comment, "Saved again from document A");
  window_t *cancel = get_window_item(b, ID_DOCUMENT_CANCEL);
  send_message(b, evCommand, MAKEDWORD(cancel->id, btnClicked), cancel);
  ASSERT_FALSE(is_window(b));
  ASSERT_STR_EQUAL(stored->comment, "Saved again from document A");
  ledger_open_assistant();
  window_t *assistant = assistant_window(); ASSERT_NOT_NULL(assistant);
  ASSERT(assistant->owner == frame && !assistant->mdi_client, "assistant is an owned tool window, not a document");
  ASSERT_TRUE(assistant->flags & WINDOW_ALWAYSONTOP);
  int before = count_rows("ib", TABLE_DOCUMENTS);
  ledger_command(ID_DOC_NEW);
  window_t *draft = mdi_active_document(client); ASSERT_NOT_NULL(draft); ASSERT(draft != a, "new document opens independently");
  ASSERT_EQUAL(count_rows("ib", TABLE_DOCUMENTS), before);
  cancel = get_window_item(draft, ID_DOCUMENT_CANCEL);
  send_message(draft, evCommand, MAKEDWORD(cancel->id, btnClicked), cancel);
  ASSERT_EQUAL(count_rows("ib", TABLE_DOCUMENTS), before);
  cancel = get_window_item(a, ID_DOCUMENT_CANCEL);
  send_message(a, evCommand, MAKEDWORD(cancel->id, btnClicked), cancel);
  ASSERT_FALSE(is_window(a));
  destroy_window(frame);
  PASS();
}

static int close_prompts;
static void count_close_prompt(window_t *win, uint32_t msg, uint32_t wp, void *lp, void *userdata) {
  (void)msg; (void)wp; (void)lp; (void)userdata;
  if (!win->parent && !strcmp(win->title, ui_tr("Save"))) close_prompts++;
}
static void test_untouched_document_close(void) {
  TEST("Ledger: every untouched new document closes without a save prompt or persisted draft");
  open_configuration("ru-2003");
  window_t *frame = create_window_from_form(&ledger_main_window_form, 10, 30, NULL, ledger_main_proc, 0, NULL);
  ASSERT_NOT_NULL(frame);
  window_t *client = get_window_item(frame, ID_MAIN_WINDOW_DOCUMENTS_CLIENT);
  ASSERT_NOT_NULL(client);
  register_window_hook(evCreate, count_close_prompt, NULL);
  close_prompts = 0;
  int before = count_rows("ib", TABLE_DOCUMENTS);
  const uint32_t commands[] = {ID_DOC_NEW, ID_DOC_NEW_OPERATION, ID_DOC_NEW_PAYROLL, ID_DOC_NEW_ASSETS, ID_DOC_CLOSE_MONTH};
  for (int i = 0; i < ARRAY_LEN(commands); i++) {
    ledger_command(commands[i]);
    window_t *draft = mdi_active_document(client);
    ASSERT_NOT_NULL(draft);
    ASSERT_TRUE(window_is_enabled(frame));
    send_message(draft, evClose, 0, NULL);
    ASSERT_FALSE(is_window(draft));
    ASSERT_EQUAL(close_prompts, 0);
    ASSERT_EQUAL(count_rows("ib", TABLE_DOCUMENTS), before);
  }
  deregister_window_hook(evCreate, count_close_prompt, NULL);
  destroy_window(frame);
  PASS();
}

static int document_entries(database_t *db, int doc_id) {
  result_node_t *rows = (result_node_t *)send_db_message(db, dbFetch, MAKEDWORD(TABLE_ENTRIES, ledger_field(db, TABLE_ENTRIES, "document_id")), (void *)(intptr_t)doc_id);
  int count = count_result_list(rows); free_result_list(rows); return count;
}
static void press(window_t *document, uint32_t id) {
  window_t *button = get_window_item(document, id);
  send_message(document, evCommand, MAKEDWORD(button->id, btnClicked), button);
}
static void test_document_postings_preview(void) {
  TEST("Ledger document form: entries preview in the editing context; Write keeps a draft out of the books, Post writes it");
  open_configuration("ru-2003");
  int doc_id = 0;
  result_node_t *rows = (result_node_t *)send_db_message(g_ledger->ib, dbFetch, TABLE_DOCUMENTS, NULL);
  for (result_node_t *n = rows; n && !doc_id; n = n->next) {
    const db_document_t *doc = *(db_document_t **)n->data;
    const db_doc_type_t *type = (const db_doc_type_t *)send_db_message(g_ledger->cfg, dbFind, TABLE_DOC_TYPES, (void *)(intptr_t)doc->doc_type_id);
    if (type && !strcmp(type->form, "document") && doc->posted && document_entries(g_ledger->ib, doc->id) > 0) doc_id = doc->id;
  }
  free_result_list(rows); ASSERT(doc_id > 0, "a posted goods document");
  int posted_entries = document_entries(g_ledger->ib, doc_id);
  ledger_unpost(g_ledger->ib, g_ledger->cfg, doc_id);
  ASSERT_EQUAL(document_entries(g_ledger->ib, doc_id), 0);
  window_t *frame = create_window_from_form(&ledger_main_window_form, 10, 30, NULL, ledger_main_proc, 0, NULL);
  window_t *client = get_window_item(frame, ID_MAIN_WINDOW_DOCUMENTS_CLIENT);
  register_window_hook(evCreate, count_close_prompt, NULL);
  close_prompts = 0;
  ASSERT_TRUE(ledger_open_record("documents", doc_id));
  window_t *a = mdi_active_document(client); ASSERT_NOT_NULL(a);
  ASSERT_EQUAL(document_entries(db_dialog_database(a), doc_id), posted_entries);
  ASSERT_EQUAL(document_entries(g_ledger->ib, doc_id), 0);
  ASSERT_STR_EQUAL(get_window_item(a, ID_DOCUMENT_STATE)->title, ui_tr("Not posted"));
  send_message(a, evClose, 0, NULL);
  ASSERT_FALSE(is_window(a)); ASSERT_EQUAL(close_prompts, 0);
  ASSERT_TRUE(ledger_open_record("documents", doc_id)); a = mdi_active_document(client);
  press(a, ID_DOCUMENT_SAVE);
  const db_document_t *stored = (const db_document_t *)send_db_message(g_ledger->ib, dbFind, TABLE_DOCUMENTS, (void *)(intptr_t)doc_id);
  ASSERT_FALSE(stored->posted); ASSERT_EQUAL(document_entries(g_ledger->ib, doc_id), 0);
  press(a, ID_DOCUMENT_POST);
  ASSERT_TRUE(is_window(a));
  ASSERT_TRUE(stored->posted); ASSERT_EQUAL(document_entries(g_ledger->ib, doc_id), posted_entries);
  ASSERT_STR_EQUAL(get_window_item(a, ID_DOCUMENT_STATE)->title, ui_tr("Posted"));
  window_t *pane = get_window_item(a, ID_DOCUMENT_POSTINGS_PANE);
  press(a, ID_DOCUMENT_ENTRIES_TOGGLE); ASSERT_FALSE(window_is_visible(pane));
  press(a, ID_DOCUMENT_ENTRIES_TOGGLE); ASSERT_TRUE(window_is_visible(pane));
  ledger_command(ID_DOC_POST_CLOSE);
  ASSERT_FALSE(is_window(a));
  ASSERT_TRUE(stored->posted); ASSERT_EQUAL(document_entries(g_ledger->ib, doc_id), posted_entries);
  ASSERT_EQUAL(close_prompts, 0);
  deregister_window_hook(evCreate, count_close_prompt, NULL);
  destroy_window(frame);
  PASS();
}

static void test_quarter_budget(void) {
  TEST("assistant: Q1 demo worksheet, explicit year, proposals and no transaction changes");
  const char *configs[] = {"ru-2026", "de-2026"};
  for (size_t i = 0; i < ARRAY_LEN(configs); i++) {
    open_configuration(configs[i]);
    int docs = count_rows("ib", TABLE_DOCUMENTS), entries = count_rows("ib", TABLE_ENTRIES);
    char error[512] = "", text[65536];
    script_page_t *page = script_page_open(ASSISTANT_SHARE "/assistant", error, sizeof(error));
    ASSERT(page != NULL, error); ASSERT_NOT_NULL(script_page_create(page, NULL));
    set_text(page, "command", "Сверстай бюджет за первый квартал");
    ASSERT_TRUE(script_page_perform(page, "submit"));
    ASSERT(strstr(script_page_control(page, "summary")->title, "Which year?"), "year is requested explicitly");
    set_text(page, "command", "2026"); ASSERT_TRUE(script_page_perform(page, "submit"));
    window_t *report = script_page_control(page, "budget_report");
    send_message(report, edGetText, sizeof(text), text);
    ASSERT(strstr(text, "2026-01-01 — 2026-03-31"), "exact Q1 period");
    ASSERT(strstr(text, "coverage unknown"), "missing January/February coverage is visible");
    ASSERT(strstr(text, "not set"), "no invented proposed amounts");
    ASSERT(strstr(text, "Sources:"), "source audit trail");
    ASSERT(strstr(text, "Excluded internal/closing sides:"), "complete report reaches editor without truncation");
    if (i == 0) {
      ASSERT(strstr(text, "Quarter: actual 61050.00"), "RU net revenue excludes output VAT");
      ASSERT(strstr(text, "Quarter: actual 586070.00"), "RU expense transfers are not counted twice");
      ASSERT(strstr(text, "Quarter actual: -525020.00"), "RU actual net result");
    }
    char output[256]; snprintf(output, sizeof(output), "build/budget-%s.txt", configs[i]);
    FILE *file = fopen(output, "w"); ASSERT_NOT_NULL(file); fputs(text, file); fclose(file);
    strncat(text, "\nDraft note retained.", sizeof(text) - strlen(text) - 1);
    set_text(page, "budget_report", text);
    ASSERT_TRUE(script_page_perform(page, "collapse")); ASSERT_TRUE(script_page_perform(page, "expand"));
    send_message(report, edGetText, sizeof(text), text);
    ASSERT(strstr(text, "Draft note retained."), "full multiline text survives action round trip");
    set_text(page, "command", i == 0 ? "план 90.01 1 100000" : "план 8400 1 100000");
    ASSERT_TRUE(script_page_perform(page, "submit"));
    send_message(report, edGetText, sizeof(text), text);
    ASSERT(strstr(text, "100000.00"), "proposal entered and rendered");
    set_text(page, "command", "бюджет и проведи документы");
    ASSERT_TRUE(script_page_perform(page, "submit"));
    ASSERT_EQUAL(count_rows("ib", TABLE_DOCUMENTS), docs); ASSERT_EQUAL(count_rows("ib", TABLE_ENTRIES), entries);
    set_text(page, "command", "покажи клиентов"); ASSERT_TRUE(script_page_perform(page, "submit"));
    ASSERT(count_rows("assistant", 0) > 0, "existing assistant still works");
    script_page_close(page);
    if (i == 0) {
      ui_set_language("ru");
      page = script_page_open(ASSISTANT_SHARE "/assistant", error, sizeof(error));
      ASSERT(page != NULL, error); ASSERT_NOT_NULL(script_page_create(page, NULL));
      set_text(page, "command", "Сверстай бюджет за первый квартал 2026");
      ASSERT_TRUE(script_page_perform(page, "submit"));
      send_message(script_page_control(page, "budget_report"), edGetText, sizeof(text), text);
      ASSERT(strstr(text, "не задано") && strstr(text, "Источники:"), "Russian end-to-end worksheet");
      file = fopen("build/budget-ru-2026-ru.txt", "w"); ASSERT_NOT_NULL(file); fputs(text, file); fclose(file);
      script_page_close(page); ui_set_language("en");
    }
  }
  PASS();
}

static void test_imported_document_review(void) {
  TEST("Ledger imported document opens source details and all entries without an editor");
  open_configuration("ru-2026");
  db_document_t doc = { .doc_type_id = 4, .posted = true };
  ledger_copy_text(doc.number, sizeof(doc.number), "QA-1CD");
  ledger_copy_text(doc.date, sizeof(doc.date), "2026-03-20");
  ledger_copy_text(doc.import_source, sizeof(doc.import_source), "1cd:fixture");
  ledger_copy_text(doc.source_posted_state, sizeof(doc.source_posted_state), "unposted");
  const db_document_t *stored = (const db_document_t *)send_db_message(g_ledger->ib, dbInsert, TABLE_DOCUMENTS, &doc);
  ASSERT_NOT_NULL(stored);
  int id = stored->id;
  db_entry_t history = { .document_id = id, .debit_quantity_set = true, .debit_quantity_milli = 1500 };
  ASSERT_TRUE(send_db_message(g_ledger->ib, dbInsert, TABLE_ENTRIES, &history));
  db_import_document_detail_t detail = { .document_id = id, .line_number = 1 };
  ledger_copy_text(detail.section_name, sizeof(detail.section_name), "РасшифровкаПлатежа");
  ledger_copy_text(detail.value, sizeof(detail.value), "1.00");
  ASSERT_TRUE(send_db_message(g_ledger->ib, dbInsert, TABLE_IMPORT_DOCUMENT_DETAILS, &detail));
  window_t *frame = create_window_from_form(&ledger_main_window_form, 10, 30, NULL, ledger_main_proc, 0, NULL);
  ASSERT_NOT_NULL(frame);
  window_t *client = get_window_item(frame, ID_MAIN_WINDOW_DOCUMENTS_CLIENT);
  ASSERT_TRUE(ledger_open_record("documents", id));
  window_t *view = mdi_active_document(client);
  ASSERT_NOT_NULL(view);
  ASSERT_STR_EQUAL(get_window_item(view, ID_IMPORTED_DOCUMENT_SOURCE_STATE)->title, ui_tr("Unposted in 1C"));
  ASSERT(!get_window_item(view, ID_DOCUMENT_POST), "the imported snapshot has no native posting command");
  window_t *details = get_window_item(view, ID_IMPORTED_DOCUMENT_DETAILS);
  ASSERT_NOT_NULL(details);
  const db_import_document_detail_t *shown = (const db_import_document_detail_t *)send_message(details, tvGetRecord, 0, NULL);
  ASSERT(shown && shown->document_id == id && !strcmp(shown->value, "1.00"), "the detail table follows the document");
  window_t *postings = get_window_item(view, ID_IMPORTED_DOCUMENT_POSTINGS);
  const db_entry_t *entry = (const db_entry_t *)send_message(postings, tvGetRecord, 0, NULL);
  ASSERT(entry && entry->document_id == id, "the entries table follows the document");
  char rendered[32], expected[32];
  ASSERT_TRUE(db_get_field_text(db_dialog_database(view), TABLE_ENTRIES, entry, "debit_quantity", rendered, sizeof(rendered)));
  ASSERT_STR_EQUAL(rendered, ui_format_number(1.5, 3, expected, sizeof(expected)));
  ASSERT_TRUE(db_get_field_text(db_dialog_database(view), TABLE_ENTRIES, entry, "credit_quantity", rendered, sizeof(rendered)));
  ASSERT_STR_EQUAL(rendered, "");
  ledger_command(ID_FILE_SAVE);
  ASSERT_EQUAL(document_entries(g_ledger->ib, id), 1);
  send_message(view, evClose, 0, NULL);
  ASSERT_FALSE(is_window(view));
  destroy_window(frame);
  PASS();
}

int main(void) {
  TEST_START("Ledger assistant"); test_env_init();
  DB_CLASS(db_schema_xml); DB_CLASS(ledger_ib);
  memset(&state,0,sizeof(state)); g_ledger=&state;
  state.assistant_index = 1;
  snprintf(state.share_dir,sizeof(state.share_dir),SHARE);
  ledger_addons_init();
  test_assistant_models();
  test_assistant();
  test_imported_1cd_assistant();
  test_quarter_budget();
  test_assistant_companion();
  test_modeless_documents();
  test_untouched_document_close();
  test_document_postings_preview();
  test_imported_document_review();
  ledger_close_assistant(); ledger_script_close();
  unregister_database("ib"); unregister_database("cfg");
  destroy_database(state.ib); destroy_database(state.cfg);
  test_env_shutdown(); TEST_END();
}
