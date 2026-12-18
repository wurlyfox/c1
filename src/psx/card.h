#ifndef _CARD_H_
#define _CARD_H_

#include "common.h"
#include <LIBAPI.H>
#include <KERNEL.H>

#define CARD_FLAG_PENDING_IO     1
#define CARD_FLAG_ERROR          2
#define CARD_FLAG_CHECK_NEEDED   4
#define CARD_FLAG_CHECKING       8
#define CARD_FLAG_NEW_DEVICE     0x10
#define CARD_FLAG_CLEAR_COMPLETE 0x20 
#define CARD_FLAGS_BUSY          0xD

#define CARD_CREATE_BLOCKS_SHIFT 16

typedef union {
  uint32_t value;
  struct {
    uint32_t loaded:1;
    uint32_t image_count:2;
    uint32_t has_progress:1;
    uint32_t progress_read_error:1;
    uint32_t progress:27;
  };
  struct {
    uint32_t :17;
    uint32_t damaged_header:1;
    uint32_t :14;
  };
} card_partinfo;

typedef enum {
  CARD_STATE_POLL_EVENTS,
  CARD_STATE_LOAD_DIRECTORY,
  CARD_STATE_READ_GLOBALS,
  CARD_STATE_FORMAT,
  CARD_STATE_CHECK,
  CARD_STATE_READ_IMAGES,
  CARD_STATE_WRITE_PREPARE,
  CARD_STATE_WRITE_CREATE,
  CARD_STATE_WRITE_DATA
} card_state;

typedef enum {
  CARD_EVENT_NONE = -1,
  CARD_EVENT_END_IO = 0,
  CARD_EVENT_ERROR = 1,
  CARD_EVENT_TIMEOUT = 2,
  CARD_EVENT_NEW_DEVICE = 3
} card_event;

typedef enum {
  CARD_REQUEST_ACCEPTED,
  CARD_REQUEST_FAILED
} card_request_result;

typedef struct {
  int is_949;
  int image_count;
  int entry_idx; /* directory entry index */
  char name[64];
} card_part;

typedef struct {
  int state;
  int flags;
  int part_count;
  int idx;
  int retry_limit;
  int retry_count;
  int state_entry_pending;
  int empty_dir_count;
  int entry_count;
  int entry_idx;
  card_part parts[15];
  struct DIRENTRY entries[16];  /* 0x49C, 0x127 */
} card_struct;

typedef struct {
  char header[4];
  char name[64];
  char reserved[28];
  uint16_t clut[16];
} card_header;

typedef uint16_t card_image[8*8];

typedef struct {
  uint32_t progress;
  int _level_count;
  int _init_life_count;
  uint32_t _dword_8006190C;
  int _mono;
  uint32_t _sfx_vol;
  uint32_t _mus_vol;
  uint32_t _item_pool1;
  uint32_t _item_pool2;
  uint32_t unk;
  uint32_t unused[21];
  uint32_t checksum;
} card_globals;

typedef struct {
  int *fd;
  int *is_new;
  char *name;
  card_header header;
  card_image images[3];
  card_globals globals;
} card_file;

typedef union {
  card_header header;
  card_image image;
  card_globals globals;
} card_block;

extern void CardInit(void);
extern int CardKill(void);
extern int CardUpdate(void);
extern int CardAlloc(void);
extern int CardFree(void);
extern int CardInvalidateFilename(void);

#endif /* _CARD_H_ */