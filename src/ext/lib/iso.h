#ifndef _ISO_H_
#define _ISO_H_

#include "common.h"

#define ISO_BLOCK_SIZE 2048

#define ISO_FLAG_HIDDEN       1
#define ISO_FLAG_DIRECTORY    2
#define ISO_FLAG_ASSOCIATED   4
#define ISO_FLAG_EXT_ATTR     8
#define ISO_FLAG_PERMISSIONS  16
#define ISO_FLAG_MULTI_EXTENT 128

enum {
  ISO_EXTRACT_OK,
  ISO_EXTRACT_UNSUPPORTED,
  ISO_EXTRACT_EXISTS,
  ISO_EXTRACT_OPEN_ERROR,
  ISO_EXTRACT_READ_ERROR,
  ISO_EXTRACT_WRITE_ERROR,
  ISO_EXTRACT_CLEANUP_ERROR
};

typedef struct {
  FILE *file;
  long size;
  int stride;
  int offset;
  int root_valid;
  uint32_t root_extent;
  uint32_t root_size;
} iso_image_t;

typedef struct {
  uint8_t *data;
  uint32_t length;
  uint32_t pos;
} iso_dir_t;

typedef struct {
  char name[256];
  uint32_t extent;
  uint32_t size;
  uint8_t flags;
  uint8_t file_unit_size;
  uint8_t interleave_gap;
} iso_entry_t;

int IsoOpen(iso_image_t *iso, const char *path);
void IsoClose(iso_image_t *iso);
int IsoReadBlock(iso_image_t *iso, uint32_t block, uint8_t *out);
int IsoOpenRootDir(iso_image_t *iso, iso_dir_t *dir);
int IsoOpenDir(iso_image_t *iso, const iso_entry_t *entry, iso_dir_t *dir);
void IsoCloseDir(iso_dir_t *dir);
int IsoReadDir(iso_dir_t *dir, iso_entry_t *entry);
int IsoExtractFile(iso_image_t *iso, const iso_entry_t *entry,
                   const char *dst, int replace);

#endif /* _ISO_H_ */
