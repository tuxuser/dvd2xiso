#ifndef FS_H
#define FS_H

#include <stdbool.h>

/* Accepts a bare drive ("E:") or a folder path without a trailing separator. */
bool fs_dir_exists(const char *path);

#endif
