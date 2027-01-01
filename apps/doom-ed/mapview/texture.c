#include <mapview/gl_compat.h>
#include <string.h>
#include <editor/editor.h>
#include <mapview/map.h>

#define MAX_TEXTURES 1024
#define MAX_TEXDIR 8

// PNAMES lump structure
typedef struct {
  int32_t nummappatches;      // Number of patches
  lumpname_t name[1];         // Array of patch names (variable size)
} mappatchnames_t;

// Post (column segment) structure
typedef struct {
  uint8_t topdelta;           // Top delta
  uint8_t length;             // Length of the post
                              // followed by length bytes of data and a 0 byte
} post_t;

// Disk records need not be aligned. Strife omits the column directory
// and the two obsolete shorts at the end of each patch reference.
static uint16_t texture_word(const uint8_t *p) {
  return p[0] | ((uint16_t)p[1] << 8);
}

texture_cache_t *flat_cache = NULL;
texture_cache_t *texture_cache = NULL;

const char *get_selected_texture(void) {
  return texture_cache->selected;
}

void set_selected_texture(const char *str) {
  memcpy(texture_cache->selected, str, sizeof(texname_t));
}

const char *get_selected_flat_texture(void) {
  return flat_cache->selected;
}

void set_selected_flat_texture(const char *str) {
  memcpy(flat_cache->selected, str, sizeof(texname_t));
}

// Convenience function to get flat texture
mapside_texture_t const *get_flat_texture(const char* name);
result_t win_textures(window_t *win, uint32_t msg, uint32_t wparam, void *lparam);

uint8_t* load_patch(void* patch_lump, int* width, int* height) {
  if (!patch_lump) return NULL;
  
  // Cast to patch structure for header access
  patch_t* header = (patch_t*)patch_lump;
  
  *width = header->width;
  *height = header->height;
  
  // Allocate memory for the patch data (RGBA)
  uint8_t* patch_data = calloc(*width * *height * 4, 1);
  if (!patch_data) {
    return NULL;
  }
  
  // Column offsets are directly accessible in the patch header
  int32_t* columnofs = header->columnofs;
  
  // Base address for byte calculations
  uint8_t* lump_bytes = (uint8_t*)patch_lump;
  
  // Process each column
  for (int x = 0; x < header->width; x++) {
    // Calculate position of this column's data
    uint8_t* column_data = lump_bytes + columnofs[x];
    
    // Process posts in this column
    while (1) {
      uint8_t topdelta = *column_data++;
      
      // 0xFF indicates end of column
      if (topdelta == 0xFF) break;
      
      uint8_t length = *column_data++;
      
      // Skip unused byte (padding)
      column_data++;
      
      // Read post data
      for (int y = 0; y < length; y++) {
        uint8_t color = *column_data++;
        
        // Store in RGBA format (alpha set to opaque)
        int pos = ((topdelta + y) * header->width + x) * 4;
        patch_data[pos] = color;     // R (temporarily storing color index)
        patch_data[pos + 1] = color; // G (you might want to map to palette later)
        patch_data[pos + 2] = color; // B (you might want to map to palette later)
        patch_data[pos + 3] = 255;   // A (opaque)
      }
      
      // Skip unused byte (padding)
      column_data++;
    }
  }
  
  return patch_data;
}

// Create a GL texture from the given texture definition and patches
static GLuint create_texture_from_definition(const uint8_t *record, size_t size,
                                             const mappatchnames_t *pnames, bool strife) {
  size_t header = strife ? 18 : 22, stride = strife ? 6 : 10;
  if (size < header) return 0;
  int width = texture_word(record + 12), height = texture_word(record + 14);
  unsigned count = texture_word(record + header - 2);
  if (!width || !height || width > 4096 || height > 4096 ||
      !count || count > (size - header) / stride) return 0;
  // Allocate memory for the composed texture (RGBA)
  uint8_t* texture_data = calloc(width * height * 4, 1);
  if (!texture_data) return 0;
  
  // Process each patch in the texture
  for (unsigned i = 0; i < count; i++) {
    const uint8_t *ref = record + header + stride * i;
    int patch = texture_word(ref + 4);
    if (patch >= pnames->nummappatches) {
      free(texture_data);
      return 0;
    }
    const char *patch_name = pnames->name[patch];
    // Find patch lump
    void *patch_lump = cache_lump(patch_name);
    if (!patch_lump) {
      fprintf(stderr, "Warning: Could not find patch: %.8s\n", patch_name);
      continue;
    }

    // Load patch data
    int patch_width, patch_height;
    uint8_t* patch_data = load_patch(patch_lump, &patch_width, &patch_height);
    if (!patch_data) continue;
    
    // Composite patch into texture at specified position
    int originx = (int16_t)texture_word(ref);
    int originy = (int16_t)texture_word(ref + 2);
    
    for (int y = 0; y < patch_height; y++) {
      int tex_y = originy + y;
      if (tex_y < 0 || tex_y >= height) continue;
      
      for (int x = 0; x < patch_width; x++) {
        int tex_x = originx + x;
        if (tex_x < 0 || tex_x >= width) continue;
        
        int patch_pos = (y * patch_width + x) * 4;
        int tex_pos = (tex_y * width + tex_x) * 4;
        
        // Only copy if pixel is opaque (has alpha = 255)
        if (patch_data[patch_pos + 3] == 255) {
          uint8_t color_index = patch_data[patch_pos];
          
          // Convert color index to RGB using palette
          texture_data[tex_pos] = palette[color_index].r;
          texture_data[tex_pos + 1] = palette[color_index].g;
          texture_data[tex_pos + 2] = palette[color_index].b;
          texture_data[tex_pos + 3] = 255; // Opaque
//          texture_data[tex_pos + 3] = color_index > 220 ? 0 : 255;
        }
      }
    }
    
    free(patch_data);
  }
  
  // Create OpenGL texture
  GLuint tex;
  R_GpuGenTextures(1, &tex);
  R_GpuBindTexture(GL_TEXTURE_2D, tex);
  
  R_GpuTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST_MIPMAP_LINEAR);
  R_GpuTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
  
  R_GpuTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, width, height, 0, GL_RGBA, GL_UNSIGNED_BYTE, texture_data);
  
  R_GpuGenerateMipmap(GL_TEXTURE_2D);
  
  free(texture_data);
  return tex;
}

// Check if a lump is a marker (like F_START, F_END)
bool is_marker(const char* name) {
  if (name[0] == 'F' && name[1] == '_' && strcmp(name + 2, "START") == 0) return true;
  if (name[0] == 'F' && name[1] == '_' && strcmp(name + 2, "END") == 0) return true;
  if (strcmp(name, "FF_START") == 0) return true;
  if (strcmp(name, "FF_END") == 0) return true;
  return false;
}

// Main function to allocate textures for map sides
int allocate_mapside_textures(void) {
  texture_cache = calloc(1, sizeof(*texture_cache) + MAX_TEXTURES * sizeof(mapside_texture_t));
  if (!texture_cache) return 0;
  filelump_t *names = find_lump("PNAMES");
  const mappatchnames_t *pnames = cache_lump("PNAMES");
  if (!names || names->size < 4 || !pnames || pnames->nummappatches < 0 ||
      (unsigned)pnames->nummappatches > (names->size - 4) / 8) return 0;
  bool strife = !strcmp(thing_catalog_name(), "Strife");
  for (int d = 1; d <= MAX_TEXDIR; d++) {
    char name[9];
    snprintf(name, sizeof(name), "TEXTURE%d", d);
    filelump_t *lump = find_lump(name);
    if (!lump || lump->size < 4) continue;
    const uint32_t *dir = cache_lump(name);
    if (!dir || dir[0] > (lump->size - 4) / 4) continue;
    for (uint32_t i = 1; i <= dir[0] && texture_cache->num_textures < MAX_TEXTURES; i++) {
      uint32_t offset = dir[i];
      if (offset > lump->size - 4 || lump->size - offset < 18) continue;
      const uint8_t *record = (const uint8_t *)dir + offset;
      if (!record[0] || record[0] == '-' || get_texture((const char *)record)) continue;
      GLuint handle = create_texture_from_definition(record, lump->size - offset, pnames, strife);
      if (!handle) continue;
      mapside_texture_t *tex = &texture_cache->textures[texture_cache->num_textures++];
      memcpy(tex->name, record, 8);
      tex->width = texture_word(record + 12);
      tex->height = texture_word(record + 14);
      tex->texture = handle;
    }
  }

  create_window("Textures", WINDOW_VSCROLL, MAKERECT(ui_get_system_metrics(kSystemMetricScreenWidth)-308, 376, 164, ui_get_system_metrics(kSystemMetricScreenHeight)-416), NULL, win_textures, 0, texture_cache);
  
  if (texture_cache->num_textures) {
    memcpy(texture_cache->selected, texture_cache->textures->name, sizeof(texname_t));
  }
  
  const char *wall = strife ? "BRKBRN02" : !strcmp(thing_catalog_name(), "Hexen") ? "CASTLE07" : "ASHWALL2";
  if (get_texture(wall)) set_selected_texture(wall);

  return texture_cache->num_textures;
}

// Free texture cache
void free_texture_cache(texture_cache_t* cache) {
  if (!cache) return;
  
  for (int i = 0; i < cache->num_textures; i++) {
    if (cache->textures[i].texture) {
      R_GpuDeleteTextures(1, &cache->textures[i].texture);
    }
  }
  
  cache->num_textures = 0;
}

// Get texture from cache by name
mapside_texture_t *get_texture_from_cache(texture_cache_t* cache, const char* name) {
  for (int i = 0; i < cache->num_textures; i++) {
    if (strncmp(cache->textures[i].name, name, 8) == 0) {
      return &cache->textures[i];
    }
  }
  
  return NULL;
}

// Convenience function to get texture
mapside_texture_t const *get_texture(const char* name) {
  return get_texture_from_cache(texture_cache, name);
}

/*
 Flat textures
 */

// Load a single flat texture and create an OpenGL texture
mapside_texture_t *
load_flat_texture(texname_t const floorpic)
{
  filelump_t *flat_lump = find_lump(floorpic);
  static mapside_texture_t tmp = {0};
  
  enum { width = 64, height = 64, pixels = width * height };
  if (!flat_lump) return NULL;
  const uint8_t *raw_flat = cache_lump(floorpic);
  if (!raw_flat) return NULL;
  // Hexen scrolling flats store the same tile twice in succession.
  if (flat_lump->size != pixels &&
      (flat_lump->size != 2 * pixels || memcmp(raw_flat, raw_flat + pixels, pixels))) {
    fprintf(stderr, "Warning: Flat %.8s has unexpected size: %u bytes\n", flat_lump->name, flat_lump->size);
    if (flat_lump->size < pixels) return NULL;
  }
  uint8_t *flat_data = malloc(pixels * 4);
  if (!flat_data) return NULL;

  // Convert color indices to RGBA using palette
  for (int i = 0; i < width * height; i++) {
    uint8_t index = raw_flat[i];
    flat_data[i * 4 + 0] = palette[index].r; // R
    flat_data[i * 4 + 1] = palette[index].g; // G
    flat_data[i * 4 + 2] = palette[index].b; // B
    flat_data[i * 4 + 3] = 255;              // A (always opaque)
  }
  
  // Create OpenGL texture
  GLuint tex;
  R_GpuGenTextures(1, &tex);
  R_GpuBindTexture(GL_TEXTURE_2D, tex);
  
  R_GpuTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST_MIPMAP_LINEAR);
  R_GpuTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
  
  R_GpuTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, width, height, 0, GL_RGBA, GL_UNSIGNED_BYTE, flat_data);
  
  R_GpuGenerateMipmap(GL_TEXTURE_2D);
  
  tmp.texture = tex;
  tmp.width = width;
  tmp.height = height;
  strncpy(tmp.name, floorpic, sizeof(texname_t));
  
  free(flat_data);

  return &tmp;
}

// Main function to allocate flat textures for map
int allocate_flat_textures(void) {
  flat_cache = malloc(sizeof(texture_cache_t) + MAX_TEXTURES * sizeof(mapside_texture_t));
  memset(flat_cache, 0, sizeof(texture_cache_t));
  
  // Find F_START and F_END markers
  int f_start = find_lump_num("F_START"), f_end = find_lump_num("F_END");
  int ff_start = find_lump_num("FF_START"), ff_end = find_lump_num("FF_END");
  
  if (f_start < 0 || f_end < 0 || f_start >= f_end) {
    fprintf(stderr, "Error: Could not find flat markers (F_START/F_END)\n");
    return 0;
  }
  
  // Load flats between F_START and F_END
  for (int i = f_start + 1; i < f_end; i++) {
    // Skip markers
    if (is_marker(get_lump_name(i))) continue;
    
    // Check if we're at capacity
    if (flat_cache->num_textures >= MAX_TEXTURES) break;
    
    // Check if flat is already in cache
    bool already_cached = false;
    for (int j = 0; j < flat_cache->num_textures; j++) {
      if (strncmp(flat_cache->textures[j].name, get_lump_name(i), 8) == 0) {
        already_cached = true;
        break;
      }
    }
    if (already_cached) continue;
    
    // Load the flat texture
    mapside_texture_t *tex = load_flat_texture(get_lump_name(i));
    if (tex) {
      flat_cache->textures[flat_cache->num_textures++] = *tex;
    }
  }
  
  // If FF_START/FF_END exist, load those flats too (DOOM II)
  if (ff_start >= 0 && ff_end >= 0 && ff_start < ff_end) {
    for (int i = ff_start + 1; i < ff_end; i++) {
      // Skip markers
      if (is_marker(get_lump_name(i))) continue;

      // Check if we're at capacity
      if (flat_cache->num_textures >= MAX_TEXTURES) break;
      
      // Check if flat is already in cache
      bool already_cached = false;
      for (int j = 0; j < flat_cache->num_textures; j++) {
        if (strncmp(flat_cache->textures[j].name, get_lump_name(i), 8) == 0) {
          already_cached = true;
          break;
        }
      }
      if (already_cached) continue;
      
      // Load the flat texture
      mapside_texture_t *tex = load_flat_texture(get_lump_name(i));
      if (tex) {
        flat_cache->textures[flat_cache->num_textures++] = *tex;
      }
    }
  }
  
//  // Process each sector to preload required flat textures
//  for (int i = 0; i < map->num_sectors; i++) {
//    mapsector_t* sector = &map->sectors[i];
//    
//    // If not loaded yet, try to find and load it
//    if (!get_flat_texture(sector->floorpic)) {
//      mapside_texture_t *tex = load_flat_texture(sector->floorpic);
//      if (tex && flat_cache->num_textures < MAX_TEXTURES) {
//        flat_cache->textures[flat_cache->num_textures++] = *tex;
//      }
//    }
//    
//    // If not loaded yet, try to find and load it
//    if (!get_flat_texture(sector->ceilingpic)) {
//      mapside_texture_t *tex = load_flat_texture(sector->ceilingpic);
//      if (tex && flat_cache->num_textures < MAX_TEXTURES) {
//        flat_cache->textures[flat_cache->num_textures++] = *tex;
//      }
//    }
//  }
  
  create_window("Flats", WINDOW_VSCROLL, MAKERECT(ui_get_system_metrics(kSystemMetricScreenWidth)-136, 376, 128, ui_get_system_metrics(kSystemMetricScreenHeight)-416), NULL, win_textures, 0, flat_cache);
  
  if (flat_cache->num_textures) {
    const mapside_texture_t *wood = get_flat_texture("F_WOOD01");
    set_selected_flat_texture(wood ? wood->name : flat_cache->textures->name);
  }
  
  return flat_cache->num_textures;
}

// Free flat texture cache
void free_flat_texture_cache(texture_cache_t* cache) {
  if (!cache) return;
  
  for (int i = 0; i < cache->num_textures; i++) {
    if (cache->textures[i].texture) {
      R_GpuDeleteTextures(1, &cache->textures[i].texture);
    }
  }
  
  cache->num_textures = 0;
}

// Get flat texture from cache by name
mapside_texture_t const *
get_flat_texture_from_cache(texture_cache_t* cache, const char* name) {
  for (int i = 0; i < cache->num_textures; i++) {
    if (strncmp(cache->textures[i].name, name, 8) == 0) {
      return &cache->textures[i];
    }
  }
  
  return NULL;
}

// Convenience function to get flat texture
mapside_texture_t const *
get_flat_texture(const char* name) {
  return get_flat_texture_from_cache(flat_cache, name);
}

char const* get_texture_name(int i) {
  return texture_cache->textures[i%texture_cache->num_textures].name;
}

char const* get_flat_texture_name(int i) {
  return flat_cache->textures[i%flat_cache->num_textures].name;
}

int get_texture_index(char const* name) {
  for (int i = 0; i < texture_cache->num_textures; i++) {
    if (!strncmp(name, texture_cache->textures[i].name, sizeof(texname_t))) {
      return i;
    }
  }
  return -1;
}

int get_flat_texture_index(char const* name) {
  for (int i = 0; i < flat_cache->num_textures; i++) {
    if (!strncmp(name, flat_cache->textures[i].name, sizeof(texname_t))) {
      return i;
    }
  }
  return -1;
}

// Load a sky texture and create an OpenGL texture
mapside_texture_t *
find_and_load_sky_texture(texname_t const skypic)
{
  static mapside_texture_t tmp = {0};
  
  // Sky textures in Doom are stored as patches
  int width, height;
  uint8_t* patch_data = load_patch(cache_lump(skypic), &width, &height);
  
  if (!patch_data) {
    fprintf(stderr, "Error: Failed to load sky texture %s\n", skypic);
    return 0;
  }
  
  // Now convert the color indices to RGBA using the palette
  uint8_t* sky_data = malloc(width * height * 4);
  if (!sky_data) {
    free(patch_data);
    return 0;
  }
  
  // Convert color indices to RGBA using palette
  for (int i = 0; i < width * height; i++) {
    if (patch_data[i * 4 + 3] == 255) { // Only copy opaque pixels
      uint8_t index = patch_data[i * 4]; // Color index is stored in the red channel
      sky_data[i * 4] = palette[index].r;     // R
      sky_data[i * 4 + 1] = palette[index].g; // G
      sky_data[i * 4 + 2] = palette[index].b; // B
      
      // For sky textures, use transparency for index 0 (typically black)
      // This allows parts of the sky to be transparent if needed
      sky_data[i * 4 + 3] = (index == 0) ? 0 : 255;
    } else {
      // Keep transparent pixels transparent
      sky_data[i * 4] = 0;
      sky_data[i * 4 + 1] = 0;
      sky_data[i * 4 + 2] = 0;
      sky_data[i * 4 + 3] = 0;
    }
  }
  
  // Create OpenGL texture
  GLuint tex;
  R_GpuGenTextures(1, &tex);
  R_GpuBindTexture(GL_TEXTURE_2D, tex);
  
  // For sky textures, we want different parameters:
  // - Use linear filtering for smoother appearance
  // - Enable horizontal wrapping for scrolling effect
  R_GpuTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
  R_GpuTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
  R_GpuTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
  R_GpuTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
  
  R_GpuTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, width, height, 0, GL_RGBA, GL_UNSIGNED_BYTE, sky_data);
  
  R_GpuGenerateMipmap(GL_TEXTURE_2D);
  
  free(patch_data);
  free(sky_data);
  
  tmp.texture = tex;
  tmp.width = width;
  tmp.height = height;
  strncpy(tmp.name, skypic, sizeof(texname_t));
  
  return &tmp;
}

// Function to load all sky textures for a map
// This should be called during map loading
int find_and_load_sky_textures(map_data_t* map)
{
  // Common sky texture names in Doom 2
  const char* sky_names[] = {
    "SKY1", "SKY2", "SKY3", "SKY4", "RSKY1", "RSKY2", "RSKY3", NULL
  };
  
  int sky_count = 0;
  
  // Try to load each sky texture
  for (int i = 0; sky_names[i] != NULL; i++) {
    mapside_texture_t* sky = find_and_load_sky_texture(sky_names[i]);
    if (sky) {
      // Add to the texture cache
      if (texture_cache->num_textures < MAX_TEXTURES) {
        texture_cache->textures[texture_cache->num_textures++] = *sky;
        sky_count++;
      }
    }
  }
  
  return sky_count;
}
