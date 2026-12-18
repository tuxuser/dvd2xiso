#include "check.h"
#include "xdvdfs.h"

void test_xdvdfs(void)
{
    static uint8_t sector[XDVDFS_SECTOR_SIZE];
    memcpy(sector, "MICROSOFT*XBOX*MEDIA", 20);
    memcpy(sector + 0x7EC, "MICROSOFT*XBOX*MEDIA", 20);
    CHECK(xdvdfs_is_volume_descriptor(sector));

    sector[0x7EC] = 'm';
    CHECK(!xdvdfs_is_volume_descriptor(sector));
}
