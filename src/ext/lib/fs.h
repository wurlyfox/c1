#ifndef _FS_H_
#define _FS_H_

#include "common.h"
#include "util/list.h"

#ifdef _WIN32
#include <direct.h>
#define getcwd _getcwd
#else
#include <unistd.h> // for getcwd
#endif

extern void path_append(char *path, const char *comp);
extern const char *path_tail(const char *path);
extern void path_parent(char *path, char *parent);
extern void path_basename(char *path, char *basename);
extern void path_ext(char *path, char *ext);
extern void path_trim(char *path);
extern int path_has_ext(const char *path, const char *ext);

extern char *dname_to_name(const char *dname, int is_dir);

extern int name_is_dir(const char *name);
extern int name_eq(void *a, void *b);
extern int name_cmp(void *a, void *b);

extern list_t *dir_get_names(const char *path, const char *ext);

#endif
