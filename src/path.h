#ifndef PATH_H
#define PATH_H

#include <stdbool.h>
#include <stddef.h>

#define PATH_MAX_LEN 240

/* Drive-letter paths without a trailing separator: "E:", "E:\Games". */

/* Removes the last component. Returns false at the drive root. */
bool path_parent(char *path);

/* Appends a component. Returns false, leaving path unchanged, when it does
 * not fit in cap. */
bool path_join(char *path, size_t cap, const char *name);

#endif
