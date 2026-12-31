// form_loader_test.c — runtime .orion forms: controls, bindings resolved from a
// live schema, record forms named before they are declared, the attributes a
// script reads, and the forms the loader must leave out with a diagnostic.

#include "test_framework.h"
#include "test_env.h"
#include <orion/ui.h>
#include <orion/commctl/commctl.h>
#include <orion/commctl/form_loader.h>

enum { TABLE_PEOPLE = 1, TABLE_PETS = 2 };

typedef struct { int id; char name[32]; int age; bool active; char born[11]; } person_t;
typedef struct { int id; int owner_id; char name[24]; int vet_id; } pet_t;

static const db_field_meta_t person_meta[] = {
  { "id", DB_TYPE_INT, offsetof(person_t, id), 0, 0 },         { "name", DB_TYPE_STRING, offsetof(person_t, name), 32, 0 },
  { "age", DB_TYPE_INT, offsetof(person_t, age), 0, 0 },       { "active", DB_TYPE_BOOL, offsetof(person_t, active), 0, 0 },
  { "born", DB_TYPE_DATE, offsetof(person_t, born), 11, 0 },
};
static const db_field_schema_t person_fields[] = {
  { "id", DB_TYPE_INT, 0, true, NULL, NULL },   { "name", DB_TYPE_STRING, 32, false, NULL, NULL },
  { "age", DB_TYPE_INT, 0, false, NULL, NULL }, { "active", DB_TYPE_BOOL, 0, false, NULL, NULL },
  { "born", DB_TYPE_DATE, 11, false, NULL, NULL },
};
static const db_field_meta_t pet_meta[] = {
  { "id", DB_TYPE_INT, offsetof(pet_t, id), 0, 0 }, { "owner_id", DB_TYPE_INT, offsetof(pet_t, owner_id), 0, 0 },
  { "name", DB_TYPE_STRING, offsetof(pet_t, name), 24, 0 }, { "vet_id", DB_TYPE_INT, offsetof(pet_t, vet_id), 0, 0 },
};
static const db_field_schema_t pet_fields[] = {
  { "id", DB_TYPE_INT, 0, true, NULL, NULL }, { "owner_id", DB_TYPE_INT, 0, false, "people", "id" },
  { "name", DB_TYPE_STRING, 24, false, NULL, NULL }, { "vet_id", DB_TYPE_INT, 0, false, "people", "id" },
};
static const db_table_schema_t tables[] = {
  { TABLE_PEOPLE, "people", NULL, person_fields, 5, NULL, 0, sizeof(person_t), person_meta, 5, false },
  { TABLE_PETS, "pets", NULL, pet_fields, 4, NULL, 0, sizeof(pet_t), pet_meta, 4, false },
};
static const db_schema_def_t schema = { "club", "db_schema_xml", NULL, tables, 2 };

static const char kDoc[] =
  "<orion>\n"
  "  <menus><menu name=\"file\" label=\"File\" /></menus>\n"
  "  <forms>\n"
  "    <form name=\"people\" title=\"People\" width=\"400\" height=\"300\">\n"
  "      <TableView name=\"list\" source=\"club.people\" form=\"person\" flags=\"vscroll,flexspace\">\n"
  "        <Column field=\"name\" title=\"Name\" width=\"0\" />\n"
  "        <Column field=\"age\" title=\"Age\" width=\"40\" total=\"sum\" />\n"
  "      </TableView>\n"
  "      <TableView name=\"pets\" source=\"club.pets\">\n"
  "        <Column field=\"name\" title=\"Pet\" />\n"
  "      </TableView>\n"
  "      <TableView name=\"vet_pets\" source=\"club.pets\" master=\"list\" master-field=\"vet_id\">\n"
  "        <Column field=\"name\" title=\"Pet\" />\n"
  "      </TableView>\n"
  "      <StackView orientation=\"horizontal\">\n"
  "        <Button name=\"add\" text=\"Add\" target=\"list\" action=\"insert\" />\n"
  "        <Button name=\"calculate\" text=\"Calculate\" action=\"calculate\" />\n"
  "      </StackView>\n"
  "    </form>\n"
  "    <form name=\"person\" title=\"Person\" width=\"300\">\n"
  "      <TextBox name=\"name\" field=\"club.people.name\" placeholder=\"Full name\" />\n"
  "      <TextBox name=\"age\" field=\"club.people.age\" />\n"
  "      <TextBox name=\"born\" field=\"club.people.born\" />\n"
  "      <CheckBox name=\"active\" text=\"Active\" field=\"club.people.active\" />\n"
  "      <Button name=\"ok\" text=\"OK\" action=\"club.people.update\" />\n"
  "      <Button name=\"cancel\" text=\"Cancel\" />\n"
  "    </form>\n"
  "    <form name=\"no_width\" title=\"Broken\"><Label text=\"x\" /></form>\n"
  "    <form name=\"bad_flag\" width=\"10\"><Label text=\"x\" flags=\"WINDOW_NONSENSE\" /></form>\n"
  "    <form name=\"with_toolbar\" width=\"10\"><Toolbar><Button command=\"file.open\" /></Toolbar></form>\n"
  "    <form name=\"bad_source\" width=\"10\"><TableView source=\"club.nothing\" /></form>\n"
  "    <form name=\"bad_record_form\" width=\"10\"><TableView source=\"club.people\" form=\"nowhere\" /></form>\n"
  "    <form name=\"two_tables\" width=\"10\">\n"
  "      <TextBox field=\"club.people.name\" /><TextBox field=\"club.pets.name\" />\n"
  "    </form>\n"
  "  </forms>\n"
  "</orion>\n";

static database_t *g_db;

static form_library_t *load(void) { return form_library_parse(kDoc, sizeof(kDoc) - 1, "club.orion"); }

static void test_rejects_non_orion(void) {
  TEST("form_library_parse: a document that is not <orion> yields no library");
  static const char other[] = "<html><body /></html>";
  ASSERT_NULL(form_library_parse(other, sizeof(other) - 1, "page.html"));
  ASSERT_NULL(form_library_parse("<orion>", 7, "broken.orion"));
  ASSERT_NULL(form_library_load("does/not/exist.orion"));
  PASS();
}

static void test_forms_and_rejections(void) {
  TEST("form_library: valid forms load; each broken one is left out alone");
  form_library_t *lib = load();
  ASSERT_NOT_NULL(lib);
  ASSERT_EQUAL(form_library_form_count(lib), 2);
  ASSERT_STR_EQUAL(form_library_form_at(lib, 0)->id, "people");
  ASSERT_STR_EQUAL(form_library_form_at(lib, 1)->id, "person");
  ASSERT_NULL(form_library_form_at(lib, 2));
  const char *left_out[] = { "no_width", "bad_flag", "with_toolbar", "bad_source", "bad_record_form", "two_tables" };
  for (size_t i = 0; i < ARRAY_LEN(left_out); i++) ASSERT_NULL(form_library_form(lib, left_out[i]));
  form_library_free(lib);
  PASS();
}

static void test_direct_page_commands(void) {
  TEST("direct pages use the ribbon command and the destination's focus control");
  static const char xml[] =
    "<orion><menus><menu name='view' label='View'><item name='edit' label='Edit' action='edit'/></menu></menus>"
    "<ribbon><Menu menu='view'/><Tab label='Edit' command='view.edit'><Group label='Edit'><Button command='view.edit'/></Group></Tab></ribbon>"
    "<forms><form name='main' width='400' role='host'><Page form='details' command='view.edit'/></form>"
    "<form name='bad' width='400' role='host'><Page form='details' command='view.missing'/></form>"
    "<form name='details' width='400' role='page' focus='editor'><TextEdit name='editor'/></form></forms></orion>";
  form_library_t *lib = form_library_parse(xml, sizeof(xml) - 1, "direct.orion");
  ASSERT_NOT_NULL(lib);
  const form_def_t *host = form_library_form(lib, "main");
  ASSERT_NOT_NULL(host);
  ASSERT_NULL(form_library_form(lib, "bad"));
  ASSERT_EQUAL(host->child_count, 0);
  ASSERT_EQUAL(host->page_binding_count, 1);
  ASSERT_EQUAL(host->page_bindings[0].bar_id, 0);
  ASSERT_EQUAL(host->initial_page, form_ribbon_command_id(form_library_ribbon(lib), "view.edit"));
  ASSERT_EQUAL(host->initial_page, form_library_ribbon(lib)->def.tabs[0].command);
  ASSERT_EQUAL(form_library_ribbon(lib)->def.row_menu_count, 1);
  ASSERT_STR_EQUAL(form_library_ribbon(lib)->def.row_menus[0].label, "View");
  ASSERT_EQUAL(form_library_ribbon(lib)->def.row_menus[0].items[0].id,
                form_ribbon_command_id(form_library_ribbon(lib), "view.edit"));
  ASSERT_EQUAL(host->page_bindings[0].focus_id, form_library_control_id(lib, host->page_bindings[0].form, "editor"));
  form_library_free(lib);
  PASS();
}

static void test_controls(void) {
  TEST("form_library: controls, ids, targets, master/detail and record forms");
  form_library_t *lib = load();
  const form_def_t *people = form_library_form(lib, "people"), *person = form_library_form(lib, "person");
  ASSERT_STR_EQUAL(people->name, "People");
  ASSERT_TRUE(people->flags & WINDOW_AUTO_LAYOUT);
  ASSERT_EQUAL(people->child_count, 6);

  uint32_t list = form_library_control_id(lib, people, "list"), pets = form_library_control_id(lib, people, "pets");
  uint32_t add = form_library_control_id(lib, people, "add"), calculate = form_library_control_id(lib, people, "calculate");
  ASSERT_TRUE(list >= FORM_LIBRARY_ID_BASE && pets && add && calculate);
  ASSERT_EQUAL(form_library_control_id(lib, people, "nothing"), 0);

  const form_ctrl_def_t *tv = form_library_control(lib, people, list);
  ASSERT_STR_EQUAL(tv->class_name, "TableView");
  ASSERT_TRUE(tv->flags & WINDOW_VSCROLL);
  const tableview_params_t *p = tv->lparam;
  ASSERT_EQUAL(p->table_id, TABLE_PEOPLE);
  ASSERT_STR_EQUAL(p->field_names[1], "age");
  ASSERT_NULL(p->field_names[2]);
  ASSERT_EQUAL(p->column_widths[1], 40);
  ASSERT_TRUE(p->column_totals && !p->column_totals[0] && p->column_totals[1]);
  ASSERT(p->record_form == person, "form= names a form declared later in the file");

  const tableview_params_t *detail = form_library_control(lib, people, pets)->lparam;
  ASSERT_EQUAL(detail->master_id, list);
  ASSERT_EQUAL(detail->master_filter_field, 1);
  ASSERT_STR_EQUAL(detail->master_key, "id");
  const tableview_params_t *vets = form_library_control(lib, people, form_library_control_id(lib, people, "vet_pets"))->lparam;
  ASSERT(vets->master_id == list && vets->master_filter_field == 3, "master-field picks the relation to follow, not the first");

  const form_ctrl_def_t *button = form_library_control(lib, people, add);
  ASSERT_EQUAL(button->target, list);
  ASSERT_EQUAL(button->target_message, tvInsertRecord);
  ASSERT_TRUE(form_library_control(lib, people, button->parent)->flags & WINDOW_STACK_HORIZONTAL);
  ASSERT_STR_EQUAL(form_library_control_attr(lib, people, calculate, "action"), "calculate");
  ASSERT_NULL(form_library_control_attr(lib, people, calculate, "target"));
  ASSERT_NULL(form_library_control_attr(lib, person, calculate, "action"));
  form_library_free(lib);
  PASS();
}

static void test_bindings(void) {
  TEST("form_library: field= binds through the live schema with typed DDX");
  form_library_t *lib = load();
  const form_def_t *f = form_library_form(lib, "person");
  ASSERT_STR_EQUAL(f->db_name, "club");
  ASSERT_STR_EQUAL(f->db_table, "people");
  ASSERT_EQUAL(f->db_table_id, TABLE_PEOPLE);
  ASSERT_EQUAL((int)f->db_record_size, (int)sizeof(person_t));
  ASSERT_EQUAL(f->binding_count, 4);
  ASSERT_EQUAL(f->bindings[0].getter, edGetText);
  ASSERT_EQUAL((int)f->bindings[0].wparam, 32);
  ASSERT_EQUAL((int)f->bindings[1].offset, (int)offsetof(person_t, age));
  ASSERT_TRUE(f->bindings[1].push == ddx_push_int && f->bindings[2].push == ddx_push_date);
  ASSERT_TRUE(f->bindings[3].push == ddx_push_check);
  ASSERT_EQUAL(f->ok_id, form_library_control_id(lib, f, "ok"));
  ASSERT_EQUAL(f->cancel_id, form_library_control_id(lib, f, "cancel"));
  ASSERT_STR_EQUAL(form_library_control(lib, f, form_library_control_id(lib, f, "name"))->placeholder, "Full name");
  form_library_free(lib);
  PASS();
}

static result_t dialog_proc(window_t *win, uint32_t msg, uint32_t wparam, void *lparam) {
  (void)win; (void)wparam; (void)lparam;
  return msg == evCreate || msg == evDestroy;
}

static void test_window_from_runtime_form(void) {
  TEST("form_library: a runtime form builds a window and exchanges a record");
  form_library_t *lib = load();
  const form_def_t *f = form_library_form(lib, "person");
  window_t *win = create_window_from_form(f, 0, 0, NULL, dialog_proc, 0, NULL);
  ASSERT_NOT_NULL(win);
  person_t in = { .name = "Ada", .age = 36, .active = true, .born = "1815-12-10" }, out = {0};
  dialog_push(win, &in, f->bindings, f->binding_count);
  window_t *name = get_window_item(win, form_library_control_id(lib, f, "name"));
  ASSERT_NOT_NULL(name);
  ASSERT_STR_EQUAL(name->title, "Ada");
  dialog_pull(win, &out, f->bindings, f->binding_count);
  ASSERT_STR_EQUAL(out.name, "Ada");
  ASSERT_EQUAL(out.age, 36);
  ASSERT_TRUE(out.active);
  destroy_window(win);
  form_library_free(lib);
  PASS();
}

static const char kDeclared[] =
  "<orion>\n"
  "  <databases>\n"
  "    <database name=\"scratch\" class=\"db_schema_xml\">\n"
  "      <table name=\"debts\" transient=\"true\">\n"
  "        <field name=\"id\" type=\"integer\" key=\"YES\" />\n"
  "        <field name=\"overdue\" type=\"boolean\" />\n"
  "        <field name=\"amount\" type=\"double\" precision=\"2\" />\n"
  "        <field name=\"person_id\" type=\"integer\" relation=\"club.people.id\" on-delete=\"cascade\" />\n"
  "        <field name=\"note\" type=\"string\" length=\"40\" default=\"none\" />\n"
  "      </table>\n"
  "    </database>\n"
  "  </databases>\n"
  "  <forms>\n"
  "    <form name=\"debts\" width=\"300\">\n"
  "      <TableView name=\"rows\" source=\"scratch.debts\"><Column field=\"amount\" title=\"Amount\" /></TableView>\n"
  "    </form>\n"
  "  </forms>\n"
  "</orion>\n";

typedef struct { int id; bool overdue; double amount; int person_id; char note[40]; } debt_t;

static void test_declared_database(void) {
  TEST("form_library: a document's own <database> gets a runtime schema forms can use");
  form_library_t *lib = form_library_parse(kDeclared, sizeof(kDeclared) - 1, "scratch.orion");
  ASSERT_EQUAL(form_library_schema_count(lib), 1);
  const db_schema_def_t *schema = form_library_schema(lib, "scratch");
  ASSERT_NOT_NULL(schema);
  ASSERT(schema == form_library_schema_at(lib, 0), "the schema is found by name and by index");
  const db_table_schema_t *t = &schema->tables[0];
  ASSERT_TRUE(t->transient);
  ASSERT_EQUAL((int)t->record_size, (int)sizeof(debt_t));
  ASSERT_EQUAL((int)t->meta[2].offset, (int)offsetof(debt_t, amount));
  ASSERT_EQUAL((int)t->meta[4].offset, (int)offsetof(debt_t, note));
  ASSERT_EQUAL(t->meta[2].precision, 2);
  ASSERT_STR_EQUAL(t->fields[3].relation_table, "club.people");
  ASSERT_EQUAL(t->fields[3].delete_rule, DB_DELETE_CASCADE);
  ASSERT_EQUAL(t->join_count, 1);
  ASSERT_STR_EQUAL(t->joins[0].name, "person");

  const form_def_t *form = form_library_form(lib, "debts");
  ASSERT(form != NULL, "a form resolves a table the same document declares");
  database_t *db = create_database_with_schema("scratch", "db_schema_xml", schema, "");
  register_database("scratch", db);
  debt_t row = {0};
  send_db_message(db, dbInitRecord, 0, &row);
  ASSERT_STR_EQUAL(row.note, "none");
  row.amount = 12.5;
  ASSERT_NOT_NULL((void *)send_db_message(db, dbInsert, 0, &row));
  debt_t *found = (debt_t *)send_db_message(db, dbFind, 0, (void *)(intptr_t)1);
  ASSERT_TRUE(found && found->amount == 12.5);
  ASSERT(unregister_database("scratch"), "a database leaves the registry");
  ASSERT_NULL(get_database_by_name("scratch"));
  destroy_database(db);
  form_library_free(lib);
  PASS();
}

int main(int argc, char **argv) {
  (void)argc; (void)argv;
  TEST_START("Runtime form loader");
  test_env_init();
  DB_CLASS(db_schema_xml);
  g_db = create_database_with_schema("club", "db_schema_xml", &schema, "");
  register_database("club", g_db);
  test_rejects_non_orion();
  test_forms_and_rejections();
  test_direct_page_commands();
  test_controls();
  test_bindings();
  test_window_from_runtime_form();
  test_declared_database();
  destroy_database(g_db);
  test_env_shutdown();
  TEST_END();
}
