#include "ext/ns.h"

#include <errno.h>

static int fcmp(const char *file1, const char *file2) {
  FILE *f1, *f2;
  char buf1[4096], buf2[4096];
  int n1, n2, eq, err;

  f1 = fopen(file1, "rb");
  if (!f1)
    return -1;
  f2 = fopen(file2, "rb");
  if (!f2) {
    err = errno;
    fclose(f1);
    errno = err;
    return -1;
  }
  eq = 1;
  errno = 0;
  do {
    n1 = fread(buf1, 1, sizeof(buf1), f1);
    n2 = fread(buf2, 1, sizeof(buf2), f2);
    if (n1 != n2 || memcmp(buf1, buf2, n1)) {
      eq = 0;
      break;
    }
  } while (n1 == sizeof(buf1));
  err = 0;
  if (ferror(f1) || ferror(f2)) {
    eq = -1;
    err = errno ? errno : EIO;
  }
  fclose(f1);
  fclose(f2);
  if (eq < 0)
    errno = err;
  return eq;
}

#define LEVEL_META(id, label) { { id, label, NS_VARIANT_RETAIL }, { id, label, NS_VARIANT_APR08 } }

const ns_ldat_meta level_metas[][2] = {
  LEVEL_META(LID_TEST, "Test"),
  LEVEL_META(LID_LAVACAVE, "Lava Cave"),
  LEVEL_META(LID_CORTEXPOWER, "Cortex Power"),
  LEVEL_META(LID_CAVE, "Acid Rain"),
  LEVEL_META(LID_GENERATORROOM, "Generator Room"),
  LEVEL_META(LID_HEAVYMACHINERY, "Heavy Machinery"),
  LEVEL_META(LID_TOXICWASTE, "Toxic Waste"),
  LEVEL_META(LID_PINSTRIPE, "Pinstripe Potoroo"),
  LEVEL_META(LID_NSANITYBEACH, "N. Sanity Beach"),
  LEVEL_META(LID_PAPUPAPU, "Papu Papu"),
  LEVEL_META(LID_0B, "Astound The Skunk"),
  LEVEL_META(LID_JUNGLEROLLERS, "Jungle Rollers"),
  LEVEL_META(LID_0D, "Flowing Waters"),
  LEVEL_META(LID_BOULDERS, "Boulders"),
  LEVEL_META(LID_UPSTREAM, "Upstream"),
  LEVEL_META(LID_10, "Donkey Kong"),
  LEVEL_META(LID_HOGWILD, "Hog Wild"),
  LEVEL_META(LID_THEGREATGATE, "The Great Gate"),
  LEVEL_META(LID_BOULDERDASH, "Boulder Dash"),
  LEVEL_META(LID_ROADTONOWHERE, "Road to Nowhere"),
  LEVEL_META(LID_ROLLINGSTONES, "Rolling Stones"),
  LEVEL_META(LID_THEHIGHROAD, "The High Road"),
  LEVEL_META(LID_RIPPERROO, "Ripper Roo"),
  LEVEL_META(LID_UPTHECREEK, "Up the Creek"),
  LEVEL_META(LID_TITLE, "Title and Map"),
  LEVEL_META(LID_NATIVEFORTRESS, "Native Fortress"),
  LEVEL_META(LID_DRNBRIO, "Dr. N. Brio"),
  LEVEL_META(LID_TEMPLERUINS, "Temple Ruins"),
  LEVEL_META(LID_JAWSOFDARKNESS, "Jaws of Darkness"),
  LEVEL_META(LID_WHOLEHOG, "Whole Hog"),
  LEVEL_META(LID_DRNEOCORTEX, "Dr. Neo Cortex"),
  LEVEL_META(LID_THELOSTCITY, "The Lost City"),
  LEVEL_META(LID_KOALAKONG, "Koala Kong"),
  LEVEL_META(LID_STORMYASCENT, "Stormy Ascent"),
  LEVEL_META(LID_SUNSETVISTA, "Sunset Vista"),
  LEVEL_META(LID_BONUSTAWNA1, "Tawna Bonus 1"),
  LEVEL_META(LID_BONUSBRIO, "Brio Bonus"),
  LEVEL_META(LID_BONUS, "Bonus"),
  LEVEL_META(LID_LIGHTSOUT, "Lights Out"),
  LEVEL_META(LID_THELAB, "The Lab"),
  LEVEL_META(LID_FUMBLINGINTHEDARK, "Fumbling in the Dark"),
  LEVEL_META(LID_THEGREATHALL, "The Great Hall"),
  LEVEL_META(LID_LEVELEND, "Level Complete"),
  LEVEL_META(LID_SLIPPERYCLIMB, "Slippery Climb"),
  LEVEL_META(LID_BONUSTAWNA2, "Tawna Bonus 2"),
  LEVEL_META(LID_BONUSCORTEX, "Cortex Bonus"),
  LEVEL_META(LID_CASTLEMACHINERY, "Castle Machinery"),
  LEVEL_META(LID_INTRO, "Intro"),
  LEVEL_META(LID_GAMEWIN, "Game Ending")
};

const int level_metas_count = (int)(sizeof(level_metas) / sizeof(level_metas[0]));

/**
 * Validate a page's magic number and entry count.
 * 
 * @param pg The page to validate.
 * 
 * @return 1 if the page is valid, 0 otherwise.
 */
int NSPageValidate(const page *pg) {
  if (!pg) { return 0; }
  if (pg->magic != MAGIC_PAGE) { return 0; }
  if (pg->entry_count > PAGE_ENTRIES_MAX) { return 0; }
  return 1;
}

/**
 * Validate a page's layout:
 * 
 * - The page has a valid magic and entry count.
 * 
 * - The page contains entries (type == 0).
 * 
 * - The entry offsets are in ascending order and properly aligned
 *   and do not exceed the page size.
 *
 * @param pg The page to validate.
 * 
 * @return 1 if the page layout is valid, 0 otherwise.
 */
int NSPageLayoutValidate(const page *pg) {
  size_t i, offset;

  if (!NSPageValidate(pg)) { return 0; }
  if (pg->type != 0) { return 0; }
  // offset of the first entry
  offset = offsetof(page, entry_offsets) + (pg->entry_count + 1) * sizeof(uint32_t);
  // if any offset is out of order, exceeds the size of a page,
  // or is not aligned to a multiple of 4, return 0
  for (i=0;i<=pg->entry_count;i++) {
    if (pg->entry_offsets[i] < offset
     || pg->entry_offsets[i] > PAGE_SIZE
     || pg->entry_offsets[i] % _Alignof(entry))
      return 0;
    offset = pg->entry_offsets[i];
  }
  return 1;
}

/**
 * Validate that the space used by a page is at least
 * the size of the page header and entry offsets array
 * and does not exceed the page size.
 * 
 * @todo: This is just the last iteration of NSPageLayoutValidate.
 *
 * @param pg The page to validate.
 * 
 * @return 1 if the used space is valid, 0 otherwise.
 */
int NSPageUsedValidate(const page *pg) {
  size_t used;
  int count;

  count = pg->entry_count;
  used = NSPageUsed(pg);
  return used >= offsetof(page, entry_offsets) + (count + 1) * sizeof(uint32_t)
      && used <= PAGE_SIZE;
}

/**
 * Validate that the given index
 * is a valid entry index within a page.
 * 
 * @param pg The page to validate against.
 * @param idx The entry index to validate.
 * 
 * @return 0 if the index is invalid or the page layout is invalid, 1 otherwise.
 */
int NSEntryIndexValidate(const page *pg, int idx) {
  if (!NSPageLayoutValidate(pg)) { return 0; }
  if (idx < 0 || (size_t)idx >= pg->entry_count) { return 0; }
  return 1;
}

/**
 * Check if a page has enough space for an additional entry of the given size
 * along with the space needed for the entry offset.
 *
 * @param pg The page to check.
 * @param size The size of the new entry.
 * 
 * @return 1 if there is enough space, 0 otherwise.
 */
int NSPageHasSpace(const page *pg, size_t size) {
  size_t used;

  if (!NSPageValidate(pg) || !NSPageUsedValidate(pg))
    return 0;
  used = NSPageUsed(pg);
  return size <= PAGE_SIZE - used
      && sizeof(uint32_t) <= PAGE_SIZE - used - size;
}

/** 
 * Get the size of an entry within a page.
 *
 * @param pg The page containing the entry.
 * @param idx The index of the entry.
 * 
 * @return The size of the entry, or 0 if the index is invalid.
 */
size_t NSPageEntrySize(page *pg, int idx) {
  if (idx < 0 || (size_t)idx >= pg->entry_count)
    return 0;
  return pg->entry_offsets[idx+1] - pg->entry_offsets[idx];
}

/**
 * Check if an entry of a given size can be inserted at a
 * given index within a page.
 * 
 * @param pg The page to check.
 * @param idx The index at which the entry would be inserted.
 * @param size The size of the new entry.
 * 
 * @return 0 if:
 * 
 *   - The page layout is invalid
 * 
 *   - Inserting the entry would exceed the max allowed number
 *     of entries in the page
 *   
 *   - The index is out of bounds for the current number of entries
 *   
 *   - The size is not properly aligned
 *   
 *   - There is not enough space in the page for the new entry
 * 
 * ...and 1 otherwise.
 */
static int NSPageEntryInsertValidate(const page *pg, int idx, size_t size) {
  if (!NSPageLayoutValidate(pg)
      || pg->entry_count >= PAGE_ENTRIES_MAX
      || idx < 0 || (size_t)idx > pg->entry_count
      || size % _Alignof(entry))
    return 0;
  return NSPageHasSpace(pg, size);
}

/**
 * Check if an entry at a given index can be removed from a page.
 *
 * @param pg The page to check.
 * @param idx The index of the entry to remove.
 * 
 * @return 0 if:
 *
 *   - The page layout is invalid
 *
 *   - The index is out of bounds for the current number of entries
 *
 * ...and 1 otherwise.
 */
static int NSPageEntryRemoveValidate(const page *pg, int idx) {
  if (!NSEntryIndexValidate(pg, idx))
    return 0;
  return 1;
}

/**
 * Check if an entry at a given index in a page can be resized 
 * to a given size.
 *
 * @param pg The page to check.
 * @param idx The index of the entry to resize.
 * @param size The new size of the entry.
 * 
 * @return 0 if:
 *
 *   - The page layout is invalid
 *
 *   - The index is out of bounds for the current number of entries
 *
 *   - The size is not properly aligned
 *
 *   - There is not enough space in the page for the resized entry
 *
 * ...and 1 otherwise.
 */
static int NSPageEntryResizeValidate(const page *pg, int idx, size_t size) {
  size_t used, old_size;

  if (!NSEntryIndexValidate(pg, idx))
    return 0;
  if (size % _Alignof(entry))
    return 0;
  old_size = NSPageEntrySize((page*)pg, idx);
  used = NSPageUsed(pg);
  /* if this is an increase in size, check if there is enough space */
  if (size > old_size && size - old_size > PAGE_SIZE - used)
    return 0; /* not enough space for the resized entry */
  return 1;
}

/**
 * Get the index of an entry within a page.
 * 
 * @param pg The page to search.
 * @param en The entry to find.
 * 
 * @return The index of the entry in the page,
 *   or -1 if:
 * 
 *   - The entry is not found
 * 
 *   - The page layout is invalid
 */
int NSPageEntryIndex(page *pg, entry *en) {
  int i;

  if (!NSPageLayoutValidate(pg))
    return -1;
  for (i=0;i<(int)pg->entry_count;i++)
    if (NSPageEntry(pg, i) == en)
      return i;
  return -1;
}

/**
 * Validate that an entry has a valid magic and item count.
 *
 * @param en The entry to validate.
 * 
 * @return 0 if:
 *
 *   - The entry is NULL
 *
 *   - The entry magic is invalid
 *
 *   - The item count is out of bounds
 *
 * ...and 1 otherwise.
 */
int NSEntryValidate(const entry *en) {
  if (!en) { return 0; }
  if (en->magic != MAGIC_ENTRY) { return 0; }
  if (en->item_count < 0 || en->item_count > ENTRY_ITEMS_MAX) { return 0; }
  return 1;
}

/**
 * Validate that the space used by an entry is at least
 * the size of the entry header and item offsets array
 * and does not exceed the given size.
 *
 * @param en The entry to validate.
 * @param size The expected size of the entry.
 * 
 * @return 0 if the space used by the entry is not within the 
 * expected bounds, or the entry is invalid, and 1 otherwise.
 */
int NSEntryUsedValidate(const entry *en, size_t size) {
  size_t used;

  if (!NSEntryValidate(en))
    return 0;
  used = NSEntryUsed(en);
  return used >= offsetof(entry, item_offsets) + (en->item_count + 1) * sizeof(uint32_t)
      && used <= size;
}

/**
 * Validate an entry's layout:
 *
 * - The entry has valid magic and item count within limits
 * 
 * - The expected 'size' of the entry is at least as large as the header
 *   and the item offsets array for its item count
 * 
 * - The item offsets are in ascending order and do not exceed
 *   the expected 'size'
 * 
 * @param pg The page containing the entry.
 * @param en The entry to validate.
 * @param size The expected size of the entry.
 * 
 * @return 0 if the entry layout is invalid, and 1 otherwise.
 */
int NSEntryLayoutValidate(const page *pg, const entry *en, size_t size) {
  size_t i, offset;

  (void)pg;
  if (size < ENTRY_HEADER_SIZE)
    return 0;
  if (!NSEntryValidate(en))
    return 0;
  /* offset of the first item */
  offset = ENTRY_HEADER_SIZE + (en->item_count + 1) * sizeof(uint32_t);
  if (offset > size) return 0;
  /* if any offset is out of order, or exceeds the given size,
     return 0 */
  for (i=0;i<=(size_t)en->item_count;i++) {
    if (en->item_offsets[i] < offset
     || en->item_offsets[i] > size)
      return 0;
    offset = en->item_offsets[i];
  }
  return 1;
}

/**
 * Validate an index for an item within an entry:
 *
 * - The entry is a valid entry within the specified page
 * 
 * - The item index is within bounds
 *   (with exception of insertion at the end of the item array)
 * 
 * @param pg The page containing the entry.
 * @param en The entry to validate.
 * @param idx The index of the item within the entry.
 * @param inserting Non-zero if inserting a new item at the index.
 * 
 * @return 0 if:
 * 
 *   - The entry is not found in the page
 * 
 *   - The page layout is invalid
 * 
 *   - The entry layout is invalid 
 * 
 * ...and 1 otherwise.
 */
int NSEntryItemIdxValidate(page *pg, entry *en, int idx, int inserting) {
  size_t size;
  int entry_idx;

  entry_idx = NSPageEntryIndex(pg, en);
  if (entry_idx < 0)
    return 0;
  size = NSPageEntrySize(pg, entry_idx);
  /* if the supplied entry is not found in the page,
     or the layout of the entry is invalid,
     or the item index is out of bounds,
     (with exception of inserting at the end of the item array),
     return 0 */
  if (!NSEntryLayoutValidate(pg, en, size)
   || idx < 0
   || (inserting ? idx > en->item_count : idx >= en->item_count))
    return 0;
  return 1;
}

/**
 * Check if a new item of the given size can be added to an entry.
 * 
 * @param pg The page containing the entry.
 * @param en The entry to validate.
 * @param size The size of the new item.
 * 
 * @return 0 if:
 * 
 *   - The new item size is invalid
 * 
 *   - There is not enough space in the page for the new item and its offset
 * 
 * ...and 1 otherwise.
 */
static int NSEntryItemNewSizeValidate(page *pg, entry *en, size_t size) {
  size_t used;

  /* validate that the new item size is within the allowed range
     and properly aligned */
  if (size > ITEM_SIZE_MAX || size % _Alignof(entry))
    return 0;
  used = NSPageUsed(pg);
  /* validate that there is enough space in the page
     for the new item and its offset */
  if (size + sizeof(uint32_t) > PAGE_SIZE - used)
    return 0;
  return 1;
}

/**
 * Check if an existing entry item can be resized to a given size
 * within its parent entry/page.
 * 
 * @param pg The page containing the entry.
 * @param en The entry containing the item.
 * @param idx The index of the item to resize.
 * @param size The new size for the item.
 * 
 * @return 0 if:
 *   
 *   - The new size is invalid
 * 
 *   - The entry is not a valid entry within the page
 * 
 *   - The page or entry layout is invalid
 * 
 *   - The item index is invalid
 * 
 *   - There is not enough space in the page for the resized item
 */
static int NSEntryItemResizeValidate(page *pg, entry *en, int idx, size_t size) {
  size_t old_size, used, delta;

  /* cannot resize to a size greater than the max item size
     or a size that is not properly aligned */
  if (size > ITEM_SIZE_MAX || size % _Alignof(entry))
    return 0;
  /* validate the path/index */
  if (!NSEntryItemIdxValidate(pg, en, idx, 0))
    return 0;
  old_size = NSEntryItemSize(en, idx);
  delta = size > old_size ? size - old_size : old_size - size;
  used = NSPageUsed(pg);
  /* cannot resize to a size that
     exceeds the available page space */
  if (size > old_size && delta > PAGE_SIZE - used)
    return 0;
  return 1;
}

/**
 * Check if a new entry item can be inserted at a given index
 * within an entry/page.
 * 
 * @param pg The page containing the entry.
 * @param en The entry where the item will be inserted.
 * @param idx The index at which to insert the new item.
 * @param size The size of the new item.
 * 
 * @return 0 if:
 * 
 *   - The entry is not a valid entry within the page
 * 
 *   - The page or entry layout is invalid
 * 
 *   - The item index is invalid
 * 
 *   - The entry already has the maximum number of items
 * 
 *   - The new item size is invalid
 * 
 *   - There is not enough space in the page for the new item
 * 
 * ...and 1 otherwise.
 */
static int NSEntryItemInsertValidate(page *pg, entry *en, int idx, size_t size) {
  /* validate the path/index first */
  if (!NSEntryItemIdxValidate(pg, en, idx, 1))
    return 0;
  /* if the entry already has the maximum number of items,
     return 0 */
  if (en->item_count >= ENTRY_ITEMS_MAX)
    return 0;
  /* if the new item size is not valid, return 0 */
  if (!NSEntryItemNewSizeValidate(pg, en, size))
    return 0;
  return 1;
}

/**
 * Check if an existing entry item can be removed from an entry/page.
 * 
 * @param pg The page containing the entry.
 * @param en The entry from which the item will be removed.
 * @param idx The index of the item to be removed.
 * 
 * @return 0 if:
 * 
 *   - The entry is not a valid entry within the page
 * 
 *   - The page or entry layout is invalid
 * 
 *   - The item index is invalid
 * 
 * ...and 1 otherwise.
 */
static int NSEntryItemRemoveValidate(page *pg, entry *en, int idx) {
  if (!NSEntryItemIdxValidate(pg, en, idx, 0))
    return 0;
  return 1;
}

static int NSPageEntryOffsetInsert(page *pg, int idx) {
  uint8_t *start;
  int i, count;
  size_t used, rem;

  count = pg->entry_count;
  used = pg->entry_offsets[count];
  if (idx < 0 || idx > count)
    return 0;
  /* preemptively update the entry offsets
     to account for the eventual shift */
  for (i=0;i<=count;i++)
    pg->entry_offsets[i] += sizeof(uint32_t);
  /* move all entry offsets after idx forward
     as well as all entry data in the page
     to make room for a new offset */
  start = (uint8_t*)&pg->entry_offsets[idx];
  rem = used - (start - pg->data);
  memmove(start + sizeof(uint32_t), start, rem);
  /* zero the new offset slot */
  *(uint32_t*)start = 0;
  return 1;
}

static int NSPageEntryOffsetRemove(page *pg, int idx) {
  uint8_t *start;
  int i, count;
  size_t used, rem;

  count = pg->entry_count;
  used = NSPageUsed(pg);
  if (idx < 0 || idx > count)
    return 0;
  /* preemptively update the entry offsets
     to account for the eventual shift */
  for (i=0;i<=count;i++)
    pg->entry_offsets[i] -= sizeof(uint32_t);
  /* move all entry offsets after idx back
     as well as all entry data in the page
     to remove the offset */
  start = (uint8_t*)&pg->entry_offsets[idx];
  rem = used - (start - pg->data);
  memmove(start, start + sizeof(uint32_t), rem - sizeof(uint32_t));
  return 1;
}

/**
 * Insert a new entry into a page.
 * 
 * @param pg The page into which the entry will be inserted.
 * @param idx The index at which to insert the new entry.
 * @param size The size of the new entry.
 * @param en Pointer to store the address of the new entry.
 * 
 * @return 0 on failure, 1 on success.
 */
int NSPageEntryInsert(page *pg, int idx, size_t size, entry **en) {
  uint8_t *start;
  size_t used, rem;
  int i;

  if (!NSPageEntryInsertValidate(pg, idx, size))
    return 0;
  if (!NSPageEntryOffsetInsert(pg, idx))
    return 0;
  /* move the (idx+1)'th entry and all following entries forward
     to make room for the new entry */
  start = (uint8_t*)NSPageEntry(pg, idx+1);
  used = pg->entry_offsets[pg->entry_count+1];
  rem = used - (start - pg->data);
  memmove(start + size, start, rem);
  pg->entry_offsets[idx] = start - pg->data;
  /* update the following entry offsets to account for the new entry */
  for (i=idx+1;i<=(int)pg->entry_count+1;i++)
    pg->entry_offsets[i] += size;
  /* increment the entry count */
  pg->entry_count++;
  /* zero the new entry */
  memset(start, 0, size);
  if (en)
    *en = (entry*)start;
  return 1;
}

/**
 * Append a new entry to a page.
 *
 * @param pg The page to which the entry will be appended.
 * @param size The size of the new entry.
 * @param en Pointer to store the address of the new entry.
 *
 * @return 0 on failure, 1 on success.
 */
int NSPageEntryAppend(page *pg, size_t size, entry **en) {
  return NSPageEntryInsert(pg, pg->entry_count, size, en);
}

/**
 * Remove an entry from a page.
 *
 * @param pg The page from which the entry will be removed.
 * @param idx The index of the entry to be removed.
 *
 * @return 0 on failure, 1 on success.
 */
int NSPageEntryRemove(page *pg, int idx) {
  uint8_t *start;
  size_t used, size;
  int i;

  if (!NSPageEntryRemoveValidate(pg, idx))
    return 0;
  /* move all data following the entry back
     to replace it */
  used = NSPageUsed(pg);
  size = NSPageEntrySize(pg, idx);
  start = (uint8_t*)NSPageEntry(pg, idx+1);
  memmove(start - size, start, used - (start - pg->data));
  /* update the entry offsets to reflect the removed entry */
  for (i=idx+1;i<=(int)pg->entry_count;i++)
    pg->entry_offsets[i] -= size;
  /* remove the entry offset from the offset table */
  if (!NSPageEntryOffsetRemove(pg, idx))
    return 0;
  /* decrement the entry count */
  pg->entry_count--;
  return 1;
}

/**
 * Resize an entry within a page.
 *
 * @param pg The page containing the entry.
 * @param idx The index of the entry to be resized.
 * @param size The new size of the entry.
 *
 * @return 0 on failure, including when the page cannot
 *         accommodate the resized entry, 1 on success.
 */
int NSPageEntryResize(page *pg, int idx, size_t size) {
  uint8_t *end;
  size_t used, old_size, delta;
  int i;

  if (!NSPageEntryResizeValidate(pg, idx, size))
    return 0;
  used = NSPageUsed(pg);
  end = (uint8_t*)NSPageEntry(pg, idx+1);
  old_size = NSPageEntrySize(pg, idx);
  if (size > old_size) {
    delta = size - old_size;
    memmove(end + delta, end, used - (end - pg->data));
    memset(end, 0, delta);
    for (i=idx+1;i<=(int)pg->entry_count;i++)
      pg->entry_offsets[i] += delta;
  }
  else if (size < old_size) {
    delta = old_size - size;
    memmove(end - delta, end, used - (end - pg->data));
    for (i=idx+1;i<=(int)pg->entry_count;i++)
      pg->entry_offsets[i] -= delta;
  }
  return 1;
}

static int NSEntryItemOffsetInsert(entry *en, int idx) {
  uint8_t *start;
  size_t used, rem;
  int i, count;

  count = en->item_count;
  used = NSEntryUsed(en);
  if (idx < 0 || idx > count)
    return 0;
  /* preemptively update the item offsets
     to account for the eventual shift */
  for (i=0;i<=count;i++)
    en->item_offsets[i] += sizeof(uint32_t);
  /* move all item offsets after idx forward
     as well as all item data in the entry
     to make room for a new offset */
  start = (uint8_t*)&en->item_offsets[idx];
  rem = used - (start - (uint8_t*)en);
  memmove(start + sizeof(uint32_t), start, rem);
  /* zero the new offset slot */
  *(uint32_t*)start = 0;
  return 1;
}

static int NSEntryItemOffsetRemove(entry *en, int idx) {
  uint8_t *start;
  int i, count;
  size_t used, rem;

  count = en->item_count;
  used = NSEntryUsed(en);
  if (idx < 0 || idx > count)
    return 0;
  /* preemptively update the item offsets
     to account for the eventual shift */
  for (i=0;i<=count;i++)
    en->item_offsets[i] -= sizeof(uint32_t);
  /* move all item offsets after idx back
     as well as all item data in the entry
     to remove the offset */
  start = (uint8_t*)&en->item_offsets[idx];
  rem = used - (start - (uint8_t*)en);
  memmove(start, start + sizeof(uint32_t), rem - sizeof(uint32_t));
  return 1;
}

/**
 * Insert a new item into an entry in a given page.
 *
 * @param pg The page containing the entry.
 * @param en The entry into which the item will be inserted.
 * @param idx The index at which to insert the new item.
 * @param size The size of the new item.
 * @param item Pointer to store the address of the new item.
 *
 * @return 0 on failure, 1 on success.
 */
int NSEntryItemInsert(page *pg, entry *en, int idx, size_t size, uint8_t **item) {
  uint8_t *start;
  size_t entry_size, used, rem;
  int i, entry_idx;

  if (!NSEntryItemInsertValidate(pg, en, idx, size))
    return 0;
  /* make space for the new item and offset within the entry */
  entry_idx = NSPageEntryIndex(pg, en);
  entry_size = NSPageEntrySize(pg, entry_idx);
  used = entry_size + size + sizeof(uint32_t);
  if (!NSPageEntryResize(pg, entry_idx, used))
    return 0;
  start = NSEntryItem(en, en->item_count);
  memmove(start + sizeof(uint32_t), start,
          entry_size - en->item_offsets[en->item_count]);
  /* insert the new offset */
  if (!NSEntryItemOffsetInsert(en, idx))
    return 0;
  /* move the (idx+1)'th item and all following items forward
     to make room for the new item */
  start = NSEntryItem(en, idx+1);
  rem = entry_size + sizeof(uint32_t) - (start - (uint8_t*)en);
  memmove(start + size, start, rem);
  /* set the new offset to the start of the new item */
  en->item_offsets[idx] = start - (uint8_t*)en;
  /* update the following item offsets to account for the new item */
  for (i=idx+1;i<=en->item_count+1;i++)
    en->item_offsets[i] += size;
  /* increment the item count */
  en->item_count++;
  /* zero the new item */
  memset(start, 0, size);
  if (item)
    *item = start;
  return 1;
}

/**
 * Append a new item to an entry in a given page.
 *
 * @param pg The page containing the entry.
 * @param en The entry to which the item will be appended.
 * @param size The size of the new item.
 * @param item Pointer to store the address of the new item.
 *
 * @return 0 on failure, 1 on success.
 */
int NSEntryItemAppend(page *pg, entry *en, size_t size, uint8_t **item) {
  return NSEntryItemInsert(pg, en, en->item_count, size, item);
}

/**
 * Remove an item from an entry in a given page.
 *
 * @param pg The page containing the entry.
 * @param en The entry from which the item will be removed.
 * @param idx The index of the item to be removed.
 * 
 * @return 0 on failure, 1 on success.
 */
int NSEntryItemRemove(page *pg, entry *en, int idx) {
  uint8_t *start;
  size_t size, entry_size, used, rem, padding;
  int i, entry_idx;

  if (!NSEntryItemRemoveValidate(pg, en, idx))
    return 0;
  entry_idx = NSPageEntryIndex(pg, en);
  entry_size = NSPageEntrySize(pg, entry_idx);
  used = NSEntryUsed(en);
  padding = entry_size - used;
  /* move the (idx+1)'th item and all following items back
     to replace the old item */
  start = NSEntryItem(en, idx+1);
  size = NSEntryItemSize(en, idx);
  rem = entry_size - (start - (uint8_t*)en);
  memmove(start - size, start, rem);
  /* update the item offsets to reflect the removed item */
  for (i=idx+1;i<=en->item_count;i++)
    en->item_offsets[i] -= size;
  /* remove the item offset and preserve any trailing entry padding */
  if (!NSEntryItemOffsetRemove(en, idx))
    return 0;
  start = NSEntryItem(en, en->item_count-1);
  memmove(start, start + sizeof(uint32_t), padding);
  /* decrement the item count */
  en->item_count--;
  /* shrink the entry */
  used = entry_size - size - sizeof(uint32_t);
  if (!NSPageEntryResize(pg, entry_idx, used))
    return 0;
  return 1;
}

/**
 * Resize an item within an entry.
 *
 * @param pg The page containing the entry.
 * @param en The entry containing the item to be resized.
 * @param idx The index of the item to be resized.
 * @param size The new size of the item.
 * 
 * @return 0 on failure, including when the containing page cannot
 *         accommodate the resized item, 1 on success.
 */
int NSEntryItemResize(page *pg, entry *en, int idx, size_t size) {
  uint8_t *end;
  size_t old_size, entry_size, rem, delta;
  int i, entry_idx;

  if (!NSEntryItemResizeValidate(pg, en, idx, size))
    return 0;
  entry_idx = NSPageEntryIndex(pg, en);
  entry_size = NSPageEntrySize(pg, entry_idx);
  end = NSEntryItem(en, idx+1);
  old_size = NSEntryItemSize(en, idx);
  rem = entry_size - (end - (uint8_t*)en);
  if (size > old_size) {
    delta = size - old_size;
    if (!NSPageEntryResize(pg, entry_idx, entry_size + delta))
      return 0;
    memmove(end + delta, end, rem);
    memset(end, 0, delta);
    for (i=idx+1;i<=en->item_count;i++)
      en->item_offsets[i] += delta;
  }
  else if (size < old_size) {
    delta = old_size - size;
    memmove(end - delta, end, rem);
    for (i=idx+1;i<=en->item_count;i++)
      en->item_offsets[i] -= delta;
    return NSPageEntryResize(pg, entry_idx, entry_size - delta);
  }
  return 1;
}

/**
 * Validate a path locating an item within the NSF structure.
 *
 * @param nsd The NSF descriptor.
 * @param nsf The NSF data.
 * @param pg The page containing the entry.
 * @param en The entry containing the item.
 * @param item_idx The index of the item within the entry.
 * 
 * @return 0 if the path is invalid, 1 if it is valid.
 */
int NSPathValidate(nsd *nsd, uint8_t *nsf, page *pg, entry *en, int item_idx) {
  size_t entry_size;
  int entry_idx;

  if (!nsd || !nsf || !pg || !en)
    return 0;
  /* check that we have a valid page */
  if (!NSPageValidate(pg))
    return 0;
  /* check that the entry exists within the page */
  entry_idx = NSPageEntryIndex(pg, en);
  if (entry_idx < 0)
    return 0;
  /* check that the item index is within bounds */
  if (item_idx < -1 || item_idx >= en->item_count)
    return 0;
  entry_size = NSPageEntrySize(pg, entry_idx);
  /* check that the entry and its layout are valid */
  if (!NSEntryLayoutValidate(pg, en, entry_size))
    return 0;
  return 1;
}

/**
 * Find the first page that has enough remaining space
 * to fit 'size' additional bytes.
 * 
 * @note This function skips the page with ID 'skip' if specified.
 *
 * @param nsd The NSD structure.
 * @param nsf The NSF data.
 * @param size The size of the additional space required.
 * @param skip The page ID to skip.
 * @param pg Pointer to store the address of the found page.
 * 
 * @return 0 if no suitable page is found, 1 if a suitable page is found.
 */
int NSFindPageSpace(nsd *nsd, uint8_t *nsf, size_t size, pgid_t skip, page **pg) {
  page *pages;
  int i;

  pages = (page*)nsf;
  for (i=0;i<nsd->page_count;i++) {
    *pg = &pages[i];
    if (!NSPageLayoutValidate(*pg))
      continue;
    if ((*pg)->type != 0)
      continue;
    if ((int)skip != -1 && (*pg)->pgid == skip)
      continue;
    if ((*pg)->entry_count + 1 > PAGE_ENTRIES_MAX)
      continue;
    if (NSPageHasSpace(*pg, size))
      break;
  }
  if (i == nsd->page_count)
    return 0;
  return 1;
}

/**
 * Extend NSF data with a new (type 0) page containing no entries.
 * 
 * Effectively reallocates the block of NSF memory and handles both
 * creating and appending of the page.
 *
 * @note This function invalidates all other page and entry pointers,
 *       so it must be used with caution.
 *
 * @param nsd The NSD structure.
 * @param nsf Pointer to the NSF data (pointer).
 * @param pg Pointer to store the address of the new page.
 * 
 * @return 0 on failure, 1 on success.
 */
int NSAppendPage(nsd *nsd, uint8_t **nsf, page **pg) {
  page *pages;
  uint8_t *expanded;
  int page_idx;

  if (nsd->page_count == NS_PHYSICAL_PAGE_COUNT)
    return 0;
  page_idx = nsd->page_count;
  expanded = realloc(*nsf, (page_idx+1)*PAGE_SIZE);
  if (!expanded)
    return 0;
  *nsf = expanded;
  pages = (page*)*nsf;
  *pg = &pages[page_idx];
  memset(*pg, 0, PAGE_SIZE);
  (*pg)->magic = MAGIC_PAGE;
  (*pg)->pgid = (page_idx << 1) | 1;
  (*pg)->type = 0;
  (*pg)->entry_count = 0;
  (*pg)->entry_offsets[0] = ENTRY_HEADER_SIZE + sizeof(uint32_t);
  nsd->page_count++;
  return 1;
}

/**
 * Move an entry from a source page to a destination page.
 *
 * @param nsd The NSD structure.
 * @param nsf The NSF data.
 * @param src The source page containing the entry.
 * @param dst The destination page to move the entry to.
 * @param en Pointer to the (pointer to the) entry to be moved.
 * 
 * @return 0 on failure, 1 on success.
 */
int NSEntryMove(nsd *nsd, uint8_t *nsf, page *src, page *dst, entry **en) {
  nsd_pte *pte;
  entry *new_entry;
  size_t entry_size;
  int i, entry_idx;

  /* find the pte corresponding to the entry;
     if there are multiple such entries,
     or the pgid does not match the source page,
     then the data is considered invalid */
  pte = 0;
  for (i=0;i<(int)nsd->page_table_size;i++) {
    if (nsd->page_table[i].eid == (*en)->eid) {
      if (pte || nsd->page_table[i].pgid != src->pgid)
        return 0;
      pte = &nsd->page_table[i];
    }
  }
  /* if no pte entry was found then the data is considered invalid */
  if (!pte)
    return 0;
  /* move the entry from the source page to the destination page */
  entry_idx = NSPageEntryIndex(src, *en);
  entry_size = NSPageEntrySize(src, entry_idx);
  if (!NSPageEntryAppend(dst, entry_size, &new_entry))
    return 0;
  memcpy(new_entry, *en, entry_size);
  if (!NSPageEntryRemove(src, entry_idx))
    return 0;
  /* update the page table entry to point to the new page */
  pte->pgid = dst->pgid;
  /* update the entry pointer to the new location */
  *en = new_entry;
  return 1;
}

/**
 * Relocate an entry to a suitable page with enough space to
 * accomodate it, given its targeted size.
 * 
 * @note This function may invalidate all page and entry pointers, 
 * so use with caution. Intended for use during loading time 
 * and not runtime.
 * 
 * @param nsd The NSD structure.
 * @param nsf Pointer to the NSF data (pointer).
 * @param pg Pointer to the page containing the entry.
 * @param en Pointer to the (pointer to the) entry to be relocated.
 * @param size The targeted size for the entry.
 * 
 * @return 0 on failure, 1 on success.
 */
int NSEntryRelocate(nsd *nsd, uint8_t **nsf, page **pg, entry **en,
                    size_t size) {
  page *src, *dst;
  size_t page_offset, entry_offset;
  int res;

  if (size > PAGE_SIZE - ENTRY_HEADER_SIZE - 2 * sizeof(uint32_t))
    return 0;
  src = (*pg);
  /* try to find a suitable target page for the resized entry */
  if (!NSFindPageSpace(nsd, *nsf, size, src->pgid, &dst)) {
    /* we have to create a new target page for the resized entry */
    page_offset = (uint8_t*)src - *nsf;
    entry_offset = (uint8_t*)*en - *nsf;
    res = NSAppendPage(nsd, nsf, &dst);
    if (!res)
      return res;
    /* recompute the source page and entry pointers
       since NSAppendPage invalidates them */
    src = (page*)(*nsf + page_offset);
    *pg = src;
    *en = (entry*)(*nsf + entry_offset);
  }
  /* move the entry to the target page */
  res = NSEntryMove(nsd, *nsf, src, dst, en);
  if (res)
    *pg = dst;
  return res;
}

/**
 * Append a new item to an entry in a given page,
 * relocating the entry to another page if necessary;
 * creates a new page if no suitable page is found;
 * 
 * @note This function may invalidate all page and entry pointers,
 * so use with caution; intended for use during loading time and not runtime.
 *
 * @param nsd The NSD structure.
 * @param nsf Pointer to the (pointer to the) NSF data.
 * @param pg Pointer to the (pointer to the) page containing the entry.
 * @param en Pointer to the (pointer to the) entry to append the item to.
 * @param size The size of the new item.
 * @param item Pointer to store the address of the new item.
 * 
 * @return 0 on failure, 1 on success.
 */
int NSAppendItem(nsd *nsd, uint8_t **nsf,
                 page **pg, entry **en,
                 size_t size, void **item) {
  size_t used, entry_size, new_entry_size;
  uint8_t *new_item;
  int entry_idx, res;

  if (!nsd || !nsf || !pg || !en)
    return 0;
  if (!NSPathValidate(nsd, *nsf, *pg, *en, -1))
    return 0;
  if (size > ITEM_SIZE_MAX || size % _Alignof(entry))
    return 0;
  entry_idx = NSPageEntryIndex(*pg, *en);
  entry_size = NSPageEntrySize(*pg, entry_idx);
  /* if the page does not have enough free space for the new item
     relocate the entry to a new page */
  new_entry_size = entry_size + size + sizeof(uint32_t);
  used = NSPageUsed(*pg);
  if (size + sizeof(uint32_t) > PAGE_SIZE - used) {
    /* relocate */
    res = NSEntryRelocate(nsd, nsf, pg, en, new_entry_size);
    if (!res)
      return res;
  }
  /* insert the new item */
  if (!NSEntryItemAppend(*pg, *en, size, &new_item))
    return 0;
  if (item)
    *item = new_item;
  return 1;
}

/**
 * Resize an item within an entry,
 * relocating the entry to another page if necessary;
 * creates a new page if no suitable page is found.
 * 
 * @note This function may invalidate all page and entry pointers,
 * so use with caution; intended for use during loading time and not runtime.
 *
 * @param nsd The NSD structure.
 * @param nsf Pointer to the (pointer to the) NSF data.
 * @param pg Pointer to the (pointer to the) page containing the entry.
 * @param en Pointer to the (pointer to the) entry containing the item.
 * @param item_idx The index of the item to resize.
 * @param size The new size of the item.
 * @param item Pointer to store the address of the resized item.
 * 
 * @return 0 on failure, 1 on success.
 */
int NSResizeItem(nsd *nsd, uint8_t **nsf,
                 page **pg, entry **en,
                 int item_idx, size_t size, void **item) {
  size_t used, old_size, entry_size, delta;
  int res, entry_idx;

  if (!nsd || !nsf || !pg || !en)
    return 0;
  if (item_idx < 0
   || !NSPathValidate(nsd, *nsf, *pg, *en, item_idx))
    return 0;
  entry_idx = NSPageEntryIndex(*pg, *en);
  entry_size = NSPageEntrySize(*pg, entry_idx);
  /* get the absolute change in size */
  old_size = NSEntryItemSize(*en, item_idx);
  delta = size > old_size ? size - old_size : old_size - size;
  /* check that the size change is properly aligned */
  if (delta % _Alignof(entry))
    return 0;
  /* if the new size is greater and the page does not have enough free space
     relocate the entry to a new page */
  used = NSPageUsed(*pg);
  if (size > old_size
   && delta > PAGE_SIZE - used) {
    /* check that the new size does not exceed the maximum allowed item size */
    if (size > ITEM_SIZE_MAX)
      return 0;
    /* relocate */
    res = NSEntryRelocate(nsd, nsf, pg, en, entry_size + delta);
    if (!res)
      return res;
  }
  /* resize the item */
  if (!NSEntryItemResize(*pg, *en, item_idx, size))
    return 0;
  if (item)
    *item = NSEntryItem(*en, item_idx);
  return 1;
}

/**
 * Check if the NSF/NSD files exist for a given level and variant. 
 * 
 * @param lid Level ID for the NSF/NSD files.
 * @param variant Variant of the level.
 * 
 * @return 1 if both files exist, 0 if any file is missing, -1 on error.
 */
int NSFilesExist(lid_t lid, int variant) {
  FILE *file;
  char *filename;
  int type;

  /* return error on an invalid variant */
  if (variant != NS_VARIANT_RETAIL
#if defined(CFLAGS_PROTO_APR08)
   && variant != NS_VARIANT_APR08
#endif
  ) {
    errno = EINVAL;
    return -1;
  }
  /* check that NSF and NSD files exist for the given level and variant */
  for (type=0;type<2;type++) {
    filename = NSGetFilename(type | (variant << 1), lid);
    file = fopen(filename, "rb");
    if (!file) {
      return errno == ENOENT ? 0 : -1;
    }
    fclose(file);
  }
  return 1;
}

#ifdef CFLAGS_PROTO_APR08
/**
 * Check if the files for a level match between two variants.
 * 
 * @param lid Level ID for the NSF/NSD files.
 * @param v1 First variant to compare.
 * @param v2 Second variant to compare.
 * 
 * @return 1 if the files match, 0 if they differ, -1 on error.
 */
int NSFilesMatch(lid_t lid, int v1, int v2) {
  char lpath[256], rpath[256];
  int type, match;

  for (type=0;type<2;type++) {
    strcpy(lpath, NSGetFilename(type | (v1 << 1), lid));
    strcpy(rpath, NSGetFilename(type | (v2 << 1), lid));
    match = fcmp(lpath, rpath);
    if (match != 1)
      return match;
  }
  return 1;
}
#endif

/**
 * Read a single page from an NSF file.
 *
 * @param file Pointer to the open NSF file.
 * @param nsd Pointer to the NSD structure.
 * @param pgid ID of the page to read.
 * @param page_out Pointer to the page structure to store the read data.
 * 
 * @return 1 on success, 0 on failure.
 */
static int NSReadPage(FILE *file, const nsd *nsd, pgid_t pgid, page *page_out) {
  uint32_t offset;

  if (!(pgid & 1) || (int)(pgid>>1) >= nsd->page_count) 
    return 0;
  offset = nsd->pages_offset * SECTOR_SIZE
         + (pgid>>1) * PAGE_SIZE;
  if (fseek(file, offset, SEEK_SET) != 0)
    return 0;
  if (fread(page_out, 1, PAGE_SIZE, file) != PAGE_SIZE) 
    return 0;
  return 1;
}

/**
 * Read a font texture page and definition directly 
 * from an NSF/NSD file, independently of the paging system. 
 * 
 * @param lid Level ID for the NSF/NSD file
 * @param gool_eid EID for the GOOL entry with the font definition
 * @param font_eid EID for the font texture page
 * @param font (output) Font definition
 * @param font_page (output) Font texture page
 * 
 * @return 1 on success, 0 on failure
 */
int NSReadFontAssets(lid_t lid, eid_t gool_eid, eid_t font_eid,
                     gool_font *font, tpage *font_page) {
  FILE *file;
  nsd dir;
  nsd_pte pte;
  gool_anim *anim;
  page gool_page;
  entry *en, *gool_entry;
  pgid_t font_pgid, gool_pgid;
  uint8_t *item, *last;
  size_t size;
  int i, offset;

  font_pgid = 0;
  gool_pgid = 0;
  file = fopen(NSGetFilename(0, lid), "rb");
  if (!file) 
    return 0;
  if (fread(&dir, 1, sizeof(dir), file) != sizeof(dir)) {
    fclose(file);
    return 0;
  }
  /* we could use the hash table, but for now this is simpler */
  for (i=0;i<(int)dir.page_table_size;i++) {
    if (fread(&pte, sizeof(pte), 1, file) != 1) break;
    if (pte.eid == font_eid) 
      font_pgid = pte.pgid;
    if (pte.eid == gool_eid) 
      gool_pgid = pte.pgid;
  }
  fclose(file);
  if (!font_pgid || !gool_pgid) 
    return 0;
  file = fopen(NSGetFilename(1, lid), "rb");
  if (!file) 
    return 0;
  if (NSReadPage(file, &dir, font_pgid, (page*)font_page) == 0
   || NSReadPage(file, &dir, gool_pgid, &gool_page) == 0) {
    fclose(file);
    return 0;
  }
  fclose(file);
  /* now search the gool page for the entry */
  gool_entry = 0;
  for (i=0;i<(int)gool_page.entry_count;i++) {
    offset = gool_page.entry_offsets[i];
    en = (entry*)(gool_page.data + offset);
    if (en->magic == MAGIC_ENTRY && en->eid == gool_eid) {
      gool_entry = en;
      break;
    }
  }
  if (!gool_entry || gool_entry->item_count < 6)
    return 0;
  item = (uint8_t*)gool_entry + gool_entry->item_offsets[5];
  last = (uint8_t*)gool_entry + gool_entry->item_offsets[6];
  size = last - item;
  while (size >= sizeof(gool_font)) {
    anim = (gool_anim*)item;
    if (anim->type == GOOL_ANIM_TYPE_FONT && anim->eid == font_eid) {
      memcpy(font, anim, sizeof(gool_font));
      return 1;
    }
    item += sizeof(uint32_t);
    size -= sizeof(uint32_t);
  }
  return 0;
}
