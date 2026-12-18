#ifndef _PROTO_APR08_NS_H_
#define _PROTO_APR08_NS_H_

#include <ns.h>

typedef struct {
  union {
    uint32_t ptb_offsets[NSD_PTB_COUNT];
    nsd_pte* page_table_buckets[NSD_PTB_COUNT];
  };
  int page_count;
  size_t page_table_size;
  nsd_pte page_table[];
} apr08_nsd;

typedef struct {
  uint32_t magic;
  lid_t lid;
  eid_t zone_spawn;
  int path_idx_spawn;
  uint32_t unk_10;
  eid_t exec_map[NSD_EXEC_COUNT];
  uint32_t fov;
} apr08_nsd_ldat;

#endif
