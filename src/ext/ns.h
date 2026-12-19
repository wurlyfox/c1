#ifndef _EXT_NS_H_
#define _EXT_NS_H_

#include "common.h"
#include "../ns.h"
#include "formats/gool.h"

#define ITEM_SIZE_MAX \
  (PAGE_SIZE - sizeof(uint32_t)*4 - offsetof(page, entry_offsets) - ENTRY_HEADER_SIZE)

typedef struct {
  lid_t lid;
  const char *name;
  int variant;
} ns_ldat_meta;

extern const ns_ldat_meta level_metas[][2];
extern const int level_metas_count;

#define NSPageEntry(pg, i) ((entry *)((uint8_t *)(pg) + (pg)->entry_offsets[i]))
#define NSEntryItem(en, i) ((uint8_t *)(en) + (en)->item_offsets[i])
#define NSPageUsed(pg) ((pg)->entry_offsets[(pg)->entry_count])
#define NSEntryUsed(en) ((en)->item_offsets[(en)->item_count])

int NSPageValidate(const page *pg);
int NSPageLayoutValidate(const page *pg);
int NSPageUsedValidate(const page *pg);
int NSEntryIndexValidate(const page *pg, int idx);
int NSEntryValidate(const entry *en);
int NSEntryUsedValidate(const entry *en, size_t size);
int NSEntryLayoutValidate(const page *pg, const entry *en, size_t size);
int NSEntryItemIdxValidate(page *pg, entry *en, int idx, int inserting);
int NSPathValidate(nsd *nsd, uint8_t *nsf, page *pg, entry *en, int item_idx);

int NSPageHasSpace(const page *pg, size_t size);
int NSPageEntryIndex(page *pg, entry *en);
int NSPageEntryInsert(page *pg, int idx, size_t size, entry **en);
int NSPageEntryAppend(page *pg, size_t size, entry **en);
int NSPageEntryRemove(page *pg, int idx);
int NSPageEntryResize(page *pg, int idx, size_t size);
int NSEntryItemInsert(page *pg, entry *en, int idx, size_t size, uint8_t **item);
int NSEntryItemAppend(page *pg, entry *en, size_t size, uint8_t **item);
int NSEntryItemRemove(page *pg, entry *en, int idx);
int NSEntryItemResize(page *pg, entry *en, int idx, size_t size);

int NSAppendPage(nsd *nsd, uint8_t **nsf, page **pg);
int NSEntryMove(nsd *nsd, uint8_t *nsf, page *src, page *dst, entry **en);
int NSEntryRelocate(nsd *nsd, uint8_t **nsf, page **pg, entry **en, size_t size);

int NSAppendItem(nsd *nsd, uint8_t **nsf, page **pg, entry **en, size_t size, void **item);
int NSResizeItem(nsd *nsd, uint8_t **nsf, page **pg, entry **en, int item_idx, size_t size, void **item);

int NSFilesExist(lid_t lid, int variant);
#ifdef CFLAGS_PROTO_APR08
int NSFilesMatch(lid_t lid, int v1, int v2);
#endif
int NSReadFontAssets(lid_t lid, eid_t gool_eid, eid_t font_eid,
                     gool_font *font, tpage *font_page);

#endif /* _EXT_NS_H_ */
