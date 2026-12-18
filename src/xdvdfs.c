#include "xdvdfs.h"

#include <string.h>

static const char MAGIC[] = "MICROSOFT*XBOX*MEDIA";
#define MAGIC_LEN (sizeof(MAGIC) - 1)
#define TRAILER_OFFSET 0x7EC

bool xdvdfs_is_volume_descriptor(const uint8_t sector[XDVDFS_SECTOR_SIZE])
{
    return memcmp(sector, MAGIC, MAGIC_LEN) == 0 && memcmp(sector + TRAILER_OFFSET, MAGIC, MAGIC_LEN) == 0;
}
