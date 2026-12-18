#ifndef _PROTO_APR08_WGEO_H_
#define _PROTO_APR08_WGEO_H_

#include "../../../formats/wgeo.h"

typedef struct {
BITFIELDS_08(
  uint32_t c_low:8,
  uint32_t b_idx:12,
  uint32_t a_idx:12,
  uint32_t unknown:28,
  uint32_t c_high:4,
  uint32_t unused:17,
  uint32_t tpag_idx:3,
  uint32_t tinf_idx:12
)
} apr08_wgeo_polygon;

typedef struct {
  int16_t x;
  int16_t y;
  int16_t z;
} apr08_wgeo_vertex;

#endif
