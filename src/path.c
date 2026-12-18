#include "path.h"

#include <string.h>

bool path_parent(char *path)
{
    char *sep = strrchr(path, '\\');
    if (!sep)
        return false;
    *sep = '\0';
    return true;
}

bool path_join(char *path, size_t cap, const char *name)
{
    size_t len = strlen(path), add = strlen(name);
    if (len + 1 + add + 1 > cap)
        return false;
    path[len] = '\\';
    memcpy(path + len + 1, name, add + 1);
    return true;
}
