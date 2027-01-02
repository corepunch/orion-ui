#include <scener/model.h>
#include <scener/schema.h>

#define PATH_SIZE 2048

const char *scener_model_read(const scener_model_builder_t *b, const scener_schema_t *schema, void *out) {
	static char error[512];
	const char *src = b->attribute(b->context, "src", ""), *draft = b->attribute(b->context, "xml", "");
	char path[PATH_SIZE];
	if (draft[0]) return scener_schema_read_text(schema, draft, out, error, sizeof error) ? NULL : error;
	if (!src[0]) return "the model needs src, the path of its XML file";
	const bool whole = src[0] == '/' || !b->folder[0];
	if (snprintf(path, sizeof path, "%s%s%s", whole ? "" : b->folder, whole ? "" : "/", src) >= PATH_SIZE) return "src is too long a path";
	return scener_schema_read(schema, path, out, error, sizeof error) ? NULL : error;
}
