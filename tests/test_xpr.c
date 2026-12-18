#include "check.h"
#include "xbe.h"
#include "xpr.h"

static void snapshot_titled_image(void)
{
    size_t len;
    uint8_t *xbe = read_fixture("titled.xbe", &len);
    struct xbe_info info;
    CHECK(xbe_parse(xbe, 0x400, &info) == XBE_OK);
    const uint8_t *xpr = xbe + info.title_image.span.offset;
    size_t xpr_len = info.title_image.span.size;

    struct xpr_size size;
    CHECK(xpr_size(xpr, xpr_len, &size) == XPR_OK);
    CHECK_EQ_U64(size.width, 8);
    CHECK_EQ_U64(size.height, 4);

    uint32_t pixels[8 * 4];
    CHECK(xpr_decode(xpr, xpr_len, pixels, 8 * 4) == XPR_OK);

    char text[1024];
    int n = 0;
    for (int y = 0; y < 4; y++) {
        for (int x = 0; x < 8; x++) {
            n += snprintf(text + n, sizeof(text) - n, "%08X%c", (unsigned)pixels[y * 8 + x],
                          x == 7 ? '\n' : ' ');
        }
    }
    check_snapshot("titled_image", text);
    free(xbe);
}

static void rejects_bad_input(void)
{
    size_t len;
    uint8_t *xbe = read_fixture("titled.xbe", &len);
    uint8_t *xpr = xbe + 0x1000;
    size_t xpr_len = len - 0x1000;
    struct xpr_size size;
    uint32_t pixels[32];

    CHECK(xpr_size(xpr, 8, &size) == XPR_ERR_TRUNCATED);
    CHECK(xpr_decode(xpr, xpr_len - 1, pixels, 32) == XPR_ERR_TRUNCATED);
    CHECK(xpr_decode(xpr, xpr_len, pixels, 31) == XPR_ERR_CAPACITY);

    xpr[0x19] = 0x06; /* Swizzled A8R8G8B8, not supported. */
    CHECK(xpr_size(xpr, xpr_len, &size) == XPR_ERR_FORMAT);
    xpr[0x19] = 0x0C;

    xpr[3] = '1';
    CHECK(xpr_size(xpr, xpr_len, &size) == XPR_ERR_MAGIC);
    free(xbe);
}

void test_xpr(void)
{
    snapshot_titled_image();
    rejects_bad_input();
}
