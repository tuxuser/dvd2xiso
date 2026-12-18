#include "fs.h"

#include <stdio.h>
#include <string.h>
#include <windows.h>

#include "path.h"

bool fs_dir_exists(const char *path)
{
    /* A bare drive needs its root separator. */
    char probe[PATH_MAX_LEN + 1];
    snprintf(probe, sizeof(probe), strlen(path) == 2 ? "%s\\" : "%s", path);
    DWORD attrs = GetFileAttributesA(probe);
    return attrs != INVALID_FILE_ATTRIBUTES && (attrs & FILE_ATTRIBUTE_DIRECTORY);
}
