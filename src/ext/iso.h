#ifndef _EXT_ISO_H_
#define _EXT_ISO_H_

#include "common.h"

enum {
  ISO_IMPORT_OK,              /* import succeeded */
  ISO_IMPORT_OPEN_ERROR,      /* failed to open ISO image */
  ISO_IMPORT_ROOT_ERROR,      /* failed to access root directory */
  ISO_IMPORT_DIR_ERROR,       /* failed to access a directory */
  ISO_IMPORT_INVALID_ROOT,    /* root directory is invalid */
  ISO_IMPORT_INVALID_DIR,     /* directory is invalid */
  ISO_IMPORT_UNSUPPORTED,     /* unsupported ISO format */
  ISO_IMPORT_MKDIR_ERROR,     /* failed to create directory */
  ISO_IMPORT_NO_STREAMS,      /* no streams found */
  ISO_IMPORT_EXISTS,          /* destination already exists */
  ISO_IMPORT_DEST_OPEN_ERROR, /* failed to open destination */
  ISO_IMPORT_READ_ERROR,      /* failed to read from ISO image */
  ISO_IMPORT_WRITE_ERROR,     /* failed to write to destination */
  ISO_IMPORT_CLEANUP_ERROR,   /* failed to clean up after error */
  ISO_IMPORT_UNKNOWN_ERROR    /* unknown error */
};

typedef struct {
  int copied;            /* number of files imported */
  int skipped;           /* number of files skipped */
  int variant;           /* ISO image variant detected */
  char error_path[1024]; /* path of the file that caused an error */
} iso_import_result;

int IsoImportStreams(const char *iso_path, const char *dst,
                     int replace, iso_import_result *result);

#endif /* _EXT_ISO_H_ */
