#include "ext/lib/iso.h"
#include "common.h"

#include <ctype.h>
#include <errno.h>
#include <limits.h>

#define ISO_MAX_DIR_SIZE (16*1024*1024)

#pragma pack(push, 1)

/* common header at the start of every 2352-byte CD-ROM sector */
typedef struct {
  uint8_t sync[12]; /* 00 FF FF FF FF FF FF FF FF FF FF 00 */
  uint8_t minute;
  uint8_t second;
  uint8_t frame;
  uint8_t mode;
} cdrom_sector_header_t;

typedef struct {
  uint8_t file_num;
  uint8_t channel;
  uint8_t submode;
  uint8_t coding_info;
  uint8_t file_num_copy;
  uint8_t channel_copy;
  uint8_t submode_copy;
  uint8_t coding_info_copy;
} cdrom_xa_subheader_t;

typedef struct {
  cdrom_sector_header_t header;
  uint8_t data[2048];
  uint8_t edc[4];
  uint8_t zero[8];
  uint8_t ecc[276];
} cdrom_mode1_sector_t;

typedef struct {
  cdrom_sector_header_t header;
  cdrom_xa_subheader_t subheader;
  uint8_t data[2048];
  uint8_t edc[4];
  uint8_t ecc[276];
} cdrom_mode2_form1_sector_t;

typedef struct {
  cdrom_sector_header_t header;
  cdrom_xa_subheader_t subheader;
  uint8_t data[2324];
  uint8_t edc[4];
} cdrom_mode2_form2_sector_t;

typedef union {
  uint8_t raw[2352];
  cdrom_mode1_sector_t mode1;
  cdrom_mode2_form1_sector_t mode2_form1;
  cdrom_mode2_form2_sector_t mode2_form2;
} cdrom_sector_t;

typedef struct {
  uint16_t le;
  uint16_t be;
} iso_u16_both_t;

typedef struct {
  uint32_t le;
  uint32_t be;
} iso_u32_both_t;

typedef struct {
  uint8_t years_since_1900;
  uint8_t month;       
  uint8_t day;         
  uint8_t hour;        
  uint8_t minute;      
  uint8_t second;      
  int8_t  gmt_offset;  
} iso_dir_datetime_t;

typedef struct {
  uint8_t length;
  uint8_t ext_attr_length;
  iso_u32_both_t extent_lba; 
  iso_u32_both_t data_length; 
  iso_dir_datetime_t recording_date; 
  uint8_t flags; 
  uint8_t file_unit_size; 
  uint8_t interleave_gap; 
  iso_u16_both_t volume_seq_num; 
  uint8_t name_len;
  char file_id[]; 
} iso_dir_record_t;

/* volume descriptor type codes */
#define ISO_VD_BOOT_RECORD    0
#define ISO_VD_PRIMARY        1
#define ISO_VD_SUPPLEMENTARY  2
#define ISO_VD_PARTITION      3
#define ISO_VD_TERMINATOR     255

typedef struct {
  uint8_t type;
  char id[5];
  uint8_t version;
  uint8_t unused1[149];
  uint8_t root_dir_record[34];
  uint8_t unused2[1858];
} iso_pvd_t;

#pragma pack(pop)

/**
 * Read a block of data from an ISO image.
 * 
 * Fails on file errors as well as upon detection of
 * an invalid sector header.
 * 
 * @param iso The ISO image to read from.
 * @param block The block number to read.
 * @param out Pointer to the buffer to store the read data.
 * @return 1 on success, 0 on failure.
 */
int IsoReadBlock(iso_image_t *iso, uint32_t block, uint8_t *out) {
  cdrom_sector_header_t hdr;
  cdrom_xa_subheader_t xa;
  uint64_t pos, start;

  pos = (uint64_t)block * iso->stride + iso->offset;
  if (pos + ISO_BLOCK_SIZE > (uint64_t)iso->size || pos > LONG_MAX)
    return 0;
  if (iso->stride == sizeof(cdrom_sector_t)) {
    /* seek to the start of the block and read the sector header */
    start = (uint64_t)block * sizeof(cdrom_sector_t);
    if (fseek(iso->file, (long)start, SEEK_SET))
      return 0;
    if (fread(&hdr, 1, sizeof(hdr), iso->file) != sizeof(hdr))
      return 0;
    /* verify that the mode and submode are correct
       for mode2 form 1 sectors */
    if (iso->offset == offsetof(cdrom_mode2_form1_sector_t, data)) {
      if (hdr.mode != 2)
        return 0;
      if (fread(&xa, 1, sizeof(xa), iso->file) != sizeof(xa))
        return 0;
      if (xa.submode & 0x20)
        return 0;
    }
    /* verify mode for mode1 sectors */
    else if (iso->offset == offsetof(cdrom_mode1_sector_t, data)) {
      if (hdr.mode != 1)
        return 0;
    }
  }
  /* seek to the start of the block data and read the data */
  if (fseek(iso->file, (long)pos, SEEK_SET))
    return 0;
  if (fread(out, 1, ISO_BLOCK_SIZE, iso->file) != ISO_BLOCK_SIZE)
    return 0;
  return 1;
}

/**
 * Read the file data of an ISO entry into the provided buffer.
 *
 * @param iso The ISO image to read from.
 * @param entry The ISO entry to read.
 * @param out Pointer to the buffer to store the read data.
 * @return 1 on success, 0 on failure.
 */
static int IsoReadEntryData(iso_image_t *iso, const iso_entry_t *entry, uint8_t *out) {
  uint8_t block[ISO_BLOCK_SIZE];
  uint32_t pos, amt, idx;

  /* read data in blocks, starting at extent */
  for (pos=0;pos<entry->size;pos+=amt) {
    if (entry->extent > UINT32_MAX - pos / ISO_BLOCK_SIZE)
      return 0;
    idx = entry->extent + pos / ISO_BLOCK_SIZE;
    if (!IsoReadBlock(iso, idx, block)) {
      return 0;
    }
    amt = min(entry->size - pos, ISO_BLOCK_SIZE);
    memcpy(out + pos, block, amt);
  }
  return 1;
}

/**
 * Read the file data of an ISO entry and write it to the specified file.
 *
 * @param iso The ISO image to read from.
 * @param entry The ISO entry to read.
 * @param file The destination file to write the data to.
 * @return ISO_EXTRACT_OK on success,
 *         ISO_EXTRACT_READ_ERROR on read failure,
 *         ISO_EXTRACT_WRITE_ERROR on write failure.
 */
static int IsoStreamEntryData(iso_image_t *iso, const iso_entry_t *entry, FILE *file) {
  uint8_t block[ISO_BLOCK_SIZE];
  uint32_t pos, amt, idx;

  /* read data in blocks, starting at the extent,
     and write to the destination file */
  for (pos=0;pos<entry->size;pos+=amt) {
    if (entry->extent > UINT32_MAX - pos / ISO_BLOCK_SIZE)
      return ISO_EXTRACT_READ_ERROR;
    idx = entry->extent + pos / ISO_BLOCK_SIZE;
    if (!IsoReadBlock(iso, idx, block))
      return ISO_EXTRACT_READ_ERROR;
    amt = min(entry->size - pos, ISO_BLOCK_SIZE);
    if (fwrite(block, 1, amt, file) != amt)
      return ISO_EXTRACT_WRITE_ERROR;
  }
  return ISO_EXTRACT_OK;
}

/**
 * Open an ISO image for reading.
 *
 * @param iso The ISO image structure to initialize.
 * @param path The path to the ISO image file.
 * @return 1 on success, 0 on failure.
 */
int IsoOpen(iso_image_t *iso, const char *path) {
  static const int layouts[][2] = {
    { ISO_BLOCK_SIZE, 0 },
    { sizeof(cdrom_mode2_form1_sector_t), offsetof(cdrom_mode2_form1_sector_t, data) },
    { sizeof(cdrom_mode1_sector_t), offsetof(cdrom_mode1_sector_t, data) }
  };
  iso_pvd_t pvd;
  iso_dir_record_t *root;
  int i;

  /* zero the iso structure, open the file
     and get its size; return on failure */
  memset(iso, 0, sizeof(*iso));
  iso->file = fopen(path, "rb");
  if (!iso->file)
    return 0;
  if (fseek(iso->file, 0, SEEK_END) 
   || (iso->size = ftell(iso->file)) < 0) {
    IsoClose(iso);
    return 0;
  }
  /* try all layouts until we get a valid pvd */
  for (i=0;i<(int)(sizeof(layouts)/sizeof(layouts[0]));i++) {
    iso->stride = layouts[i][0];
    iso->offset = layouts[i][1];
    if (!IsoReadBlock(iso, 16, (uint8_t*)&pvd))
      continue;
    if (pvd.type == ISO_VD_PRIMARY 
     && !memcmp(pvd.id, "CD001", 5) 
     && pvd.version == 1) {
      root = (iso_dir_record_t *)pvd.root_dir_record;
      iso->root_valid = (root->length >= sizeof(iso_dir_record_t)) 
                     && (root->flags & ISO_FLAG_DIRECTORY);
      iso->root_extent = root->extent_lba.le;
      iso->root_size = root->data_length.le;
      return 1;
    }
  }
  IsoClose(iso);
  return 0;
}

/**
 * Close an ISO image and release any associated resources.
 *
 * @param iso The ISO image structure.
 */
void IsoClose(iso_image_t *iso) {
  if (iso->file)
    fclose(iso->file);
  iso->file = 0;
}

/**
 * Open the root directory of an ISO image.
 *
 * @param iso The ISO image structure.
 * @param dir The ISO directory structure to initialize.
 * @return 1 on success, 0 on failure.
 */
int IsoOpenRootDir(iso_image_t *iso, iso_dir_t *dir) {
  iso_entry_t root_entry = {0};

  if (!iso->root_valid)
    return 0;
  root_entry.extent = iso->root_extent;
  root_entry.size = iso->root_size;
  if (!IsoOpenDir(iso, &root_entry, dir))
    return 0;
  return 1;
}

/**
 * Open an ISO directory for reading.
 *
 * @param iso The ISO image structure.
 * @param entry The ISO entry for the directory.
 * @param dir The ISO directory structure to initialize.
 * @return 1 on success, 0 on failure.
 */
int IsoOpenDir(iso_image_t *iso, const iso_entry_t *entry, iso_dir_t *dir) {
  uint8_t *data;
  uint32_t length = entry->size;

  if (!length || length > ISO_MAX_DIR_SIZE)
    return 0;
  data = malloc(length);
  if (!data)
    return 0;
  /* read directory data in blocks, starting at extent */
  if (!IsoReadEntryData(iso, entry, data)) {
    free(data);
    return 0;
  }
  /* initialize the directory structure with the read data 
     and iteration state */
  dir->data = data;
  dir->length = length;
  dir->pos = 0;
  return 1;
}

/**
 * Close an ISO directory and release any associated resources.
 *
 * @param dir The ISO directory structure to close.
 */
void IsoCloseDir(iso_dir_t *dir) {
  free(dir->data);
  dir->data = 0;
  dir->length = 0;
  dir->pos = 0;
}

/**
 * Read the next directory entry from an ISO directory.
 *
 * @param dir The ISO directory structure.
 * @param entry The ISO entry structure to fill with the next entry.
 * @return 1 if a valid entry was read,
 *         0 if the end of the directory is reached,
 *        -1 if an error occurred.
 */
int IsoReadDir(iso_dir_t *dir, iso_entry_t *entry) {
  iso_dir_record_t *rec;
  int i, rem;

  while (dir->pos < dir->length) {
    /* get the current directory record */
    rec = (iso_dir_record_t*)(dir->data + dir->pos);
    rem = ISO_BLOCK_SIZE - (dir->pos % ISO_BLOCK_SIZE);
    /* skip remaining bytes in the block (padding) 
       if the record length is zero */
    if (rec->length == 0) {
      dir->pos += rem;
      continue;
    }
    /* ensure that the record is valid */
    if (rec->length < sizeof(iso_dir_record_t) + 1
     || rec->length > rem 
     || rec->length > dir->length - dir->pos
     || !rec->name_len
     || sizeof(iso_dir_record_t) + rec->name_len > rec->length)
      return -1;
    /* advance the directory iterator past this record */
    dir->pos += rec->length;
    entry->name[0] = 0;
    /* copy lowercase name to the entry */
    for (i=0;i<rec->name_len;i++) {
      if (rec->file_id[i] == ';')
        break;
      entry->name[i] = (char)tolower((unsigned char)rec->file_id[i]);
    }
    entry->name[i] = 0;
    /* copy all other relevant fields from the record */
    entry->extent = rec->extent_lba.le;
    entry->size = rec->data_length.le;
    entry->flags = rec->flags;
    entry->file_unit_size = rec->file_unit_size;
    entry->interleave_gap = rec->interleave_gap;
    return 1;
  }
  return 0;
}

/**
 * Extract a file from an ISO image.
 *
 * @param iso The ISO image structure.
 * @param entry The ISO entry for the file to extract.
 * @param dst The destination path for the extracted file.
 * @param replace If non-zero, replace the file if it already exists.
 * @return Result code indicating the outcome of the extraction.
 */
int IsoExtractFile(iso_image_t *iso, const iso_entry_t *entry,
                   const char *dst, int replace) {
  FILE *file;
  int result;
  
  result = ISO_EXTRACT_OK;
  /* iso entries with these flags or attributes set
     are not yet supported */
  if ((entry->flags & (ISO_FLAG_DIRECTORY | ISO_FLAG_MULTI_EXTENT)) 
   || entry->file_unit_size || entry->interleave_gap)
    return ISO_EXTRACT_UNSUPPORTED;
  file = fopen(dst, replace ? "wb" : "wbx");
  if (!file)
    return errno == EEXIST ? ISO_EXTRACT_EXISTS : ISO_EXTRACT_OPEN_ERROR;
  /* read data in blocks, starting at the extent,
     and write to the destination file */
  result = IsoStreamEntryData(iso, entry, file);
  /* close the destination file;
     if there is an error during closing then indicate a write
     error only if no previous error occurred */
  if (fclose(file)) {
    if (result == ISO_EXTRACT_OK)
      result = ISO_EXTRACT_WRITE_ERROR;
  }
  /* if there was an error and the file is not being replaced,
     remove the destination file to clean up */
  if (result != ISO_EXTRACT_OK && !replace) {
    if (remove(dst))
      result = ISO_EXTRACT_CLEANUP_ERROR;
  }
  return result;
}
