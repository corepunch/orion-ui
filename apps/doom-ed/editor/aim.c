#include <editor/editor.h>
#include <mapview/sprites.h>
#include <math.h>

enum { AIM_RANGE = 2000, MAX_ROOMS = 4096 };

typedef struct {
  float x, y, z, dx, dy, dz;
} ray_t;

static vec3 along(const ray_t *ray, float t) {
  return v3(ray->x + ray->dx * t, ray->y + ray->dy * t, ray->z + ray->dz * t);
}

// The line through which the ray leaves a room, and the side it is seen from.
static int leave_room(const map_data_t *map, int sector, const ray_t *ray, float from, int last, float *at, int *side) {
  const mapsector2_t *cell = &map->floors.sectors[sector];
  int found = -1;
  *at = AIM_RANGE;
  for (uint32_t i = 0; i < cell->line_count; i++) {
    int index = map->floors.lines[cell->first_line + i];
    const maplinedef_t *line = &map->linedefs[index];
    mapvertex_t a = map->vertices[line->start], b = map->vertices[line->end];
    float ex = b.x - a.x, ey = b.y - a.y, ax = a.x - ray->x, ay = a.y - ray->y;
    float cross = ray->dx * ey - ray->dy * ex;
    if (index == last || fabsf(cross) < 1e-6f) continue;
    float t = (ax * ey - ay * ex) / cross, u = (ax * ray->dy - ay * ray->dx) / cross;
    int facing = cross < 0 ? 0 : 1;
    if (t < from || t >= *at || u < 0 || u > 1 || line->sidenum[facing] == UINT16_MAX ||
        map->sidedefs[line->sidenum[facing]].sector != sector) continue;
    *at = t;
    *side = facing;
    found = index;
  }
  return found;
}

static float aim_surface(const map_data_t *map, int sector, const ray_t *ray, aim_t *aim) {
  float from = 0;
  int last = -1;
  for (int step = 0; step < MAX_ROOMS; step++) {
    const mapsector_t *room = &map->sectors[sector];
    float at;
    int side = 0, index = leave_room(map, sector, ray, from, last, &at, &side);
    float plane = ray->dz < 0 ? room->floorheight : room->ceilingheight;
    if (ray->dz) {
      float t = (plane - ray->z) / ray->dz;
      if (t >= 0 && t <= at) {
        aim->surface = sector | (ray->dz < 0 ? PIXEL_FLOOR : PIXEL_CEILING);
        aim->low = aim->high = plane;
        aim->point = along(ray, t);
        return t;
      }
    }
    if (index < 0) return AIM_RANGE;
    const maplinedef_t *line = &map->linedefs[index];
    const mapsidedef_t *def = &map->sidedefs[line->sidenum[side]];
    bool shared = line->sidenum[!side] != UINT16_MAX;
    const mapsector_t *other = shared ? &map->sectors[map->sidedefs[line->sidenum[!side]].sector] : room;
    float z = ray->z + ray->dz * at;
    int sill = MIN(room->ceilingheight, MAX(room->floorheight, other->floorheight));
    int lintel = MAX(sill, MIN(room->ceilingheight, other->ceilingheight));
    int kind = z < sill ? PIXEL_BOTTOM : z > lintel ? PIXEL_TOP : PIXEL_MID;
    if (kind == PIXEL_TOP && sky_ceiling(room) && sky_ceiling(other)) return at;
    if (kind != PIXEL_MID || !shared || get_texture(def->midtexture)) {
      aim->surface = line->sidenum[side] | kind;
      aim->line = index;
      aim->low = kind == PIXEL_BOTTOM ? room->floorheight : kind == PIXEL_MID ? sill : lintel;
      aim->high = kind == PIXEL_BOTTOM ? sill : kind == PIXEL_MID ? lintel : room->ceilingheight;
      aim->point = along(ray, at);
      return at;
    }
    sector = map->sidedefs[line->sidenum[!side]].sector;
    from = at;
    last = index;
  }
  return AIM_RANGE;
}

// Pictures always face the player, so each one is an upright rectangle across the line of sight.
bool thing_picture(const map_data_t *map, const mapthing_t *thing, float *width, float *low, float *high) {
  if (thing->type == 1 || thing->sector_index < 0 || thing->sector_index >= map->num_sectors) return false;
  const sprite_t *sprite = get_thing_sprite_name(thing->type, 0);
  if (!sprite) return false;
  *width = sprite->width;
  *high = map->sectors[thing->sector_index].floorheight + thing->height + sprite->offsety;
  *low = *high - sprite->height;
  return true;
}

bool find_aim(const map_data_t *map, const player_t *player, aim_t *aim) {
  *aim = (aim_t){.surface = PIXEL_NONE, .thing = -1, .line = -1};
  const mapsector_t *under = find_player_sector(map, player->x, player->y);
  if (!under || map->floors.num_sectors != map->num_sectors) return false;
  float angle = player->angle * (float)M_PI / 180, pitch = player->pitch * (float)M_PI / 180;
  ray_t ray = {player->x, player->y, player->z, -cosf(angle) * cosf(pitch), sinf(angle) * cosf(pitch), sinf(pitch)};
  float nearest = aim_surface(map, (int)(under - map->sectors), &ray, aim);
  float level = ray.dx * ray.dx + ray.dy * ray.dy;
  for (int i = 0; level > 1e-6f && i < map->num_things; i++) {
    const mapthing_t *thing = &map->things[i];
    float width, low, high, x = thing->x - ray.x, y = thing->y - ray.y;
    float t = (x * ray.dx + y * ray.dy) / level, z = ray.z + ray.dz * t;
    if (t < 8 || t >= nearest || !thing_picture(map, thing, &width, &low, &high)) continue;
    if (fabsf(x * ray.dy - y * ray.dx) > width / 2 * sqrtf(level) || z < low || z > high) continue;
    nearest = t;
    *aim = (aim_t){.surface = PIXEL_NONE, .thing = i, .line = -1, .low = low, .high = high, .point = along(&ray, t)};
  }
  return aim->thing >= 0 || aim->surface != PIXEL_NONE;
}

// Names in a map are padded with zeros.
void set_picture(char *texture, const char *name) {
  memset(texture, 0, sizeof(texname_t));
  memcpy(texture, name, strnlen(name, sizeof(texname_t)));
}

char *surface_texture(map_data_t *map, uint32_t surface) {
  int index = surface & ~PIXEL_MASK;
  switch (surface & PIXEL_MASK) {
    case PIXEL_FLOOR: return index < map->num_sectors ? map->sectors[index].floorpic : NULL;
    case PIXEL_CEILING: return index < map->num_sectors ? map->sectors[index].ceilingpic : NULL;
    case PIXEL_BOTTOM: return index < map->num_sidedefs ? map->sidedefs[index].bottomtexture : NULL;
    case PIXEL_MID: return index < map->num_sidedefs ? map->sidedefs[index].midtexture : NULL;
    case PIXEL_TOP: return index < map->num_sidedefs ? map->sidedefs[index].toptexture : NULL;
    default: return NULL;
  }
}

// Floors and ceilings move up and down and never cross. On walls the picture slides.
void move_surface(map_data_t *map, uint32_t surface, int x, int y) {
  int index = surface & ~PIXEL_MASK;
  if (!surface_texture(map, surface)) return;
  switch (surface & PIXEL_MASK) {
    case PIXEL_FLOOR:
      map->sectors[index].floorheight = MIN(map->sectors[index].floorheight + y, map->sectors[index].ceilingheight);
      break;
    case PIXEL_CEILING:
      map->sectors[index].ceilingheight = MAX(map->sectors[index].ceilingheight + y, map->sectors[index].floorheight);
      break;
    default:
      map->sidedefs[index].textureoffset += x;
      map->sidedefs[index].rowoffset += y;
      break;
  }
}
