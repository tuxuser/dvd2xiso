#include "check.h"
#include "xbe.h"

static void snapshot_fixture(const char *fixture)
{
    size_t len;
    uint8_t *buf = read_fixture(fixture, &len);

    size_t headers_size = 0;
    CHECK(xbe_headers_size(buf, len, &headers_size) == XBE_OK);

    struct xbe_info info;
    enum xbe_error err = xbe_parse(buf, headers_size, &info);

    char text[512];
    int n = snprintf(text, sizeof(text), "error=%d\nheaders_size=0x%zx\ntitle_id=%08X\ntitle=\"%s\"\n",
                     (int)err, headers_size, (unsigned)info.title_id.value, info.title);
    if (info.title_image.present) {
        snprintf(text + n, sizeof(text) - n, "title_image offset=0x%x size=0x%x\n",
                 (unsigned)info.title_image.span.offset, (unsigned)info.title_image.span.size);
    } else {
        snprintf(text + n, sizeof(text) - n, "title_image absent\n");
    }
    check_snapshot(fixture, text);
    free(buf);
}

static void rejects_bad_input(void)
{
    size_t len;
    uint8_t *buf = read_fixture("titled.xbe", &len);
    size_t headers_size;
    struct xbe_info info;

    CHECK(xbe_headers_size(buf, 0x100, &headers_size) == XBE_ERR_TRUNCATED);
    CHECK(xbe_parse(buf, 0x200, &info) == XBE_ERR_TRUNCATED);

    buf[0] = 'Q';
    CHECK(xbe_headers_size(buf, len, &headers_size) == XBE_ERR_MAGIC);
    buf[0] = 'X';

    /* Certificate address before the image base. */
    uint8_t saved = buf[0x11A];
    buf[0x11A] = 0x00;
    CHECK(xbe_parse(buf, 0x400, &info) == XBE_ERR_RANGE);
    buf[0x11A] = saved;

    /* Section name pointer outside the headers. */
    buf[0x317] = 0x7F;
    CHECK(xbe_parse(buf, 0x400, &info) == XBE_ERR_RANGE);
    free(buf);
}

void test_xbe(void)
{
    snapshot_fixture("hello.xbe");
    snapshot_fixture("titled.xbe");
    rejects_bad_input();
}
