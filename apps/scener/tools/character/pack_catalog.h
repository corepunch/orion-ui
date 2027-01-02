/* Merge the downloadable catalog with locally installed versions. */
static const char *const catalog_harbor_names[] = {"Adrian", "Darius", "Frank", "Hawaiian", "Jay", "Jersey", "Leo", "Leon", "Marcus", "Nico", "Otis", "Photographer", "Plaid", "Policeman", "Policewoman", "Punk", "Sam", "Skater", "Stan", "Suit", "Wade", "Worker"};
typedef struct { char *source, *name, *folder; } catalog_row_t;
static int catalog_cmp(const void *a, const void *b) {
	const catalog_row_t *x = a, *y = b;
	int c = strcmp(x->source, y->source);
	return c ? c : strcmp(x->name, y->name);
}
static bool catalog_add(catalog_row_t **rows, size_t *count, size_t *cap, const char *source, const char *name, const char *folder) {
	for (size_t i = 0; i < *count; i++) if (!strcmp((*rows)[i].source, source) && !strcmp((*rows)[i].name, name)) {
		if (folder) { free((*rows)[i].folder); (*rows)[i].folder = strdup(folder); }
		return !folder || (*rows)[i].folder;
	}
	if (*count == *cap) { size_t n = *cap ? *cap * 2 : 32; void *p = realloc(*rows, n * sizeof **rows); if (!p) return false; *rows = p; *cap = n; }
	catalog_row_t *r = &(*rows)[(*count)++];
	r->source = strdup(source); r->name = strdup(name); r->folder = folder ? strdup(folder) : NULL;
	return r->source && r->name && (!folder || r->folder);
}
static int catalog(const char *root) {
	catalog_row_t *rows = NULL; size_t count = 0, cap = 0;
	for (size_t i = 0; i < sizeof catalog_harbor_names / sizeof *catalog_harbor_names; i++)
		if (!catalog_add(&rows, &count, &cap, HARBOR_SOURCE, catalog_harbor_names[i], NULL)) goto fail;
	DIR *top = opendir(root);
	if (top) {
		struct dirent *a;
		while ((a = readdir(top))) {
			if (a->d_name[0] == '.') continue;
			char one[PATH_MAX]; if (!path_format(one, "%s/%s", root, a->d_name)) continue;
			DIR *versions = opendir(one); if (!versions) continue;
			struct dirent *b;
			while ((b = readdir(versions))) {
				if (b->d_name[0] == '.') continue;
				char folder[PATH_MAX], manifest_path[PATH_MAX];
				if (!path_format(folder, "%s/%s", one, b->d_name)) continue;
				if (!path_format(manifest_path, "%s/manifest.json", folder)) continue;
				if (!regular(manifest_path)) continue;
				json_t *m = read_json(manifest_path); const json_t *v = m ? json_get(m, "version") : NULL;
				const char *id = m ? field(m, "id") : ""; const json_t *names = m ? json_get(m, "characters") : NULL;
				bool ok = m && valid_id(id) && v && v->kind == JSON_NUMBER && v->integer && v->number >= 1 && v->number <= 999999999 && valid_names(names);
                char expected[PATH_MAX], source[84];
                if (ok) ok = path_format(expected, "%s/%s/%.0f", root, id, v->number) && !strcmp(expected, folder);
                if (ok) snprintf(source, sizeof source, "pack:%s/%.0f", id, v->number);
                if (ok) for (const json_t *n = names->first; n; n = n->next) {
                    if (!catalog_add(&rows, &count, &cap, source, n->string, folder)) { json_free(m); closedir(versions); closedir(top); goto fail; }
				}
				if (!ok) fprintf(stderr, "Skipping %s: invalid manifest or path\n", manifest_path);
				json_free(m);
			}
			closedir(versions);
		}
		closedir(top);
	}
	qsort(rows, count, sizeof *rows, catalog_cmp);
	for (size_t i = 0; i < count; i++) {
		char drawing[PATH_MAX], spec[PATH_MAX], base[PATH_MAX];
		bool available = false; const char *shown = "";
		if (rows[i].folder) {
			snprintf(drawing, sizeof drawing, "%s/characters/%s.jpg", rows[i].folder, rows[i].name);
			snprintf(spec, sizeof spec, "%s/characters/%s.xml", rows[i].folder, rows[i].name);
			snprintf(base, sizeof base, "%s/%s", rows[i].folder, BASE);
			available = regular(drawing) && regular(spec) && regular(base);
			if (available) { char resolved[PATH_MAX]; if (absolute_path(drawing, resolved)) { snprintf(drawing, sizeof drawing, "%s", resolved); shown = drawing; } else available = false; }
		}
		printf("%s\t%s\t%d\t%s\n", rows[i].source, rows[i].name, available ? 1 : 0, shown);
	}
	for (size_t i = 0; i < count; i++) { free(rows[i].source); free(rows[i].name); free(rows[i].folder); } free(rows); return 0;
fail:
	for (size_t i = 0; i < count; i++) { free(rows[i].source); free(rows[i].name); free(rows[i].folder); } free(rows); return 1;
}
