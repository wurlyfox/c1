
#include "card.h"
#include "globals.h"
#include "level.h"
#include "gfx.h"
#include "math.h"
#include "r3000a.h"
#include <LIBMCRD.H>
#include <LIBETC.H>
#include <SYS/FCNTL.H>

/* forward declarations */
void CardPollEvents(void);
int CardCheck(void);
int CardLoad(void);
int CardPartReadImages(void);
int CardDecodeName(card_header *header);
int CardPartWrite(int state);
void CardSaveGlobals(card_globals *saved);
uint32_t CardChecksum(char *buf, int len);
int CardPartRead(void);
void CardFormat(void);
int CardSetRetryLimit(int bound);
int CardRetryLimitReached(void);
int CardPollSoftEvent(void);
void CardResetSoftEvent(void);
int CardWaitHardEvent(void);
void CardResetHardEvent(void);
int CardPartNameIs949(const char *name);
int CardCountFiles(char *name, struct DIRENTRY *entry);
void CardSortEntries(struct DIRENTRY *entries, int count);
void CardClose(int *fd);
void CardUppercaseName(char *str);
int CardRequestLoad(void);
int CardResetParts(uint32_t flags);
void CardSetEmptyPartNames(void);
int CardSetFlags(uint32_t flags);
int CardClearFlags(uint32_t flags);
int CardSetState(int state);
int CardGetState(void);
int CardGetFlags(void);
int CardTestRead(int chan);

extern void sub_8001A850(int op, uint8_t *icon, int idx, uint8_t *clut, uint8_t *image);
extern void InitCARD2(long);
extern long StartCARD2(void);
extern long StopCARD2(void);
extern struct DIRENTRY *firstfile2(const char *name, struct DIRENTRY *entry);

/* .data */
const uint8_t sjis_map[38][2] = { /* 80053890 */
  { ' ', 0x40 }, { '!', 0x49 }, { '"', 0x68 }, { '#', 0x94 },
  { '$', 0x90 }, { '%', 0x93 }, { '&', 0x95 }, {'\'', 0x66 },
  { '(', 0x69 }, { ')', 0x6A }, { '*', 0x96 }, { '+', 0x7B },
  { ',', 0x43 }, { '-', 0x7C }, { '.', 0x44 }, { '/', 0x5E },
  { ':', 0x46 }, { ';', 0x47 }, { '<', 0x71 }, { '=', 0x81 },
  { '>', 0x72 }, { '?', 0x48 }, { '@', 0x97 }, { '[', 0x6D },
  {'\\', 0x8F }, { ']', 0x6E }, { '^', 0x4F }, { '_', 0x51 },
  { '`', 0x65 }, { '{', 0x6F }, { '|', 0x62 }, { '}', 0x70 },
  { '~', 0x50 }, { ',', 0x41 }, { '-', 0x5B }, {0x00, 0x40 },
  {0xFF, 0xFF }, {0x00, 0x00 }
};
/* .sdata */
card_struct *card        =  0; /* 80056564; gp[0x5A] */
int card_new_device      =  1; /* 80056568; gp[0x5B] */
uint32_t prev_card_flags = -1; /* 8005656C; gp[0x5C] */
int prev_card_state      = -1; /* 80056570; gp[0x5D] */
/* .sbss */
uint32_t save_id;              /* 8005668C; gp[0xA4] */
int file_is_new;               /* 80056690; gp[0xA5] */
long edesc_s_end_io;           /* 800566C4; gp[0xB2] */
long edesc_s_error;            /* 800566C8; gp[0xB3] */
long edesc_s_timeout;          /* 800566CC; gp[0xB4] */
long edesc_s_newdev;           /* 800566D0; gp[0xB5] */
long edesc_h_end_io;           /* 800566EC; gp[0xBC] */
long edesc_h_error;            /* 800566F0; gp[0xBD] */
long edesc_h_timeout;          /* 800566F8; gp[0xBF] */
long edesc_h_newdev;           /* 800566FC; gp[0xC0] */
/* .bss */
char card_filename[24];        /* 8005703C */

extern uint32_t ticks_elapsed;

/* inline functions that should exist but don't */
static inline int CardOpen(card_file *file, char *filename, int flags, void (*on_error)(card_file*)) {
  int i, fd;

  for (i=0;i<3;i++) {
    fd = open(filename, flags);
    if (fd >= 0) {
      *file->fd = fd;
      return 1;
    }
  }
  on_error(file);
  return 0;
}

static inline int CardRead(card_file *file, uint8_t *buf, int count, void (*on_error)(card_file*)) {
  int i, ii, res;

  for (i=0;i<count;i++) {
    for (ii=0;ii<3;ii++) {
      res = read(*file->fd, buf+(i*128), 128);
      if (res == 128)
        break;
    }
    if (ii >= 3) {
      on_error(file);
      return 0;
    }
  }
  return 1;
}

static inline int CardWrite(card_file *file, uint8_t *buf, int count, void (*on_error)(card_file*)) {
  int i, ii, res;

  for (i=0;i<count;i++) {
    for (ii=0;ii<3;ii++) {
      res = write(*file->fd, buf+(i*128), 128);
      if (res == 128)
        break;
    }
    if (ii >= 3) {
      on_error(file);
      return 0;
    }
  }
  return 1;
}

static inline int CardErase(card_file *file, void (*on_error)(card_file*)) {
  int i, res;

  VSync(20);
  for (i=0;i<3;i++) {
    res = erase(file->name);
    VSync(20);
    if (res == 1)
      break;
  }
  if (i>=3) {
    on_error(file);
    return 0;
  }
  return 1;
}

/* main card state dispatcher */
//----- (8003A94C) --------------------------------------------------------
int CardUpdate() {
  uint32_t flags;
  int state;

  flags = CardGetFlags();
  if (flags != prev_card_flags) {
    prev_card_flags = flags;
    // nullsub_3();
  }
  state = CardGetState();
  if (state != prev_card_state) {
    prev_card_state = state;
    // nullsub_4();
  }
  switch (state) {
  case CARD_STATE_POLL_EVENTS: /* poll events */
    CardPollEvents();
    break;
  case CARD_STATE_LOAD_DIRECTORY: /* sort files and begin reading images */
    CardLoad();
    break;
  case CARD_STATE_READ_GLOBALS: /* read gool globals from file */
    CardPartRead();
    break;
  case CARD_STATE_FORMAT: /* format card */
    CardFormat();
    break;
  case CARD_STATE_CHECK: /* test read */
    CardCheck(); 
    break;
  case CARD_STATE_READ_IMAGES: /* read file image blocks */
    CardPartReadImages();
    break;
  case CARD_STATE_WRITE_PREPARE:
  case CARD_STATE_WRITE_CREATE:
  case CARD_STATE_WRITE_DATA: /* write file */
    CardPartWrite(state);
    break;
  default:
    break;
  }
  card_flags_ro = CardGetFlags();
  card_part_count_ro = card->part_count;
  return card->part_count;
}

/* poll for card events
   updating state and status accordingly */
//----- (8003AA7C) --------------------------------------------------------
void CardPollEvents() {
  int res;

  if (card->state_entry_pending) {
    card->state_entry_pending = 0;
    _card_info(0);
  }
  res = CardPollSoftEvent(); /* poll for soft events */
  if (res == CARD_EVENT_NONE) { /* no event? */
    return;
  }
  else if (res == CARD_EVENT_END_IO) { /* soft end i/o event? */
    if (!(CardGetFlags() & CARD_FLAG_CHECK_NEEDED)) { /* check not needed? */
      CardSetState(CARD_STATE_POLL_EVENTS); /* return to polling events state */
      return;
    }
  }
  else if (res == CARD_EVENT_ERROR) { /* soft error event? */
    CardSetState(CARD_STATE_POLL_EVENTS); /* return to polling events state */
    CardSetFlags(CARD_FLAG_ERROR); /* indicate an error occurred */
    return;
  }
  if (res == CARD_EVENT_END_IO || res == CARD_EVENT_NEW_DEVICE) { /* soft end i/o and flag 3 set, or new device? */
    CardResetHardEvent(); /* restore hard event state to EvStACTIVE if event occurred */
    _card_clear(0);
    if (CardWaitHardEvent() == CARD_EVENT_END_IO) { /* i/o ended successfully and not interrupted by any other events? */
      CardClearFlags(CARD_FLAG_ERROR | CARD_FLAG_CHECK_NEEDED); /* clear error and check needed flags */
      CardSetFlags(CARD_FLAG_CHECKING | CARD_FLAG_NEW_DEVICE | CARD_FLAG_CLEAR_COMPLETE); 
      CardSetState(CARD_STATE_CHECK); /* change to check state */
      CardSetRetryLimit(150); /* set maximum retry limit for the check */
      CardResetParts(0); /* clear number of parts, retry counter, and zero partinfos */
      return;
    }
  }
  /* soft end i/o and flag 3 set or new device and above i/o not finished yet and interrupted by another event
     or timeout */
  CardSetState(CARD_STATE_POLL_EVENTS);
  CardSetFlags(CARD_FLAG_CHECK_NEEDED); /* check was interrupted; need to redo it */
  CardClearFlags(CARD_FLAG_CHECKING); /* stopped checking at the moment */
  CardResetParts(0); /* clear number of parts, retry counter, and zero partinfos */
}

/* check the card for read errors and consistency */
//----- (8003ABA4) --------------------------------------------------------
int CardCheck() {
  card->state_entry_pending = 0;
  if (CardTestRead(0) == 1) { /* can read with no error? i.e. check completed successfully? */
    CardClearFlags(CARD_FLAG_ERROR | CARD_FLAG_CHECKING); /* no errors, done checking */
    CardSetState(CARD_STATE_POLL_EVENTS); /* return to polling events state */
    CardRequestLoad(); 
    return 1;
  }
  else if (CardRetryLimitReached()) { /* else error occured; check if retry limit reached */
    CardResetParts(0); /* reset part count, retry counter, and partinfos */
    CardClearFlags(CARD_FLAG_ERROR | CARD_FLAG_CHECK_NEEDED); /* clear error and check needed flags */
    CardSetFlags(CARD_FLAG_CHECKING); /* check will be redone, so status is still 'checking' */
    CardSetState(CARD_STATE_POLL_EVENTS); /* return to polling events state */
    return 1;
  }
  return 0; /* else return error, we need to retry */
}

/* load directory entries from the card */
//----- (8003AC2C) --------------------------------------------------------
int CardLoad() {
  int res, count;

  if (card->state_entry_pending) {
    card->state_entry_pending = 0;
    CardResetSoftEvent();
    _card_load(0);
  }
  res = CardPollSoftEvent();
  if (res < CARD_EVENT_END_IO || res > CARD_EVENT_NEW_DEVICE) { return 0; } /* return if invalid event */
  if (res == CARD_EVENT_END_IO) { /* soft end i/o event? */
    /* count the number of files beginning with the dir entry name */
    count = CardCountFiles("bu00:", &card->entries[0]);
    /* sort the files into a contiguous group */
    CardSortEntries(&card->entries[0], count);
    if (count > 0 || ++card->empty_dir_count > 10) {
      CardClearFlags(CARD_FLAG_ERROR); /* clear the error flag */
      CardSetEmptyPartNames(); /* set all part names to EMPTY */
      CardSetState(CARD_STATE_READ_IMAGES); /* change to read images state */
      CardSetRetryLimit(32); /* reset retry limit to 32 */
      card->part_count = 0;
      card->entry_count = count; /* set the file/direntry count */
      card->entry_idx = 0;
      return 1;
    }
  }
  /* if there were no files with the dir entry name
     or there was an error or timeout and the retry limit has not been reached */
  if (res == CARD_EVENT_END_IO 
   || ((res == CARD_EVENT_ERROR || res == CARD_EVENT_TIMEOUT) 
    && !CardRetryLimitReached())) {
    CardSetState(CARD_STATE_LOAD_DIRECTORY); /* try again; remain in load directory state and return 0 */
    return 0;
  }
  else { /* the retry limit has been reached */
    CardResetParts(CARD_FLAG_CHECK_NEEDED); /* reset parts and set check needed flag */
    CardSetFlags(CARD_FLAG_ERROR); /* set the error flag */
    CardSetState(CARD_STATE_POLL_EVENTS); /* return to polling events state */
    return 1;
  }
}

/* handle errors that occur while reading images;
   if the retry limit has been reached, set the error and check needed flags
   and return to polling events state 
   otherwise, close the file (and attempt recovery?) */
//----- (8003ADB8) --------------------------------------------------------
void CardOnReadImagesError(card_file *file) {
  if (CardRetryLimitReached()) {
    card->part_count = 0;
    CardSetFlags(CARD_FLAG_ERROR | CARD_FLAG_CHECK_NEEDED);
    CardSetState(CARD_STATE_POLL_EVENTS);
  }
  CardClose(file->fd);
}

/* handle errors that occur while writing part images;
   if the retry limit has been reached, set the error flag 
   and return to polling events state
   otherwise, close the file and attempt recovery 
   in either case, if the file was new, attempt to erase it */
//----- (8003AE08) --------------------------------------------------------
void CardOnWriteError(card_file *file) {
  int i, res;

  if (CardRetryLimitReached()) {
    CardSetFlags(CARD_FLAG_ERROR);
    CardSetState(CARD_STATE_POLL_EVENTS);
  }
  CardClose(file->fd);
  if (!*file->is_new) { return; }
  VSync(60);
  for (i=0;i<9;i++) {
    res = erase(file->name);
    VSync(20);
    if (res == 1) { break; }
  }
  if (i < 3)
    *file->is_new = 0;
}

/* handle errors that occur while reading globals;
   if the retry limit has been reached, set the error flag 
   and return to polling events state
   otherwise, close the file and attempt recovery */
//----- (8003AED8) --------------------------------------------------------
void CardOnReadError(card_file *file) {
  if (CardRetryLimitReached()) {
    CardSetFlags(CARD_FLAG_ERROR);
    CardSetState(CARD_STATE_POLL_EVENTS);
  }
  CardClose(file->fd);
}

/* read data from the card for displaying on the load screen
   includes reading part images and game progress */
//----- (8003AF24) --------------------------------------------------------
int CardPartReadImages() {
  char filename[64];
  card_file file;        // 0x258
  card_partinfo *partinfo;
  int fd;                // 0x268
  char part_str[128];        // 0x270
  struct DIRENTRY *dir_entry;
  card_part *part;
  uint8_t *image;
  int card_part_count, entry_idx, damaged, part_count;
  int i, ii, idx, res;

  fd = -1;
  file.fd = &fd;
  if (card->entry_idx >= card->entry_count) { /* invalid entry index? */
    CardClearFlags(CARD_FLAG_ERROR); 
    return CardSetState(CARD_STATE_POLL_EVENTS);
  }
  card_part_count = card->part_count;
  entry_idx = card->entry_idx;
  dir_entry = &card->entries[entry_idx];
  part = &card->parts[card_part_count];
  /* get the current dir entry/file name */
  sprintf(filename, "%s%.20s", "bu00:", dir_entry->name);
  /* open the file */
  if (!CardOpen(&file, filename, FREAD, CardOnReadImagesError))
    return 1;
  /* read the first block (header) of the file */
  if (!CardRead(&file, (uint8_t *)&file.header, 1, CardOnReadImagesError))
    return 1;
  part->is_949 = CardPartNameIs949(dir_entry->name);
  /* header with valid image count? */
  if (file.header.header[2] == 0x11
   || file.header.header[2] == 0x12
   || file.header.header[2] == 0x13) {
    part->image_count = file.header.header[2] - 16; /* subtract 16 to get the image count */
    damaged = 0;
  }
  else { /* card must be damaged */
    part->image_count = 1;
    damaged = 1;
  }
  /* set name of corresponding part for the block */
  if (damaged) {
    strcpy(part->name, "Damaged slot");
  }
  else {
    part->name[0] = 0;
    if ((uint8_t)file.header.name[0] >= 128) { /* is the name Shift-JIS? */
      CardDecodeName(&file.header); /* convert it to ASCII */
    }
    file.header.name[31] = 0; /* ensure that name is null-terminated before copying */
    strcpy(part->name, file.header.name);
  }
  /* also convert to uppercase */
  CardUppercaseName(part->name);
  /* get number of parts from the header */
  if (damaged)
    part_count=1;
  else
    part_count=(uint8_t)file.header.header[3];
  part->entry_idx = entry_idx;
  /* read the image blocks for the part if it is not damaged */
  if (!damaged) {
    if (!CardRead(&file, (uint8_t*)file.images, part->image_count, CardOnReadImagesError))
      return 1;
  }
  /* create an array of null termed strings 'PART %d of part_count', in card_str */
  for (i=0;i<part_count;i++) {
    sprintf(part_str, "PART %d OF %d", i+1, part_count);
    sub_8001A754(card_str, (card_part_count+i)*256, i ? part_str : part->name, 40);
  }
  if (!damaged) {
    /* copy the (up to, the same, 3) images for each part into their corresponding vram locations */
    for (i=0;i<part_count;i++) {
      for (ii=0;ii<3;ii++) {
        idx = (((card->part_count+i)*3)+ii)<<8;
        image = (uint8_t *)file.images[ii<part->image_count ? ii : 0];
        sub_8001A850(1, card_icon, idx, ii == 0 ? (uint8_t *)file.header.clut : 0, image);
      }
    }
  }
  partinfo = (card_partinfo*)&card_partinfos[card->part_count];
  partinfo->value = 0;
  partinfo->image_count = part->image_count;
  if (part->is_949 && !damaged) { /* is part of a scus949 save and not damaged? */
    for (i=0;i<30;i++) { /* try up to 30 times to read the save block */
      res = read(fd, (uint8_t*)&file.header, 128);
      if (res == 128)
        break;
    }
    if (i==30) { /* failed? */
      part->is_949 = 0;
      partinfo->progress_read_error = 1;
    }
    else { /* succeeded */
      partinfo->has_progress = 1;
      partinfo->progress = file.header.header[0];
    }
  }
  if (damaged)
    partinfo->damaged_header = 1;
  partinfo->loaded = 1;
  CardClose(&fd); /* and close the file */
  /* multiple parts? (and not damaged?) */
  if (!damaged && part_count > 1) {
    for (i=0;i<part_count-1;i++) { /* re-use the same partinfo for each part */
      card->parts[card->part_count+i+1] = card->parts[card->part_count];
      card_partinfos[card->part_count+i+1] = card_partinfos[card->part_count];
    }
  }
  card->entry_idx += 1;
  card->part_count += part_count;
  return 0;
}

//----- (8003B5E0) --------------------------------------------------------
int CardDecodeName(card_header *header) {
  char *src, *dst;
  uint8_t c1, c2;
  char c;
  int i, ii;

  src = header->name;
  dst = src;
  for (i=0;i<32;i++) {
    c1 = (uint8_t)src[0]; c2 = (uint8_t)src[1];
    if (c1 <= 0x80) { /* single byte ASCII */
      c = (char)c1;
      src--;
    }
    /* single byte 0xA0 = non-breaking space */
    else if (c1 == 0xA0) {
      c = ' ';
      src--;
    }
    /* 0x81** = use sjis map to decode */
    else if (c1 == 0x81) {
      c = '.';
      for (ii=0;sjis_map[ii][0]!=0xFF;ii++) {
        if (sjis_map[ii][1] == c2) {
          c = sjis_map[ii][0];
          break;
        }
      }
    }
    /* 0x82** = alphanumeric (usually) */
    else if (c1 == 0x82) {
      c = '?';
      /* 0x8260 to 0x8279 = 'A' to 'Z' = 0x41 to 0x5A
         0x824F to 0x8258 = '0' to '9' = 0x30 to 0x39
         =>
         maps to ASCII by subtracting 0x1F */
      if (c2 - 0x60 < 26 || c2 - 0x4F < 10)
        c = c2 - 0x1F;
      /* 0x8281 to 0x829A = 'a' to 'z' = 0x61 to 0x7A
         =>
         maps to ASCII by subtracting 0x20 */
      if (((c2 + 0x7F) & 0xFF) < 26)
        c = c2 - 0x20;
    }
    /* one byte half-width => replace with '?' */
    else if (((c1 + 0x5F) & 0xFF) < 0x3F) {
      src--;
      c = '?';
    }
    else
      c = '?';
    /* if c is non-ASCII, replace with space */
    if ((c & 0xFF) && ((c - 0x20) & 0xFF) >= 0x5F)
      c = ' ';
    *(dst++) = c; /* write to dest */
    if (c == 0) 
      return 0; /* stop at null terminator */
    src += 2;
  }
  return 0;
}

/* inverse of the mapping in CardDecodeName */
//----- (8003B74C) --------------------------------------------------------
void CardEncodeName(char *str, int count) {
  char buf[0x50];
  uint8_t *src;
  uint16_t *out, *dst;
  unsigned int c;
  uint8_t b[2];
  int i, ii, done;

  done = 0;
  strcpy(buf, str);
  src = (uint8_t *)buf;
  out = dst = (uint16_t *)str;
  for (i=0;i<count;i++) {
    c = *(src++);
    if (done)
      *dst = 0x8140;
    else if (c >= 'a' && c <= 'z')
      *dst = c + 0x8220;
    else if (c >= 'A' && c <= 'Z')
      *dst = c + 0x821F;
    else if (c >= '0' && c <= '9')
      *dst = c + 0x821F;
    else {
      *dst = 0x8140;
      for (ii=0;sjis_map[ii][0]!=0xFF;ii++) {
        if (sjis_map[ii][0] == c) {
          *dst = sjis_map[ii][1] | 0x8100;
          break;
        }
      }
      if (c==0) {
        *dst = 0;
        done = 1;
      }
    }
    dst++;
  }
  /* swap endianness */
  for (i=0;i<count;i++) {
    b[0] = ((uint8_t*)out)[0];
    b[1] = ((uint8_t*)out)[1];
    ((uint8_t*)out)[1] = b[0];
    ((uint8_t*)out)[0] = b[1];
    out++;
  }
}

/* write a part to the card */
//----- (8003B8B8) --------------------------------------------------------
int CardPartWrite(int state) {
  int fd;
  char filename[64], *name;
  card_part *part;
  card_file file;
  int idx, num, i;

  /* get the current part */
  if (card->part_count <= 0 || card->idx >= card->part_count)
    part = 0;
  else
    part = &card->parts[card->idx];
  /* if preparing to write, choose a new save id */
  if (state == CARD_STATE_WRITE_PREPARE) {
    save_id = randb(999999);
    file_is_new = 0;
  }
  /* set up the file struct */
  fd = -1;
  file.fd = &fd;
  file.is_new = &file_is_new;
  file.name = filename;
  /* if no current part or part is a crash part */
  if (!part || part->is_949) {
    if (state == CARD_STATE_WRITE_PREPARE) { /* preparing to write? */
      CardSetState(CARD_STATE_WRITE_CREATE); /* change to write create state */
      state = CARD_STATE_WRITE_CREATE;
    }
  }
  /* else */
  else {
    /* construct the filename for the current part */
    name = card->entries[part->entry_idx].name;
    sprintf(filename, "%s%.20s", "bu00:", name);
    if (state == CARD_STATE_WRITE_PREPARE) { /* preparing to write? */
      /* attempt to erase the current part if it exists */
      if (!CardErase(&file, CardOnWriteError))
        return 1;
      else { /* erase was successful */
        CardSetState(CARD_STATE_WRITE_CREATE); /* change to write create state */
        return 0;
      }
    }
  }
  /* no current part, part is a crash part, or not preparing to write */
  if (part && part->is_949) { /* part is a crash part? */
    /* construct the filename for the crash part */
    name = card->entries[part->entry_idx].name; 
    sprintf(filename, "%s%.20s", "bu00:", name);
  }
  else { /* part is not a crash part or does not exist */
    /* chars 12 and 13 of entry name are the minor save id */
    idx = card->entry_count-1;
    /* determine the next minor save id */
    name = card->entries[idx].name;
    if (idx >= 0 && CardPartNameIs949(name)) /* previous part has a 949 name? */
      /* extract minor save id from previous part's name and increment it */
      num = (((name[12]-'0')*10)+(name[13]-'0')) + 1;
    else /* no previous part with a 949 name */
      num = 0; /* start minor save id off at 0 */
    num = min(num, 99);
    /* construct the filename for the new part */
    sprintf(filename, "%s%s%02d%06d", "bu00:", "BASCUS-94900", num, save_id); /* bu00:BASCUS-94900mmMMMMMM; mm = minor save id, MMMMMM = major save id */
  }
  if (!part || !part->is_949) { /* no current part or part is not a crash part? */
    if (state == CARD_STATE_WRITE_CREATE) { /* creating a new part? */
      /* create the new part */
      VSync(20); /* wait for a short period before opening the file */
      /* attempt to open the file for writing */
      if (!CardOpen(&file, filename, FCREAT | (1 << CARD_CREATE_BLOCKS_SHIFT), CardOnWriteError))
        return 1;
      printf("file descriptor is %d\n", fd);
      CardClose(&fd); /* close the file descriptor; the part has been created */
      file_is_new = 1;
      return CardSetState(CARD_STATE_WRITE_DATA); /* change to write data state */
    }
  }
  else { /* part exists and is a crash part */
    if (state == CARD_STATE_WRITE_CREATE) /* creating a new part? */
      CardSetState(CARD_STATE_WRITE_DATA); /* change to write data state */
  }
  /* open the file for writing */
  if (!CardOpen(&file, filename, FWRITE, CardOnWriteError))
    return 1;
  /* initialize the file header for writing */
  memset(&file.header, 0, sizeof(file.header));
  file.header.header[0] = 'S';
  file.header.header[1] = 'C';
  file.header.header[2] = 0x13;
  file.header.header[3] = 1;
  sprintf(file.header.name, "Crash (%d%%)", percent_complete);
  CardEncodeName(file.header.name, 0x20);
  /* copy icon frames and the palette from VRAM */
  sub_8001A850(2, card_icon, 0x2D00, (uint8_t*)file.header.clut, (uint8_t*)file.images[0]);
  sub_8001A850(2, card_icon, 0x2D00, 0, (uint8_t*)file.images[1]);
  sub_8001A850(2, card_icon, 0x2E00, 0, (uint8_t*)file.images[2]);
  /* write the file header, images, and globals to the card */
  if (!CardWrite(&file, (uint8_t*)&file.header, 1, CardOnWriteError))
    return 1;
  if (!CardWrite(&file, (uint8_t*)&file.images, 3, CardOnWriteError))
    return 1;
  CardSaveGlobals(&file.globals);
  for (i=0;i<5;i++) {
    if (!CardWrite(&file, (uint8_t*)&file.globals, 1, CardOnWriteError))
      return 1;
  }
  /* close the file and reset card state */
  CardClose(&fd);
  CardClearFlags(CARD_FLAG_ERROR);
  CardSetState(CARD_STATE_POLL_EVENTS);
  CardRequestLoad();
  strcpy(card_filename, filename+5); /* skip the "bu00:" */
  return CardClearFlags(CARD_FLAG_NEW_DEVICE);
}

//----- (8003BE40) --------------------------------------------------------
void CardSaveGlobals(card_globals *saved) {
  int i;

  for (i=0;i<(int)(sizeof(card_globals)/sizeof(uint32_t));i++)
    ((uint32_t*)saved)[i] = 0;
  saved->progress = (key_count << 10) | (gem_count << 5) | level_count;
  saved->_level_count = level_count;
  saved->_init_life_count = init_life_count;
  saved->_dword_8006190C = dword_8006190C;
  saved->_mono = mono;
  saved->_sfx_vol = sfx_vol;
  saved->_mus_vol = mus_vol;
  saved->_item_pool1 = item_pool1;
  saved->_item_pool2 = item_pool2;
  saved->unk = 0;
  saved->checksum = CardChecksum((char*)saved, sizeof(card_globals));
}

//----- (8003BF34) --------------------------------------------------------
int CardLoadGlobals(card_globals *saved) {
  uint32_t checksum;

  checksum = saved->checksum;
  saved->checksum = 0;
  if (checksum != CardChecksum((char*)saved, sizeof(card_globals)))
    return 0;
  LevelResetGlobals(1);
  level_count = saved->_level_count;
  init_life_count = saved->_init_life_count;
  dword_8006190C = saved->_dword_8006190C;
  mono = saved->_mono;
  sfx_vol = saved->_sfx_vol;
  mus_vol = saved->_mus_vol;
  item_pool1 = saved->_item_pool1;
  item_pool2 = saved->_item_pool2;
  levels_unlocked = saved->_level_count;
  cur_map_level = saved->_level_count;
  return 1;
}

//----- (8003BFFC) --------------------------------------------------------
uint32_t CardChecksum(char *buf, int len) {
  uint32_t checksum;
  int i;

  checksum = 0x12345678;
  for (i=0;i<len;i++) {
    checksum += buf[i];
    checksum = (checksum << 3) | (checksum >> 29);
  }
  return checksum;
}

/* read a part from the card */
//----- (8003C038) --------------------------------------------------------
int CardPartRead() {
  int fd;
  char filename[64];
  card_part *part;
  card_file file;
  int i;

  if (card->part_count <= 0 || card->idx >= card->part_count)
    part = 0;
  else
    part = &card->parts[card->idx];
  if (!part || !part->is_949) { /* part is missing or not a 949 part? */
    CardSetFlags(CARD_FLAG_ERROR); /* set error flag */
    CardSetState(CARD_STATE_POLL_EVENTS); /* return to polling events state */
    return 0;
  }
  /* open the file for reading and writing */
  fd = -1;
  file.fd = &fd;
  file.is_new = &file_is_new;
  file.name = filename;
  sprintf(filename, "%s%s", "bu00:", card->entries[part->entry_idx].name);
  if (!CardOpen(&file, filename, FWRITE, CardOnReadError))
    return 1;
  /* read the file header, images, and globals from the card */
  if (!CardRead(&file, (uint8_t*)&file.header, 1, CardOnReadError))
    return 1;
  if (!CardRead(&file, (uint8_t*)&file.images, 3, CardOnReadError))
    return 1;
  for (i=0;i<5;i++) { /* try 5 times to read the save block and load globals from it */
    if (!CardRead(&file, (uint8_t*)&file.globals, 1, CardOnReadError))
      return 1;
    if (CardLoadGlobals(&file.globals))
      break;
  }
  if (i == 5) { /* loading globals failed? */
    if (CardRetryLimitReached()) { /* retry limit reached? */
      CardSetState(CARD_STATE_POLL_EVENTS); /* return to polling events state */
      CardSetFlags(CARD_FLAG_ERROR); /* set error flag */
    }
  }
  else
    CardSetState(CARD_STATE_POLL_EVENTS); /* return to polling events state */
  CardClose(&fd); /* close the file */
  return 1;
}

//----- (8003C358) --------------------------------------------------------
void CardFormat(void) {
  if (format("bu00:") == 1) { /* format was successful? */
    CardClearFlags(CARD_FLAG_ERROR); /* clear error flag */
    CardSetFlags(CARD_FLAG_CHECK_NEEDED); /* mark that a check is needed */
  }
  else if (CardRetryLimitReached()) { /* else has retry limit been reached? */
    CardSetFlags(CARD_FLAG_ERROR); /* set error flag */
    CardSetState(CARD_STATE_POLL_EVENTS); /* return to polling events state */
  }
}

//----- (8003C3E4) --------------------------------------------------------
int CardSetRetryLimit(int limit) {
  card->retry_count = 0;
  card->retry_limit = limit;
  return 0;
}

//----- (8003C3FC) --------------------------------------------------------
int CardRetryLimitReached() {
  return ++card->retry_count >= card->retry_limit;
}

//----- (8003C420) --------------------------------------------------------
int CardPollSoftEvent() {
  randb(999);
  if (TestEvent(edesc_s_end_io)) /* soft end i/o event? */
    return CARD_EVENT_END_IO;
  if (TestEvent(edesc_s_error)) /* soft error event? */
    return CARD_EVENT_ERROR;
  if (TestEvent(edesc_s_timeout)) /* soft timeout event? */
    return CARD_EVENT_TIMEOUT;
  if (TestEvent(edesc_s_newdev)) { /* soft new device event? */
    CardSetFlags(CARD_FLAG_NEW_DEVICE);
    return CARD_EVENT_NEW_DEVICE;
  }
  return CARD_EVENT_NONE;
}

//----- (8003C4A4) --------------------------------------------------------
int CardWaitSoftEvent() {
  int res;

  while ((res = CardPollSoftEvent()) == CARD_EVENT_NONE);
  return res;
}

//----- (8003C538) --------------------------------------------------------
void CardResetSoftEvent() {
  TestEvent(edesc_s_end_io); /* soft end i/o event? */
  TestEvent(edesc_s_error); /* soft error event? */
  TestEvent(edesc_s_timeout); /* soft timeout event? */
  TestEvent(edesc_s_newdev); /* soft new device event? */
}

static inline int CardPollHardEvent() {
  randb(999);
  if (TestEvent(edesc_h_end_io)) /* hard end i/o event? */
    return CARD_EVENT_END_IO;
  if (TestEvent(edesc_h_error)) /* hard error event? */
    return CARD_EVENT_ERROR;
  if (TestEvent(edesc_h_timeout)) /* hard timeout event? */
    return CARD_EVENT_TIMEOUT;
  if (TestEvent(edesc_h_newdev)) /* hard new device event? */
    return CARD_EVENT_NEW_DEVICE;
  return CARD_EVENT_NONE;
}

//----- (8003C608) --------------------------------------------------------
int CardWaitHardEvent() {
  int res;

  while ((res = CardPollHardEvent()) == CARD_EVENT_NONE);
  return res;
}

//----- (8003C69C) --------------------------------------------------------
void CardResetHardEvent() {
  TestEvent(edesc_h_end_io); /* hard end i/o event? */
  TestEvent(edesc_h_error); /* hard error event? */
  TestEvent(edesc_h_timeout); /* hard timeout event? */
  TestEvent(edesc_h_newdev); /* hard new device event? */
}

//----- (8003C6E4) --------------------------------------------------------
int CardPartNameIs949(const char *name) {
  return strncmp("BASCUS-94900", (char *)name, 12) == 0;
}

/* count the number of files matching the given name pattern */
//----- (8003C714) --------------------------------------------------------
int CardCountFiles(char *name, struct DIRENTRY *entry) {
  int i;
  char buf[0x80];

  strcpy(buf, name);
  strcat(buf, "*");
  if (firstfile2(buf, entry) == entry) {
    for (i=0;;i++) {
      ++entry;
      if (nextfile(entry) != entry) { break; }
    }
  }
  return min(i, 15);
}

/* sort non-game files first, then game files, alphabetically within each group */
//----- (8003C7A8) --------------------------------------------------------
void CardSortEntries(struct DIRENTRY *parts, int part_count) {
  struct DIRENTRY *part_a, *part_b;
  char buf[40] __attribute__((aligned(2)));
  int i, ii, res, res2, res3, flag;

  for (i=0;i<part_count;i++) {
    part_a = &parts[i];
    res = strncmp("BASCUS-94900", part_a->name, 12) == 0;
    for (ii=i+1;ii<part_count;ii++) {
      part_b = &parts[ii];
      res2 = strncmp("BASCUS-94900", part_b->name, 12) == 0;
      res3 = strncmp(part_a->name, part_b->name, sizeof(part_a->name)) > 0;
      flag = 0;
      if (res)
        flag = !res2 || res3; /* res && (!res2 || res3)   second does not have bascus header or does not match */
      else
        flag = !res2 && res3; /* !res && (!res2 && res3)  both do not have bascus header and do not match */
      if (flag) {
        RMemcpy(part_a, buf, sizeof(buf) / sizeof(uint16_t));
        RMemcpy(part_b, part_a, sizeof(buf) / sizeof(uint16_t));
        RMemcpy(buf, part_b, sizeof(buf) / sizeof(uint16_t));
        i--;
        break;
      }
    }
  }
}


//----- (8003C900) --------------------------------------------------------
void CardClose(int *fd) {
  if (*fd >= 0)
    close(*fd);
  *fd = -1;
}

// unreferenced
//----- (8003C944) --------------------------------------------------------
void CardWaitTicks(int ticks) {
  uint32_t stamp;

  stamp = ticks_elapsed;
  while (ticks_elapsed - stamp < (uint32_t)ticks);
}

//----- (8003C970) --------------------------------------------------------
void CardUppercaseName(char *str) {
  char c;
  for (c=*str;c;c=*(++str)) {
    if ((unsigned char)(c - 'a') < 26)
      *str = c - 32;
  }
}

/* change to load directory state when the card is not busy */
//----- (8003C9B8) --------------------------------------------------------
int CardRequestLoad() {
  if (!(CardGetFlags() & CARD_FLAGS_BUSY)) {
    CardSetState(CARD_STATE_LOAD_DIRECTORY);
    card->retry_count = 0;
    card->retry_limit = 64;
    card->empty_dir_count = 0;
    return CARD_REQUEST_ACCEPTED;
  }
  return CARD_REQUEST_FAILED;
}

//----- (8003CA04) --------------------------------------------------------
int CardResetParts(uint32_t flags) {
  int i;

  card->part_count = 0;
  card->retry_count = 0;
  for (i=0;i<15;i++)
    card_partinfos[i] = 0;
  CardSetFlags(flags);
  return 0;
}

/* copy the string EMPTY 15x delimited by null terms, into the card_str buf */
//----- (8003CA50) --------------------------------------------------------
void CardSetEmptyPartNames() {
  int i;

  for (i=0;i<15;i++) {
    sub_8001A754(card_str, i << 8, "EMPTY", 40);
  }
}

//----- (8003CAB0) --------------------------------------------------------
int CardSetFlags(uint32_t flags) {
  card->flags |= flags;
  card_flags_ro = card->flags;
  return 0;
}

//----- (8003CAD8) --------------------------------------------------------
int CardClearFlags(uint32_t flags) {
  card->flags &= ~flags;
  return 0;
}

/* change the card state and update flags accordingly */
//----- (8003CAF8) --------------------------------------------------------
int CardSetState(int state) {
  card->state = state;
  if (state == CARD_STATE_POLL_EVENTS 
   || state == CARD_STATE_LOAD_DIRECTORY 
   || state == CARD_STATE_CHECK)
    card->state_entry_pending = 1;
  if (state == CARD_STATE_POLL_EVENTS)
    card->flags &= ~CARD_FLAG_PENDING_IO;
  else {
    card->flags |= CARD_FLAG_PENDING_IO;
    card_flags_ro = card->flags;
  }
  return 0;
}

//----- (8003CB74) --------------------------------------------------------
int CardGetState() {
  return card->state;
}

//----- (8003CB88) --------------------------------------------------------
int CardGetFlags() {
  return card->flags;
}

//----- (8003CB9C) --------------------------------------------------------
void CardInit() {
  EnterCriticalSection();
  edesc_s_end_io = OpenEvent(SwCARD, EvSpIOE, EvMdNOINTR, 0);
  edesc_s_error = OpenEvent(SwCARD, EvSpERROR, EvMdNOINTR, 0);
  edesc_s_timeout = OpenEvent(SwCARD, EvSpTIMOUT, EvMdNOINTR, 0);
  edesc_s_newdev = OpenEvent(SwCARD, EvSpNEW, EvMdNOINTR, 0);
  edesc_h_end_io = OpenEvent(HwCARD, EvSpIOE, EvMdNOINTR, 0);
  edesc_h_error = OpenEvent(HwCARD, EvSpERROR, EvMdNOINTR, 0);
  edesc_h_timeout = OpenEvent(HwCARD, EvSpTIMOUT, EvMdNOINTR, 0);
  edesc_h_newdev = OpenEvent(HwCARD, EvSpNEW, EvMdNOINTR, 0);
  ExitCriticalSection();
  VSync(5);
  InitCARD2(1);
  VSync(5);
  StartCARD2();
  VSync(5);
  _bu_init();
  VSync(5);
  EnableEvent(edesc_s_end_io);
  EnableEvent(edesc_s_error);
  EnableEvent(edesc_s_timeout);
  EnableEvent(edesc_s_newdev);
  EnableEvent(edesc_h_end_io);
  EnableEvent(edesc_h_error);
  EnableEvent(edesc_h_timeout);
  EnableEvent(edesc_h_newdev);
}

//----- (8003CD3C) --------------------------------------------------------
int CardKill() {
  StopCARD2();
  return 0;
}

//----- (8003CD60) --------------------------------------------------------
void CardResetState(uint32_t flags) {
  CardResetParts(0);
  card->state = CARD_STATE_POLL_EVENTS;
  if (card->state == CARD_STATE_POLL_EVENTS) {
    card->state_entry_pending = 1;
    card->flags &= ~CARD_FLAG_PENDING_IO;
  }
  else {
    card->flags |= CARD_FLAG_PENDING_IO;
    card_flags_ro = card->flags;
  }
  card->flags = (card->flags & ~0x3F) | flags;
  card_flags_ro = card->flags;
}

//----- (8003CE20) --------------------------------------------------------
int CardAlloc() {
  card = (card_struct*)calloc(1, sizeof(card_struct));
  if (card_new_device) {
    card->flags |= CARD_FLAG_NEW_DEVICE;
    card_flags_ro = card->flags;
    sprintf(card_filename, "~inv!");
  }
  else{
    card->flags &= ~CARD_FLAG_NEW_DEVICE;
  }
  CardResetState(CARD_FLAG_CHECK_NEEDED);
  return 0;
}

//----- (8003CEA8) --------------------------------------------------------
int CardFree() {
  if (card) {
    card_new_device = !!(card->flags & CARD_FLAG_NEW_DEVICE);
    free(card);
    card = 0;
  }
  return 0;
}

//----- (8003CEF0) --------------------------------------------------------
int CardTestRead(int chan) {
  int res;
  unsigned char buf[128]; // [sp+10h] [-80h] BYREF

  bzero(buf, 128);
  CardResetHardEvent(); /* reset event states so that a new event can occur */
  _new_card(); /* disable default generation of a 'new card' event which occurs after card_read */
  _card_read(chan, 0, buf); /* read 128 bytes from block 0 */
  res = CardWaitHardEvent(); /* wait for read to complete */
  if (res != CARD_EVENT_END_IO) { return 0; } /* return fail if result is not 'io completed' */
  return (buf[0] == 'M' && buf[1] == 'C'); /* else return success if first 2 buf chars are 'M' and 'C' */
}

//----- (8003D008) --------------------------------------------------------
int CardClearFlag6() {
  card->flags &= ~CARD_FLAG_CLEAR_COMPLETE;
  return CARD_REQUEST_ACCEPTED;
}

//----- (8003D028) --------------------------------------------------------
int CardRequestWritePart(int part_idx) {
  if (card->flags & CARD_FLAGS_BUSY) {
    card->flags |= CARD_FLAG_ERROR;
    card_flags_ro = card->flags;
    return CARD_REQUEST_FAILED;
  }
  else {
    card->state = CARD_STATE_WRITE_PREPARE;
    card->flags |= CARD_FLAG_PENDING_IO;
    card->idx = part_idx;
    card->retry_limit = 32;
    card->retry_count = 0;
    card_flags_ro = card->flags;
    return CARD_REQUEST_ACCEPTED;
  }
}

//----- (8003D094) --------------------------------------------------------
int CardRequestWriteNamedPart() {
  int i, idx;

  if (card->flags & CARD_FLAGS_BUSY) {
    card->flags |= CARD_FLAG_ERROR;
    card_flags_ro = card->flags;
    return CARD_REQUEST_FAILED;
  }
  for (i=0;i<card->part_count;i++) {
    idx = card->parts[i].entry_idx;
    if (strcmp(card_filename, card->entries[idx].name) == 0)
      break;
  }
  if (i==card->part_count) {
    card->flags |= CARD_FLAG_ERROR;
    card_flags_ro = card->flags;
    return CARD_REQUEST_FAILED;
  }
  else {
    card->state = CARD_STATE_WRITE_PREPARE;
    card->flags |= CARD_FLAG_PENDING_IO;
    card->idx = i;
    card->retry_limit = 32;
    card->retry_count = 0;
    card_flags_ro = card->flags;
    return CARD_REQUEST_ACCEPTED;
  }
}

//----- (8003D1B4) --------------------------------------------------------
int CardInvalidateFilename() {
  strcpy(card_filename, "~inv!");
  return CARD_REQUEST_ACCEPTED;
}

//----- (8003D1F0) --------------------------------------------------------
int CardCheckNewDevice() {
  int res;

  if ((card && card->flags & CARD_FLAG_NEW_DEVICE) 
   || card_new_device) {
    if (strcmp(card_filename, "~inv!")) {
      CardResetSoftEvent();
      _card_info(0);
      res = CardWaitSoftEvent();
      return (res != CARD_EVENT_END_IO);
    }
  }
  return 1;
}

//----- (8003D308) --------------------------------------------------------
int CardInfoTimedOut() {
  int res;

  CardResetSoftEvent();
  _card_info(0);
  res = CardWaitSoftEvent();
  return (res == CARD_EVENT_TIMEOUT);
}

//----- (8003D3D8) --------------------------------------------------------
int CardRequestReadPart(int part_idx) {
  if (card->flags & CARD_FLAGS_BUSY) {
    card->flags |= CARD_FLAG_ERROR;
    card_flags_ro = card->flags;
    return CARD_REQUEST_FAILED;
  }
  else {
    card->state = CARD_STATE_READ_GLOBALS;
    card->flags |= CARD_FLAG_PENDING_IO;
    card->idx = part_idx;
    card->retry_limit = 32;
    card->retry_count = 0;
    card_flags_ro = card->flags;
    return CARD_REQUEST_ACCEPTED;
  }
}

//----- (8003D444) --------------------------------------------------------
int CardRequestFormat(int part_idx) {
  if (card->state != CARD_STATE_POLL_EVENTS) {
    card->flags |= CARD_FLAG_ERROR;
    card_flags_ro = card->flags;
    return CARD_REQUEST_FAILED;
  }
  else {
    card->state = CARD_STATE_FORMAT;
    card->flags |= CARD_FLAG_PENDING_IO;
    card->idx = part_idx;
    card->retry_limit = 3;
    card->retry_count = 0;
    card_flags_ro = card->flags;
    return CARD_REQUEST_ACCEPTED;
  }
}

//----- (8003D4AC) --------------------------------------------------------
int CardRequestCheck() {
  if (!card) { return CARD_REQUEST_FAILED; }
  CardResetState((card->flags & CARD_FLAG_NEW_DEVICE) | CARD_FLAG_CHECK_NEEDED); /* force check? */
  return CARD_REQUEST_ACCEPTED;
}

//----- (8003D4EC) --------------------------------------------------------
int CardControl(int op, int part_idx) {
  switch (op) {
  case 2:
    return CardClearFlag6(); /* clear flag 6 */
  case 3:
    return CardRequestWritePart(part_idx); /* write part with idx */
  case 4:
    return CardRequestReadPart(part_idx); /* read gool globals from part with idx */
  case 5:
    return CardRequestFormat(part_idx); /* format card */
  case 6:
    return CardRequestWriteNamedPart(); /* write part with name */
  case 7:
    return CardCheckNewDevice(); /* wait for soft event if new device; return 1 if not end i/o event */
  case 8:
    return CardInfoTimedOut(); /* wait for soft event; return 1 if timeout */
  case 9:
    return CardInvalidateFilename(); /* invalidate saved filename */
  case 10:
    return CardRequestCheck(); /* force check */
  default:
    return CARD_REQUEST_FAILED;
  }
}
