#include "fs.h"
#ifdef _WIN32
#include <windows.h>
#else
#include <dirent.h>
#include <strings.h>
#include <sys/stat.h>
#endif

/**
 * Append a path component to an existing path, 
 * handling "." and ".." appropriately.
 * 
 * @note The resulting path never ends with a slash.
 * 
 * @param path The path to append to.
 * @param comp The component to append.
 */
void path_append(char *path, const char *comp) {
  const char *tail;
  size_t path_len, comp_len;
  
  if (comp[0] == '.') {
    if (comp[1] == 0)
      return;
    if (comp[1] == '.') {
      tail = path_tail(path);
      path[tail - path] = 0;
      return;
    }
  }
  path_len = strlen(path);
  comp_len = strlen(comp);
  if (path_len && path[path_len-1] != '/' && path[path_len-1] != '\\')
    path[path_len++] = '/';
  memcpy(path + path_len, comp, comp_len + 1);
}

/**
 * Get the tail component of a path.
 *
 * @param path The path to get the tail of.
 * @return Pointer to the last component of the path.
 */
const char *path_tail(const char *path) {
  size_t len;
  
  len = strlen(path);
  if (len == 0)
    return path;
  if (path[len-1] == '/' || path[len-1] == '\\')
    len--;
  while (len && path[len-1] != '/' && path[len-1] != '\\') len--;
  return path + len;
}

/**
 * Get the parent directory of a path.
 *
 * @param path The path to get the parent of.
 * @param parent Buffer to store the parent directory.
 */
void path_parent(char *path, char *parent) {
  size_t len;
  const char *tail;
  
  tail = path_tail(path);
  len = tail - path;
  memcpy(parent, path, len);
  parent[len] = 0;
}

/**
 * Get the basename (last component) of a path.
 *
 * @param path The path to get the basename of.
 * @param basename Buffer to store the basename.
 */
void path_basename(char *path, char *basename) {
  const char *tail;
  
  tail = path_tail(path);
  strcpy(basename, tail);
}

/**
 * Get the extension of the last component of a path.
 *
 * @param path The path to get the extension of.
 * @param ext Buffer to store the extension.
 */
void path_ext(char *path, char *ext) {
  const char *tail, *dot; 
  
  tail = path_tail(path);
  dot = strrchr(tail, '.');
  if (dot)
    strcpy(ext, dot + 1);
  else
    ext[0] = 0;
}

/**
 * Trim trailing slashes from a path.
 *
 * @param path The path to trim.
 */
void path_trim(char *path) {
  size_t len, min;

  min = (path[0] && path[1] == ':') ? 3 : 1; /* "C:/" or "/" */
  len = strlen(path);
  while (len > min && (path[len-1] == '/' || path[len-1] == '\\'))
    path[--len] = 0;
  if (!len) {
    path[0] = '/';
    path[1] = 0;
  }
}

/**
 * Check if a path has a specific extension.
 *
 * @param path The path to check.
 * @param ext The extension to check for.
 * @return 1 if the path has the extension, 0 otherwise.
 */
int path_has_ext(const char *path, const char *ext) {
  const char *tail, *dot;

  if (ext[0] == '.')
    ext++;
  if (!ext[0])
    return 1;
  tail = path_tail(path);
  dot = strrchr(tail, '.');
#ifdef _WIN32
  return dot && !_stricmp(dot+1, ext);
#else
  return dot && !strcasecmp(dot+1, ext);
#endif
}

/**
 * Convert a directory entry name to a generic name,
 * appending a trailing slash if it is a directory.
 *
 * @param dname The directory entry name.
 * @param is_dir Non-zero if the entry is a directory.
 * @return A newly allocated string representing the generic name.
 */
char *dname_to_name(const char *dname, int is_dir) {
  size_t len;
  char *str;

  len = strlen(dname);
  str = (char*)malloc(len + 2);
  memcpy(str, dname, len);
  if (is_dir)
    str[len++] = '/';
  str[len] = 0;
  return str;
}

/**
 * Check if a name represents a directory.
 *
 * @param name The name to check.
 * @return 1 if the name represents a directory, 0 otherwise.
 */
int name_is_dir(const char *name) {
  int len;

  len = strlen(name);
  if (len == 0)
    return 0;
  if (name[len-1] == '/' || name[len-1] == '\\')
    return 1;
  return 0;
}

/**
 * Check if two [file/directory] names are equal.
 *
 * @note Equality is case-sensitive. 
 * 
 * @param a The first name.
 * @param b The second name.
 * @return 1 if the names are equal, 0 otherwise.
 */
int name_eq(void *a, void *b) {
  const char *x, *y;
  
  x = (const char*)a;
  y = (const char*)b;
  return strcmp(x, y) == 0;
}

/**
 * Compare two [file/directory] names.
 *
 * @note For usage in sorting functions; 
 *       the return value follows the convention of strcmp.
 * 
 * @param a The first name.
 * @param b The second name.
 * @return A negative value if a < b, 0 if a == b, a positive value if a > b.
 */
int name_cmp(void *a, void *b) {
  const char *x, *y;
  int x_up, y_up;
  int x_dir, y_dir;
  
  x = (const char*)a;
  y = (const char*)b;
  x_up = !strcmp(x, "../");
  y_up = !strcmp(y, "../");
  x_dir = name_is_dir(x);
  y_dir = name_is_dir(y);
  if (x_up != y_up)
    return y_up - x_up;
  if (x_dir != y_dir)
    return y_dir - x_dir;
#ifdef _WIN32
  return _stricmp(x, y);
#else
  return strcasecmp(x, y);
#endif
}

/**
 * Get the names of all files and directories in a given path, 
 * optionally filtering by extension.
 *
 * @param path The directory path to scan.
 * @param ext The extension to filter by (0 for no filtering).
 * @return A list of names of files and directories in the given path.
 */
list_t *dir_get_names(const char *path, const char *ext) {
  list_t *files;
  char tmp[2048], *name;
  int is_dir;

#ifdef _WIN32
  WIN32_FIND_DATAA data;
  HANDLE find;

  strcpy(tmp, path);
  path_append(tmp, "*");
  find = FindFirstFileA(tmp, &data);
  if (find == INVALID_HANDLE_VALUE)
    return list_new();
  files = list_new();
  do {
    if (!strcmp(data.cFileName, "."))
      continue;
    is_dir = !!(data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY);
    if (!is_dir && ext && !path_has_ext(data.cFileName, ext))
      continue;
    name = dname_to_name(data.cFileName, is_dir);
    list_append(files, name);
  } while (FindNextFileA(find, &data));
  FindClose(find);
#else
  DIR *dir;
  struct dirent *entry;
  struct stat st;

  dir = opendir(path);
  if (!dir)
    return list_new();
  files = list_new();
  while ((entry = readdir(dir))) {
    if (!strcmp(entry->d_name, "."))
      continue;
    strcpy(tmp, path);
    path_append(tmp, entry->d_name);
    if (stat(tmp, &st))
      continue;
    is_dir = S_ISDIR(st.st_mode);
    if (!is_dir && ext && !path_has_ext(entry->d_name, ext))
      continue;
    name = dname_to_name(entry->d_name, is_dir);
    list_append(files, name);
  }
  closedir(dir);
#endif
  return files;
}
