#include "ext/iso.h"
#include "ext/lib/iso.h"
#ifdef CFLAGS_PROTO_APR08
#include "ext/apr08/convert.h"
#endif

#include <ctype.h>
#include <errno.h>
#include <sys/stat.h>

#ifdef _WIN32
#include <direct.h>
#include <io.h>
#define mkdir(path, mode) _mkdir(path)
#define access _access
#else
#include <unistd.h>
#endif

/**
 * Extract a single stream file from an ISO image to the specified path.
 * 
 * (extracts the file, translates extract errors to ISO import errors, 
 *  and records the error path in the result structure if an error occurs)
 * 
 * @param iso The ISO image containing the stream.
 * @param entry The directory entry for the stream file.
 * @param path The destination path to extract the stream to.
 * @param replace Whether to replace an existing file at the destination.
 * @param result Pointer to the result structure to store import status.
 * @return ISO_IMPORT_OK on success, or an appropriate (ISO_IMPORT_*) 
 *         error code on failure.
 */
static int IsoExtractStream(iso_image_t *iso, const iso_entry_t *entry,
                            const char *path, int replace, iso_import_result *result) {
  int res;

  res = IsoExtractFile(iso, entry, path, replace);
  switch (res) {
  case ISO_EXTRACT_OK: 
    return ISO_IMPORT_OK;
  case ISO_EXTRACT_UNSUPPORTED: res = ISO_IMPORT_UNSUPPORTED; break;
  case ISO_EXTRACT_EXISTS: res = ISO_IMPORT_EXISTS; break;
  case ISO_EXTRACT_OPEN_ERROR: res = ISO_IMPORT_DEST_OPEN_ERROR; break;
  case ISO_EXTRACT_READ_ERROR: res = ISO_IMPORT_READ_ERROR; break;
  case ISO_EXTRACT_WRITE_ERROR: res = ISO_IMPORT_WRITE_ERROR; break;
  case ISO_EXTRACT_CLEANUP_ERROR: res = ISO_IMPORT_CLEANUP_ERROR; break;
  default: res = ISO_IMPORT_UNKNOWN_ERROR; break;
  }
  strcpy(result->error_path, path);
  return res;
}

/**
 * Validate the format of a stream directory name in an ISO image. 
 * The expected format is sX, where X is a single digit.
 * 
 * @return 1 if the name is valid, 0 otherwise.
 */
static int IsoCheckStreamDirName(const char *name) {
  if ((strlen(name) == 2) && name[0] == 's' && isdigit((unsigned char)name[1]))
    return 1;
  return 0;
}

/**
 * Validate the format of an .NSF or .NSD stream file name in an ISO image.
 * The expected format is sxxxxxxx.ns[d,f], where x are hexadecimal digits.
 * 
 * @note The ISO parser forces all filenames to lowercase, so the check 
 * only needs to consider lowercase letters.
 * 
 * @param name The stream file name to check.
 * @return 1 if the name is valid, 0 otherwise.
 */
static int IsoCheckStreamName(const char *name) {
  int i;

  /* validate format sxxxxxxx.ns[d,f] */
  if (strlen(name) != 12 || name[0] != 's' || name[8] != '.' ||
      (strcmp(name + 9, "nsd") && strcmp(name + 9, "nsf")))
    return 0;
  /* ensure that the x are hex digits */
  for (i=1;i<8;i++)
    if (!isxdigit((unsigned char)name[i]))
      return 0;
  return 1;
}

/**
 * Locate the paired ISO directory entry for a given 
 * .NSF or .NSD stream.
 * 
 * @param iso The ISO image with the directory entry.
 * @param dirent The entry for the directory containing the stream.
 * @param stream The entry for the (.NSF/.NSD) stream to find the pair for.
 * @param pair (Pointer to) the located paired entry.
 * @return 1 if the pair is found, 0 if not found, or -1 on error.
 */
static int IsoStreamPair(iso_image_t *iso, const iso_entry_t *dirent, 
  const iso_entry_t *stream, iso_entry_t *pair) {
  iso_dir_t dir;
  iso_entry_t entry;
  char other_name[256];
  int res;
  
  if (stream->flags & ISO_FLAG_DIRECTORY) 
    return 0;
  if (!IsoCheckStreamName(stream->name))
    return 0;
  strcpy(other_name, stream->name);
  other_name[11] = (stream->name[11] == 'd') ? 'f' : 'd';
  /* search for the other stream in the directory */
  if (!IsoOpenDir(iso, dirent, &dir))
    return -1;
  while ((res = IsoReadDir(&dir, &entry)) == 1) {
    if (entry.flags & ISO_FLAG_DIRECTORY)
      continue;
    if (strcmp(entry.name, other_name) == 0) {
      *pair = entry;
      IsoCloseDir(&dir);
      return 1;
    }
  }
  IsoCloseDir(&dir);
  return res;
}

/**
 * Determine game ISO variant based on the contents of
 * the specified directory within an ISO image.
 * 
 * @param iso The ISO image to inspect.
 * @param dirent The directory entry for the directory to check.
 * @param variant Pointer to the determined variant.
 * @return ISO_IMPORT_OK on success, or an appropriate error code on failure.
 */
static int IsoDirVariant(iso_image_t *iso, const iso_entry_t *dirent, int *variant) {
#ifdef CFLAGS_PROTO_APR08
  apr08_nsd *apr_nsd;
#endif
  iso_dir_t dir;
  iso_entry_t entry;
  uint8_t block[ISO_BLOCK_SIZE];
  int res;

  if (!variant)
    return -1;
  *variant = 99; /* unknown variant */
  if (!IsoOpenDir(iso, dirent, &dir)) {
    *variant = -1;
    return ISO_IMPORT_DIR_ERROR;
  }
  while ((res = IsoReadDir(&dir, &entry)) == 1) {
    /* ensure that the entry refers to an NSD stream file */
    if ((entry.flags & ISO_FLAG_DIRECTORY) || !IsoCheckStreamName(entry.name))
      continue;
    if (strcmp(entry.name + 9, "nsd"))
      continue;
    *variant = 0;
#ifdef CFLAGS_PROTO_APR08
    if (entry.size < sizeof(apr08_nsd))
      continue;
    if (!IsoReadBlock(iso, entry.extent, block))
      continue;
    apr_nsd = (apr08_nsd *)block;
    if (Apr08NSDCheck((const uint8_t *)apr_nsd, entry.size)) {
      /* retail has lava cave in apr08 format; skip */
      if (!strcmp(entry.name, "s0000004.nsd"))
        continue;
      IsoCloseDir(&dir);
      *variant = 1;
      return ISO_IMPORT_OK;
    }
#endif
  }
  if (res < 0) {
    *variant = -1;
    IsoCloseDir(&dir);
    return ISO_IMPORT_INVALID_DIR;
  }
  IsoCloseDir(&dir);
  return ISO_IMPORT_OK;
}

/**
 * Determine the game variant based on its ISO image contents.
 *
 * @param iso The ISO image to inspect.
 * @param variant Pointer to the determined variant.
 *                0 for retail, 1 for apr08 proto, 99 for unknown, -1 for error.
 * @return ISO_IMPORT_OK on success, or an appropriate error code on failure.
 */
static int IsoVariant(iso_image_t *iso, int *variant) {
  iso_dir_t root;
  iso_entry_t entry;
  int res;

  if (!IsoOpenRootDir(iso, &root)) {
    *variant = -1;
    return ISO_IMPORT_ROOT_ERROR;
  }
  *variant = 99; /* unknown variant */
  while ((res = IsoReadDir(&root, &entry)) == 1) {
    if (!(entry.flags & ISO_FLAG_DIRECTORY))
      continue;
    if (IsoCheckStreamDirName(entry.name)) {
      res = IsoDirVariant(iso, &entry, variant);
      if (*variant) {
        IsoCloseDir(&root);
        return res;
      }
    }
  }
  IsoCloseDir(&root);
  if (res < 0)
    return ISO_IMPORT_INVALID_ROOT;
  return ISO_IMPORT_OK;
}

/**
 * Import (.NSD/.NSF) streams files from the specified directory 
 * within an ISO image to the specified destination directory, 
 * and optionally a secondary destination directory.
 *
 * Files in the secondary destination are never replaced. 
 * The /streams directory can be used as the secondary destination
 * when the primary destination is a prototype subdirectory; this
 * allows prototype streams to exist alongside retail streams 
 * wherever they fill in the gaps, while keeping the primary 
 * destination strictly for prototype streams.
 * 
 * @param iso The ISO image.
 * @param dirent The directory entry for the directory to import.
 * @param dst The primary destination directory.
 * @param replace Whether to replace existing files.
 * @param dst2 An optional secondary destination directory.
 * @param result Pointer to the import result structure.
 * @return ISO_IMPORT_OK on success, or an appropriate error code on failure.
 */
static int IsoImportDir(iso_image_t *iso, const iso_entry_t *dirent,
                        const char *dst, int replace,
                        const char *dst2, iso_import_result *result) {
  iso_dir_t dir;
  iso_entry_t entry, other;
  char path[2048], nsd_path[1024], nsf_path[1024];
  int res, pair;

  if (!IsoOpenDir(iso, dirent, &dir))
    return ISO_IMPORT_DIR_ERROR;
  while ((res = IsoReadDir(&dir, &entry)) == 1) {
    if (entry.flags & ISO_FLAG_DIRECTORY)
      continue;
    if (!IsoCheckStreamName(entry.name))
      continue;
    /* construct the destination file path */
    sprintf(path, "%s/%s", dst, entry.name);
    /* abort on unsupported ISO features */
    if ((entry.flags & 0x80) || entry.file_unit_size || entry.interleave_gap) {
      strcpy(result->error_path, path);
      IsoCloseDir(&dir);
      return ISO_IMPORT_UNSUPPORTED;
    }
    /* extract the file from the stream to the destination */
    res = IsoExtractStream(iso, &entry, path, replace, result);
    if (res == ISO_IMPORT_EXISTS && !replace) {
      result->skipped++;
      /* clear the error path since the file was skipped */
      result->error_path[0] = 0;
    }
    else if (res == ISO_IMPORT_OK)
      result->copied++;
    else {
      IsoCloseDir(&dir);
      return res;
    }
  }
  /* IsoReadDir returns -1 on failure so return error in that case */
  if (res < 0) {
    IsoCloseDir(&dir);
    return ISO_IMPORT_INVALID_DIR;
  }
  /* if no secondary destination is specified, we are done */
  if (!dst2) {
    IsoCloseDir(&dir);
    return ISO_IMPORT_OK;
  }
  /* otherwise, extract .nsd/.nsf pairs to the secondary destination */
  dir.pos = 0;
  while ((res = IsoReadDir(&dir, &entry)) == 1) {
    if ((entry.flags & ISO_FLAG_DIRECTORY) || !IsoCheckStreamName(entry.name))
      continue;
    if (strcmp(entry.name + 9, "nsd"))
      continue;
    /* find the corresponding .nsf entry for the .nsd stream */
    pair = IsoStreamPair(iso, dirent, &entry, &other);
    if (pair < 0) {
      IsoCloseDir(&dir);
      return ISO_IMPORT_DIR_ERROR;
    }
    if (!pair)
      continue;
    /* if either file already exists in the secondary destination, skip this pair */
    sprintf(nsd_path, "%s/%s", dst2, entry.name);
    sprintf(nsf_path, "%s/%s", dst2, other.name);
    if (!access(nsd_path, 0) || !access(nsf_path, 0))
      continue;
    /* extract the .nsf stream to the secondary destination */
    res = IsoExtractStream(iso, &other, nsf_path, 0, result);
    if (res != ISO_IMPORT_OK) {
      IsoCloseDir(&dir);
      return res;
    }
    result->copied++;
    /* extract the .nsd stream to the secondary destination */
    res = IsoExtractStream(iso, &entry, nsd_path, 0, result);
    if (res != ISO_IMPORT_OK) {
      /* remove the previously extracted .nsf stream if the .nsd fails */
      if (!remove(nsf_path))
        result->copied--;
      else {
        res = ISO_IMPORT_CLEANUP_ERROR;
        strcpy(result->error_path, nsf_path);
      }
      IsoCloseDir(&dir);
      return res;
    }
    result->copied++;
  }
  IsoCloseDir(&dir);
  if (res < 0)
    return ISO_IMPORT_INVALID_DIR;
  return ISO_IMPORT_OK;
}

/**
 * Import streams from an ISO image to the specified destination 
 * directory.
 * 
 * If the ISO image contains apr08 prototype streams (variant 1), they 
 * will be imported into a prototype subdirectory within the specified
 * destination, as well as into the main destination directory for
 * all streams not already present there (i.e. retail streams).
 * 
 * @param iso_path Path to the ISO image.
 * @param dst Destination directory for imported streams.
 * @param replace Whether to replace existing streams.
 * @param result Pointer to the import results.
 * @return ISO_IMPORT_OK on success, or an error code on failure.
 */
int IsoImportStreams(const char *iso_path, const char *dst, 
                     int replace, iso_import_result *result) {
  iso_import_result local = {0};
  iso_image_t iso;
  iso_dir_t root;
  iso_entry_t entry;
  char subdir[1024];
  const char *dst_main; 
  int variant, res;

  dst_main = dst;
  if (!result) result = &local;
  memset(result, 0, sizeof(*result));
  res = ISO_IMPORT_OK;
  if (!IsoOpen(&iso, iso_path))
    return ISO_IMPORT_OPEN_ERROR;
  res = IsoVariant(&iso, &variant);
  if (res < 0)
    goto done;
  if (!IsoOpenRootDir(&iso, &root)) {
    res = ISO_IMPORT_ROOT_ERROR;
    goto done;
  }
  result->variant = variant;
  if (mkdir(dst_main, 0777) && errno != EEXIST) {
    res = ISO_IMPORT_MKDIR_ERROR;
    goto close_root;
  }
#ifdef CFLAGS_PROTO_APR08
  if (variant == 1) { /* apr08 prototype ISO? */
    sprintf(subdir, "%s/apr08", dst);
    dst = subdir;
    /* create the subdirectory for apr08 (variant 1) streams 
       if it doesn't already exist */
    if (mkdir(subdir, 0777) && errno != EEXIST) {
      res = ISO_IMPORT_MKDIR_ERROR;
      goto close_root;
    }
  }
#endif
  /* create the main streams directory if it doesn't already exist */
  if (mkdir(dst, 0777) && errno != EEXIST) {
    res = ISO_IMPORT_MKDIR_ERROR;
    goto close_root;
  }
  /* import each stream directory from the root of the ISO */
  root.pos = 0;
  while ((res = IsoReadDir(&root, &entry)) == 1) {
    if (!(entry.flags & ISO_FLAG_DIRECTORY))
      continue;
    if (IsoCheckStreamDirName(entry.name)) {
      res = IsoImportDir(&iso, &entry, dst, replace, 
        variant ? dst_main : 0, result);
      if (res != ISO_IMPORT_OK)
        goto close_root;
    }
  }
  if (res < 0)
    res = ISO_IMPORT_INVALID_ROOT;
  else if (!result->copied && !result->skipped)
    res = ISO_IMPORT_NO_STREAMS;
close_root:
  IsoCloseDir(&root);
done:
  IsoClose(&iso);
  return res;
}
