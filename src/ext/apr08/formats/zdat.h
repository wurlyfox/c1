#ifndef _PROTO_APR08_ZDAT_H_
#define _PROTO_APR08_ZDAT_H_

#include "../../../formats/zdat.h"

typedef struct {
  uint32_t world_count;
  zone_world worlds[8];
  uint32_t paths_idx;
  uint32_t path_count;
  uint32_t entity_count;
  uint32_t neighbor_count;
  eid_t neighbors[5];
  ns_loadlist loadlist;
  uint32_t display_flags;
  uint32_t sky_color_fill_height;
  uint32_t unknown_gfx[5];
  gool_colors object_colors;
  gool_colors player_colors;
} apr08_zone_header;

typedef struct {
  int8_t x, y, z;
  uint8_t unused;
} apr08_zone_entity_delta;

typedef struct {
  entry *parent_zone;
  uint16_t spawn_flags;
  uint16_t group;
  uint16_t id;
  uint16_t path_length;
  zone_entity_path_point loc;
  union {
    struct {
      int16_t init_flags_a;
      int16_t init_flags_b;
      int16_t init_flags_c;
    };
    ang16 rot;
  };
  uint8_t type;
  uint8_t subtype;
  apr08_zone_entity_delta deltas[];
} apr08_zone_entity;

#endif
