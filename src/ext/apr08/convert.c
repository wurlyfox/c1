#include "convert.h"
#include "ns.h"
#include "formats/gool.h"
#include "../../formats/wgeo.h"
#include "../../formats/zdat.h"
#include "formats/midi.h"

#include "ext/apr08/formats/wgeo.h"
#include "ext/apr08/formats/zdat.h"
#include "ext/ns.h"

/**
 * Check if the given data represents a valid apr08 NSD.
 * 
 * @param data Pointer to the NSD data.
 * @param size Size of the NSD data.
 * @return 1 if valid, 0 otherwise.
 */
int Apr08NSDCheck(const uint8_t *data, size_t size) {
  const apr08_nsd *nsd;

  if (!data || size < sizeof(apr08_nsd))
    return 0;
  nsd = (const apr08_nsd*)data;
  size -= sizeof(apr08_nsd);
  return size % sizeof(nsd_pte) == 0
      && size / sizeof(nsd_pte) == nsd->page_table_size;
}

/* check if the given entry represents a valid apr08 Wgeo */
static int Apr08WgeoValidate(const entry *en) {
  const wgeo_header *wh;
  const apr08_wgeo_polygon *polys, *p;
  wgeo_texinfo *info;
  size_t wh_size, texinfos_size, polys_size, verts_size;
  int i;

  if (en->item_count != 3)
    return 0;
  wh = (const wgeo_header *)NSEntryItem(en, 0);
  /* these poly/vert counts would exceed a page */
  if (wh->poly_count > PAGE_SIZE / sizeof(apr08_wgeo_polygon)
   || wh->vert_count > PAGE_SIZE / sizeof(apr08_wgeo_vertex))
    return 0;
  /* validate that the item sizes match the header counts */
  wh_size = NSEntryItemSize((entry*)en, 0);
  if (wh_size < sizeof(wgeo_header))
    return 0;
  texinfos_size = wh_size - sizeof(wgeo_header);
  if ((texinfos_size / sizeof(uint32_t)) < wh->texinfo_count)
    return 0;
  polys_size = NSEntryItemSize((entry*)en, 1);
  if ((polys_size / sizeof(apr08_wgeo_polygon)) != wh->poly_count)
    return 0;
  verts_size = NSEntryItemSize((entry*)en, 2);
  if ((verts_size / sizeof(apr08_wgeo_vertex)) < wh->vert_count)
    return 0;
  /* validate that indices referenced by polys are within the item boundaries */
  polys = (const apr08_wgeo_polygon *)NSEntryItem((entry*)en, 1);
  for (i=0;i<(int)wh->poly_count;i++) {
    p = &polys[i];
    if (p->tinf_idx >= wh->texinfo_count
     || p->a_idx >= wh->vert_count 
     || p->b_idx >= wh->vert_count
     || (((uint32_t)p->c_high << 8) | p->c_low) >= wh->vert_count)
      return 0;
    info = wgeo_texinfo(wh, p->tinf_idx);
    if (info->type && (p->tpag_idx >= wh->tpag_count))
      return 0;
  }
  return 1;
}

/* check if the given entry represents a valid apr08 zone;
   validates counts for the zone header */
static int Apr08ZoneValidate(const entry *en) {
  const apr08_zone_header *zh;

  zh = (const apr08_zone_header*)NSEntryItem(en, 0);
  return en->item_count >= 2 
      && zh->world_count <= 8
      && zh->neighbor_count <= 5
      && zh->path_count <= (uint32_t)en->item_count - 2
      && zh->entity_count == (uint32_t)en->item_count - 2 - zh->path_count;
}

static int NSLdatValidate(const nsd_ldat *ldat, uint32_t lid) {
  return ldat->magic == MAGIC_LDAT && ldat->lid == lid;
}

/*
  for most entry types, conversion can be done in place, as
  all pages of known apr08 asset data containing those entry types
  have enough space to accomodate the converted retail data
  as a replacement; no NSF extension or NSD page table modification
  is necessary

  the exception is for GOOL entries, whose conversion generally 
  produces a larger output size than the original entry; when this
  occurs and the containing page does not have enough space, the
  entry may need to be relocated to another page and the NSF may 
  need to be extended with additional pages if no other pages have
  space
*/

static uint32_t Apr08WgeoVertHash(const wgeo_vertex *v) {
  uint32_t hash;
  const uint8_t *p;
  int i;

  hash = 2166136261u;
  p = (const uint8_t*)v;
  for (i=0;i<(int)sizeof(wgeo_vertex);i++)
    hash = (hash ^ p[i]) * 16777619u;
  return hash;
}

static int Apr08WgeoVertId(const wgeo_vertex *vert,
                           const wgeo_vertex *verts,
                           uint16_t table[8192], int *count) {
  uint32_t hash;
  int slot;
  
  hash = Apr08WgeoVertHash(vert);
  slot = hash & 8191;
  while (table[slot] && memcmp(&verts[table[slot]-1], vert, sizeof(wgeo_vertex)))
    slot = (slot + 1) & 8191;
  if (!table[slot])
    table[slot] = ++(*count);
  return table[slot] - 1;
}

/* convert an apr08 wgeo entry to retail format in place */
static int Apr08WgeoConvert(page *pg, entry *en, size_t *used, int lava_cave) {
  static const uint8_t lava_winding[6] = { 5, 2, 1, 4, 3, 0 };
  const apr08_wgeo_polygon *mpolys, *mpoly;
  const apr08_wgeo_vertex *mverts, *mvert, *mpoly_verts[3];
  wgeo_header *wh;
  wgeo_polygon *polys, *dpolys, *poly;
  wgeo_vertex *verts, *dverts, vert;
  wgeo_texinfo *info;
  size_t polys_size, verts_size;
  uint32_t z;
  uint32_t lava_infos[128] = {0};
  uint32_t uv_idx, block, flip, winding;
  uint16_t *table;
  int i, j, idx, res, count, prev_count, vert_idxes[3];

  /* validate source geometry and texture references */
  wh = (wgeo_header *)NSEntryItem(en, 0);
  if (!Apr08WgeoValidate(en)) 
    return 0;
  mpolys = (const apr08_wgeo_polygon*)NSEntryItem(en, 1);
  mverts = (const apr08_wgeo_vertex*)NSEntryItem(en, 2);
  /* if this is lava cave, mark textured polys */
  if (lava_cave) {
    for (i=0;i<(int)wh->poly_count;i++) {
      idx = mpolys[i].tinf_idx;
      info = wgeo_texinfo(wh, idx);
      if (info->type) /* textured? */ 
        lava_infos[idx/32] |= 1 << (idx & 31);
    }
  }
  /* allocate memory for converted polys and verts */
  polys = calloc(wh->poly_count, sizeof(*polys));
  verts = calloc(4096, sizeof(*verts));
  /* apr08 wgeo does not have indexed vertices
     so we need a table to track unique vertices */
  table = calloc(8192, sizeof(*table));
  if (!polys || !verts || !table) {
    res = 0;
    goto done;
  }
  count = 0;
  /* convert apr08 wgeo polygons */
  for (i=0;i<(int)wh->poly_count;i++) {
    mpoly = &mpolys[i];
    poly = &polys[i];
    info = wgeo_texinfo(wh, mpoly->tinf_idx);
    mpoly_verts[0] = &mverts[mpoly->a_idx];
    mpoly_verts[1] = &mverts[mpoly->b_idx];
    mpoly_verts[2] = &mverts[(mpoly->c_high << 8) | mpoly->c_low];
    for (j=0;j<3;j++) {
      mvert = mpoly_verts[j];
      memset(&vert, 0, sizeof(vert));
      /* apr08 polys are not gouraud shaded; 
         the flat color is in the texinfo */
      vert.r = info->r;
      vert.g = info->g;
      vert.b = info->b;
      /* apr08 vert coords are 1/8 of retail units */
      vert.x = mvert->x / 8;
      vert.y = mvert->y / 8;
      z = (uint16_t)(mvert->z / 8);
      /* retail packs the z coordinate into z8, z2, and z3 */
      vert.z8 = z;
      vert.z2 = (z >> 8) & 3;
      vert.z3 = (z >> 10) & 7;
      prev_count = count;
      idx = Apr08WgeoVertId(&vert, verts, table, &count);
      if (count > 4096) {
        res = 0;
        goto done;
      }
      if (count != prev_count)
        verts[idx] = vert;
      vert_idxes[j] = idx;
    }
    poly->a_idx = vert_idxes[0];
    poly->b_idx = vert_idxes[1];
    poly->c_idx = vert_idxes[2];
    poly->tinf_idx = mpoly->tinf_idx;
    poly->tpag_idx = mpoly->tpag_idx;
  }
  /* resize polygon and vertex arrays in the entry to fit the retail layout */
  polys_size = wh->poly_count * sizeof(wgeo_polygon);
  verts_size = count * sizeof(wgeo_vertex);
  if (!NSEntryItemResize(pg, en, 1, polys_size)
   || !NSEntryItemResize(pg, en, 2, verts_size)) {
    res = 0;
    goto done;
  }
  *used = pg->entry_offsets[pg->entry_count];
  /* copy polygons and vertices to the resized items */
  wh->vert_count = count;
  dpolys = (wgeo_polygon*)NSEntryItem(en, 1);
  dverts = (wgeo_vertex*)NSEntryItem(en, 2);
  memcpy(dpolys, polys, polys_size);
  memcpy(dverts, verts, verts_size);
  /* lava cave uvs have a different winding order;
     readjust to retail uv winding when converting lava cave */
  if (lava_cave) {
    for (i=0;i<4096;i++) {
      if (!(lava_infos[i/32]&(1<<(i&31))))
        continue;
      info = wgeo_texinfo(wh, i);
      uv_idx = info->uv_idx;
      block = uv_idx / 25;
      flip = (block/6);
      winding = lava_winding[block%6];
      uv_idx = ((flip*6)+winding)*25+(uv_idx%25);
      info->uv_idx = uv_idx;
    }
  }
  res = 1;
done:
  free(polys);
  free(verts);
  free(table);
  return res;
}

/* convert an apr08 zone entry to retail format in place */
static int Apr08ZoneConvert(page *pg, entry *en, size_t *used) {
  apr08_zone_header azh;
  apr08_zone_entity *aentity;
  zone_header *zh;
  zone_entity *entity;
  zone_rect *rect;
  zone_octree *octree;
  uint8_t *tmp;
  size_t length, new_length, old_length;
  int16_t x, y, z;
  int i, j, entities_idx;

  /* copy the apr08 zone header into local memory 
     so that we can overwrite it in place with the retail zone header */
  memcpy(&azh, NSEntryItem(en, 0), sizeof(azh));
  if (!Apr08ZoneValidate(en))
    return 0;
  /* resize the apr08 zone header item to fit the retail zone header */
  if (!NSEntryItemResize(pg, en, 0, sizeof(zone_header)))
    return 0;
  *used = pg->entry_offsets[pg->entry_count];
  /* copy from apr08 zone header to retail */
  zh = (zone_header*)NSEntryItem(en, 0);
  memset(zh, 0, sizeof(*zh));
  /* format matches up to the neighbors field */
  memcpy(zh, &azh, offsetof(zone_header, neighbors));
  /* retail has 8 neighbors, apr08 has 5 */
  memcpy(zh->neighbors, azh.neighbors, sizeof(azh.neighbors));
  /* copy remaining fields */
  zh->loadlist = azh.loadlist;
  zh->display_flags = azh.display_flags;
  zh->sky_color_fill_height = azh.sky_color_fill_height;
  zh->midi = EID_NONE;
  zh->object_colors = azh.object_colors;
  zh->player_colors = azh.player_colors;
  /* apr08 zone rect can omit octree depths; fill them in */
  rect = (zone_rect*)NSEntryItem(en, 1);
  octree = &rect->octree; 
  //if (!octree->max_depth_x) octree->max_depth_x = 1;
  if (!octree->max_depth_y) octree->max_depth_y = octree->max_depth_x;
  if (!octree->max_depth_z) octree->max_depth_z = octree->max_depth_y;
  /* apr08 zone entities store path deltas instead of absolute positions
     convert them to absolute positions */
  tmp = malloc(PAGE_SIZE);
  if (!tmp) 
    return 0;
  entities_idx = azh.paths_idx + azh.path_count;
  for (i=entities_idx;i<en->item_count;i++) {
    /* copy current entity to temp memory */
    old_length = NSEntryItemSize(en, i);
    memcpy(tmp, NSEntryItem(en, i), old_length);
    aentity = (apr08_zone_entity*)tmp;
    /* resize current entity to fit the retail format */
    length = aentity->path_length;
    new_length = offsetof(zone_entity, path_points) + length * sizeof(zone_entity_path_point);
    new_length = (new_length + 3) & ~(size_t)3;
    if (!NSEntryItemResize(pg, en, i, new_length))
      goto invalid;
    *used = pg->entry_offsets[pg->entry_count];
    entity = (zone_entity*)NSEntryItem(en, i);
    memset(entity, 0, new_length);
    /* copy fields from the apr08 entity to the retail entity;
       structs are identical up to init_flags_a */
    memcpy(entity, aentity, offsetof(zone_entity, init_flags_a));
    /* copy remaining fields */
    entity->id += 5; /* ids are offset by 5 */
    entity->init_flags_a = aentity->init_flags_a;
    entity->init_flags_b = aentity->init_flags_b;
    entity->init_flags_c = aentity->init_flags_c;
    entity->type = aentity->type;
    entity->subtype = aentity->subtype;
    /* convert path deltas to absolute positions;
       apr08 initial position is 4 times larger in scale
       than a retail absolute position */
    x = entity->path_points[0].x = aentity->loc.x / 4;
    y = entity->path_points[0].y = aentity->loc.y / 4;
    z = entity->path_points[0].z = aentity->loc.z / 4;
    for (j=1;j<(int)length;j++) {
      /* apr08 deltas are 2 times smaller in scale
         than retail absolute positions */
      x += aentity->deltas[j-1].x * 2;
      y += aentity->deltas[j-1].y * 2;
      z += aentity->deltas[j-1].z * 2;
      entity->path_points[j].x = x;
      entity->path_points[j].y = y;
      entity->path_points[j].z = z;
    }
  }
  free(tmp);
  return 1;
invalid:
  free(tmp);
  return 0;
}

static int Apr08GoolAnimRefValidate(entry *en, uint32_t ins, size_t texinfos_size) {
  eid_t eid;
  const char *eid_str;
  int idx, texinfo_idx;
  
  idx = (ins >> 8) & 0xFF;
  if (idx >= (int)(NSEntryItemSize(en, 2)/sizeof(eid_t)))
    return 0;
  eid = ((eid_t*)NSEntryItem(en, 2))[idx];
  eid_str = NSEIDToString(eid);
  if (eid_str[4] == 'T') {
    texinfo_idx = ins & 0x7F;
    if (texinfo_idx >= (int)(texinfos_size / sizeof(texinfo2)))
      return 0;
  }
  return 1;
}

#define G_OPCODE(ins) (ins >> 24)

static int Apr08DirectAnimRefValidate(entry *en, uint32_t ins) {
  eid_t *regs;
  uint32_t src, dst;

  /* ensure that the instruction is a direct write */
  if (G_OPCODE(ins) != 0x14)
    return 0;
  /* get the source and destination operands */
  src = (ins >> 12) & 0xFFF;
  dst = ins & 0xFFF;
  /* ensure that the direct write is to the 'anim_seq' field */
  if (src >= 0x400
   || (dst != 0xE2A && (dst & 0xE3F) != 0xC2A))
    return 0;
  /* check that the source index, as an index into the item 2, does
     not exceed the size of that item */
  if (src >= NSEntryItemSize(en, 2) / sizeof(eid_t))
    return -1;
  /* ensure that the referenced value is a valid EID */
  regs = (eid_t*)NSEntryItem(en, 2);
  if (!(regs[src] & 1) || regs[src] == EID_NONE)
    return 0;
  return 1;
}

/* convert an apr08 GOOL code item to retail format in place */
static int Apr08GoolCodeConvert(nsd *nsd, uint8_t *code, size_t size) {
  uint32_t *pc, ins, opcode, op_type, argc;
  int32_t offset;
  int i;

  pc = (uint32_t *)code;
  for (i=0;i<(int)(size/sizeof(uint32_t));i++) {
    ins = pc[i];
    opcode = G_OPCODE(ins);
    /* some apr08 levels use an earlier globals layout;
       adjust instruction indices accordingly */
    if ((nsd_ldat(nsd))->lid == LID_0B) {
      if (opcode == 0x1F || opcode == 0x20) {
        if ((ins & 0xFF) >= 0x17)
          pc[i] = (ins & ~0xFF) | ((ins & 0xFF)+1);
      }
    }
    /* skip non-control-flow instructions */
    if (opcode != 0x82) 
      continue;
    /* skip non-branch control flow */
    op_type = (ins >> 22) & 3;
    if (op_type != 0)
      continue;
    /* apr08 branch instruction uses 5 bits for argc
       rather than 4 like in retail; 
       this leaves only 9 bits for the branch offset
       rather than 10 like in retail */
    argc = (ins >> 9) & 0x1F;
    offset = (int32_t)((ins & 0x1FF) << 23) >> 23;
    /* re-encode the branch instruction for retail format */
    ins = (ins & ~0x3FFF) | (argc << 10) | ((uint32_t)offset & 0x3FF);
    pc[i] = ins;
  }
  return 1;
}

/* convert an apr08 GOOL entry to retail format;
   entry relocation or NSF extension will be performed
   if in place conversion is not possible */
static int Apr08GoolConvert(nsd *nsd, uint8_t **nsf, 
                            page **pg, entry **en) {
  struct {
    eid_t eid;
    uint16_t offset;
    int flags;
    uint32_t operand;
  } anim_refs[256] = {0};
  gool_vertex_anim *anim;
  texinfo2 *texinfos;
  eid_t eid;
  uint32_t *code, ins, opcode;
  uint8_t *anims, *dst, *skip;
  size_t size, anim_size, anims_size, texinfos_size, refs_size;
  const char *eid_str;
  void *item;
  int i, j, res, count, src_idx, extra_refs;

  /* do a first pass to convert the code item (item 1) */
  code = (uint32_t*)NSEntryItem(*en, 1);
  size = NSEntryItemSize(*en, 1);
  res = Apr08GoolCodeConvert(nsd, (uint8_t*)code, size);
  if (!res)
    return 0;
  /* copy the texinfos from item 6 of the apr08 gool entry */
  if ((*en)->item_count > 5) {
    texinfos_size = NSEntryItemSize(*en, 5);
    texinfos = (texinfo2*)malloc(texinfos_size);
  }
  else {
    texinfos_size = 0;
    texinfos = 0;
  }
  if (texinfos_size)
    memcpy((uint8_t*)texinfos, NSEntryItem(*en, 5), texinfos_size);
  /* compute size for corresponding retail item 6 */
  anims_size = 0;
  count = 0;
  skip = (uint8_t*)calloc(size / sizeof(uint32_t) + 1, 1);
  /* apr08 gool entry item 6 is not an array of gool_anim type structures
     like it is in the retail format;
     consequently, vertex animations are referenced directly by their SVTX
     EIDs and sprite animations by their TPAG EIDs; 
     apr08 item 6 is instead an array of texinfo2 structures that are shared 
     by all sprite animations;
     in apr08 gool code, operands of instruction types 0x83 and 0x14 encode 
     animation EIDs as ireg references (denoting the index of a 32 bit ireg 
     in the object's global items[2] array with the actual EID);
     the idea is to construct a new retail anims item with unique gool_anims
     corresponding to each encountered animation EID, and then patch these 
     instructions to reference the new gool_anims, as they do in retail code */
  for (i=0;i<(int)(size/sizeof(uint32_t));i++) {
    ins = code[i];
    opcode = G_OPCODE(ins);
    if (opcode == 0x83) {
      /* apr08 changeanim instructions (0x83) have the format
         ooooooooffwwwwwwrrrrrrrriiiiiiii
         whereas retail has
         ooooooooffwwwwwwaaaaaaaaaiiiiiii
         'r' denotes the index of a 32 bit ireg with the animation EID
         whereas 'a' denotes an offset into the anims item locating the
         gool_anim that would have corresponded to that EID */
      if (ins & 0x80) {
        res = 0;
        goto done;
      }
      src_idx = (ins >> 8) & 0xFF;
      if (!Apr08GoolAnimRefValidate(*en, ins, texinfos_size)) {
        skip[i] = 1;
        continue;
      }
    }
    else if (opcode == 0x14) {
      src_idx = (ins >> 12) & 0xFFF;
      /* instruction type 0x14 encodes the same type of reference */
      res = Apr08DirectAnimRefValidate(*en, ins);
      if (res <= 0) {
        if (res == -1) skip[i] = 1;
        continue;
      }
    }
    else
      continue;
    /* get the referenced EID from the item 2 */
    eid = ((eid_t*)NSEntryItem(*en, 2))[src_idx];
    /* handle unique references */
    for (j=0;j<count;j++) {
      if (anim_refs[j].eid == eid)
        break;
    }
    if (j == count) { /* EID not encountered yet? */
      if (anims_size / sizeof(uint32_t) > 511) {
        skip[i] = 1;
        continue;
      }
      /* record this reference and the offset of a reserved area 
         in the new anims item */
      anim_refs[count].eid = eid;
      anim_refs[count].offset = anims_size / sizeof(uint32_t);
      count++;
      /* advance past the reserved area for the gool_anim */
      eid_str = NSEIDToString(eid);
      if (eid_str[4] != 'T')
        anims_size += sizeof(gool_vertex_anim);
      else
        anims_size += sizeof(gool_sprite_anim) + texinfos_size;
    }
    if (opcode != 0x83)
      anim_refs[j].flags |= 1;
  }
  /* stop if no animation references were found */
  if (!count) {
    res = 1;
    goto done;
  }
  refs_size = NSEntryItemSize(*en, 2);
  extra_refs = 0;
  for (j=0;j<count;j++) {
    if (!anim_refs[j].flags)
      continue;
    /* we can encode the offset as a constant-valued operand 
       if it fits in 8 bits */
    if (anim_refs[j].offset <= 255)
      anim_refs[j].operand = 0x800 | anim_refs[j].offset;
    /* otherwise, we need to allocate space in the item 2 
       to hold the offset value and encode a reference to it */
    else
      anim_refs[j].operand = (refs_size / sizeof(uint32_t)) + extra_refs++;
  }
  if (extra_refs) {
    /* resize the item 2 to accommodate the extra references */
    res = NSResizeItem(nsd, nsf, pg, en, 2,
                       refs_size + extra_refs * sizeof(uint32_t), &item);
    if (!res)
      goto done;
    /* populate the extra references with the actual offset values;
       these need to be stored shifted left by 8 bits */
    for (j=0;j<count;j++) {
      if (anim_refs[j].flags && anim_refs[j].offset > 255)
        ((uint32_t*)item)[anim_refs[j].operand] = 
          (uint32_t)anim_refs[j].offset << 8;
    }
  }
  /* append a 6th item just in case apr08 does not have it */
  if ((*en)->item_count == 5) {
    res = NSAppendItem(nsd, nsf, pg, en, 0, 0);
    if (!res)
      goto done;
  }
  /* now resize the 6'th item */
  res = NSResizeItem(nsd, nsf, pg, en, 5, anims_size, &item);
  if (!res)
    goto done;
  anims = item;
  /* reiterate the code item */
  count = 0;
  code = (uint32_t*)NSEntryItem(*en, 1);
  size = NSEntryItemSize(*en, 1);
  dst = anims;
  for (i=0;i<(int)(size/sizeof(uint32_t));i++) {
    ins = code[i];
    opcode = G_OPCODE(ins);
    if (skip[i]) {
      /* still do the replacement; 
         the instruction needs to reference the first animation */
      if (opcode == 0x83)
        code[i] = ins & ~0xFF80;
      else
        code[i] = 0x27000000 | (0x800 << 12) | (ins & 0xFFF);
      continue;
    }
    if (opcode == 0x83)
      src_idx = (ins >> 8) & 0xFF;
    else if (opcode == 0x14) {
      /* re-retrieve the item 2 value index */
      src_idx = (ins >> 12) & 0xFFF;
      res = Apr08DirectAnimRefValidate(*en, ins);
      if (res <= 0)
        continue;
    }
    else
      continue;
    eid = ((eid_t*)NSEntryItem(*en, 2))[src_idx];
    for (j=0;j<count;j++) {
      if (anim_refs[j].eid == eid)
        break;
    }
    if (j == count) {
      anim = (gool_vertex_anim*)dst;
      eid_str = NSEIDToString(eid);
      if (eid_str[4] != 'T') {
        anim->type = GOOL_ANIM_TYPE_VTX;
        anim->eid = eid;
        anim_size = sizeof(gool_vertex_anim);
      }
      else {
        anim->type = GOOL_ANIM_TYPE_SPRITE;
        anim->eid = eid;
        memcpy((uint8_t*)anim + sizeof(gool_sprite_anim), texinfos, texinfos_size);
        anim_size = sizeof(gool_sprite_anim) + texinfos_size;
      }
      count++;
      dst += anim_size;
    }
    /* now update either instruction type accordingly 
       to reference the offset */
    if (opcode == 0x83) {
      /* ooooooooffwwwwwwaaaaaaaaaiiiiiii */
      /* retail expects the offset into the anims item for the 'a' field */
      code[i] = (ins & ~0xFF80) | (anim_refs[j].offset << 7);
    }
    else if (opcode == 0x14) {
      /* apr08 gool code uses instruction 0x14 to change animation 
         by directly writing the input animation EID to anim_seq field;
         but retail requires that anim_seq be a pointer to the gool_anim;
         the appropriate replacement is thus instruction 0x27, which directly
         writes to anim_seq a pointer to the gool_anim at the offset into
         the anims item specified by its input operand */
      code[i] = 0x27000000 | ((uint32_t)anim_refs[j].operand << 12) | (ins & 0xFFF);
    }  
  }
  res = 1;
done:
  free(skip);
  free(texinfos);
  return res;
}

/**
 * Locate the LDAT entry item for an apr08 format NSD within its
 * corresponding NSF data. 
 * 
 * @note Retail stores this directly in the NSD,
 * whereas apr08 stores it as an entry item in the NSF data.
 * 
 * @param apr_nsd Pointer to the apr08 NSD data.
 * @param nsd_size Size of the apr08 NSD data.
 * @param nsf Pointer to the NSF data.
 * @param nsf_size Size of the NSF data.
 * @param lid The level ID.
 * @param apr_ldat Output pointer to the located apr08 LDAT entry.
 * @param ldat_eid Output pointer to the EID of the LDAT entry.
 *
 * @return 0 on failure, 1 on success.
 */
int Apr08NSDLdat(const apr08_nsd *apr_nsd, size_t nsd_size,
                 const uint8_t *nsf, size_t nsf_size,
                 uint32_t lid, apr08_nsd_ldat **apr_ldat, 
                 eid_t *ldat_eid) {
  apr08_nsd_ldat *aldat;
  const nsd_pte *pte;
  const page *pg;
  entry *en;
  int i, j;

  if (!nsf || !Apr08NSDCheck((const uint8_t*)apr_nsd, nsd_size)
   || apr_nsd->page_count > (int)(nsf_size / PAGE_SIZE))
    return 0;
  /* locate the LDAT, stored as an entry in apr08 nsf page data */
  aldat = 0;
  for (i=0;i<(int)apr_nsd->page_table_size;i++) {
    pte = &apr_nsd->page_table[i];
    if (NSEIDType((nsd_pte*)pte) != 6)
      continue;
    if ((int)(pte->pgid>>1) >= (int)apr_nsd->page_count)
      return 0;
    /* get the page corresponding to the entry page id */
    pg = (const page *)(nsf + (size_t)(pte->pgid >> 1) * PAGE_SIZE);
    if (!NSPageValidate(pg) || pg->pgid != pte->pgid)
      return 0;
    if (pg->type == 1)
      return 0;
    for (j=0;j<(int)pg->entry_count;j++) {
      en = NSPageEntry(pg, j);
      if (!NSEntryValidate(en))
        return 0;
      /* loop until we find the matching entry */
      if (en->eid != pte->eid) 
        continue;
      if (en->type != 6)
        return 0;
      aldat = (apr08_nsd_ldat*)NSEntryItem(en, 0);
      if (!NSLdatValidate((nsd_ldat*)aldat, lid))
        return 0;
      if (apr_ldat)
        *apr_ldat = aldat;
      if (ldat_eid)
        *ldat_eid = en->eid;
      return 1;
    }
  }
  return 0;
}

/**
 * Convert an apr08 NSD to retail format in place.
 * Uses the LDAT entry located in the NSF data.
 * 
 * @param nsd Pointer to the apr08 NSD data (pointer).
 * @param nsd_size Size of the apr08 NSD data.
 * @param nsf Pointer to the NSF data.
 * @param nsf_size Size of the NSF data.
 * @param lid The level ID.
 * 
 * @return 0 on failure, 1 on success.
 */
int Apr08NSDConvert(uint8_t **nsd, size_t nsd_size,
                    const uint8_t *nsf, size_t nsf_size,
                    lid_t lid) {
  const apr08_nsd *apr_nsd;
  apr08_nsd_ldat *apr_ldat;
  struct _nsd *conv;
  nsd_ldat *ldat;
  size_t size, i;
  eid_t ldat_eid;
  int res;
  
  if (!nsd || !*nsd)
    return 0;
  apr_nsd = (const apr08_nsd*)*nsd;
  res = Apr08NSDLdat(apr_nsd, nsd_size, nsf, nsf_size, lid, 
    &apr_ldat, &ldat_eid);
  if (!res) 
    return res;
  /* allocate memory for the converted nsd structure */
  size = sizeof(struct _nsd) + apr_nsd->page_table_size * sizeof(nsd_pte) 
    + sizeof(nsd_ldat);
  conv = calloc(1, size);
  if (!conv) 
    return 0;
  /* identical up to ldat_eid in retail */
  memcpy(conv, apr_nsd, offsetof(struct _nsd, ldat_eid));
  /* copy the page table and ldat eid;
     other fields of the retail are handled separately */
  conv->ldat_eid = ldat_eid;
  for (i=0;i<apr_nsd->page_table_size;i++)
    conv->page_table[i] = apr_nsd->page_table[i];
  /* ldats are identical between apr08 and retail
     with the exception of trailing loading screen image data */
  ldat = nsd_ldat(conv);
  memcpy(ldat, apr_ldat, sizeof(*apr_ldat));
  free(*nsd);
  *nsd = (uint8_t*)conv;
  return 1;
}

/**
 * Convert an apr08 NSD/NSF to retail format in place.
 *
 * @param nsd Pointer to the apr08 NSD data (pointer).
 * @param nsd_size Size of the apr08 NSD data.
 * @param nsf Pointer to the NSF data (pointer).
 * @param nsf_size Size of the NSF data.
 * @param lid The level ID.
 *
 * @return 0 on failure, 1 on success.
 */
int Apr08NSConvert(uint8_t **nsd, size_t nsd_size, 
                   uint8_t **nsf, size_t nsf_size,
                   lid_t lid) {
  struct _nsd *conv;
  wgeo_header *wh;
  wgeo_texinfo *info;
  page *pg, *pages;
  entry *en;
  eid_t *moved;
  size_t size, used, polys_size;
  int i, j, k, res, page_count, moved_count, lava_cave;

  if (!nsf || !*nsf)
    return 0;
  res = Apr08NSDConvert(nsd, nsd_size, *nsf, nsf_size, lid);
  if (!res)
    return res;
  conv = (struct _nsd*)*nsd;
  moved = malloc(conv->page_table_size * sizeof(eid_t));
  if (!moved)
    return 0;
  moved_count = 0;
  page_count = conv->page_count;
  for (i=0;i<page_count;i++) {
    pages = (page*)(*nsf);
    pg = &pages[i];
    /* skip texture pages */
    if (pg->type == 1)
      continue;
    if (pg->type == 2) {
      pg->type = 0;
      continue;
    }
    /* validate the page */
    if (!NSPageValidate(pg) || (int)pg->pgid != ((i<<1)|1))
      goto invalid;
    used = pg->entry_offsets[pg->entry_count];
    /* convert the asset types that differ from their retail counterparts */
    for (j=0;j<(int)pg->entry_count;j++) {
      en = NSPageEntry(pg, j);
      if (en->magic != MAGIC_ENTRY)
        goto invalid;
      /* only prototype WGEO, ZDAT, and GOOL entries differ from retail */
      if (en->type != 3 && en->type != 7 && en->type != 11)
        continue;
      /* convert the entry if necessary */
      res = 1;
      if (en->type == 3) {
        wh = (wgeo_header*)NSEntryItem(en, 0);
        size = NSEntryItemSize(en, 0);
        polys_size = NSEntryItemSize(en, 1);
        if (en->item_count == 3 
         && polys_size == (wh->poly_count * sizeof(apr08_wgeo_polygon))) {
          lava_cave = (nsd_ldat(conv))->lid == LID_LAVACAVE;
          res = Apr08WgeoConvert(pg, en, &used, lava_cave);
        }
        if (size >= sizeof(*wh) + sizeof(*wh->texinfos)
         && wh->texinfo_count == 1 && wh->tpag_count == 0) {
          info = wgeo_texinfo(wh, 0);
          if (info->r == 0xFF && info->g == 0xFF && info->b == 0xFF)
            info->r = info->g = info->b = 0x7F;
        }
      }
      else if (en->type == 7) {
        size = NSEntryItemSize(en, 0);
        /* prototype NSD/NSF mixes apr08 and retail type zone headers
           so handle both kinds */
        if (size == sizeof(apr08_zone_header))
          res = Apr08ZoneConvert(pg, en, &used);
        else if (size == sizeof(zone_header)) {
          zone_header *zh = (zone_header*)NSEntryItem(en, 0);
          zh->midi = EID_NONE;
        }
        else
          res = 0;
      }
      else if (en->type == 11) {
        /* if the entry was previously moved to this page
           by Apr08GoolConvert, then do not attempt to convert it again */
        for (k=0;k<moved_count;k++)
          if (moved[k] == en->eid) break;
        if (k < moved_count)
          continue;
        /* convert GOOL code and anims to retail format */
        res = Apr08GoolConvert(conv, nsf, &pg, &en);
        if (!res)
          goto done;
        /* Apr08GoolConvert may have needed to move the entry to another page;
           if the page now differs from the i'th page, then the entry has moved;
           when the entry has moved, track it and reprocess the j'th entry */
        pages = (page*)*nsf;
        if (pg != &pages[i]) {
          moved[moved_count++] = en->eid;
          pg = &pages[i];
          j--;
          continue;
        }
      }
      if (!res)
        goto done;
    }
  }
  res = 1;
  goto done;
invalid:
  res = 0;
done:
  free(moved);
  return res;
}
