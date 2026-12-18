#include "check.h"
#include "xbe.h"
#include "xpr.h"

static uint32_t rd32(const uint8_t *p)
{
    return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}

/* Flags of the last section, where the title image is inserted. */
static uint32_t last_section_flags(const uint8_t *xbe)
{
    uint32_t base = rd32(xbe + 0x104), count = rd32(xbe + 0x11C), table = rd32(xbe + 0x120) - base;
    return rd32(xbe + table + (count - 1) * 0x38);
}

static const uint8_t *at_va(const uint8_t *xbe, uint32_t va)
{
    return xbe + (va - rd32(xbe + 0x104));
}

/* Header data reached through a pointer must be the same in both files. */
static void same_target(const uint8_t *a, const uint8_t *b, uint32_t field, size_t len)
{
    uint32_t va = rd32(a + field), vb = rd32(b + field);
    CHECK((va == 0) == (vb == 0));
    if (va && vb)
        CHECK(memcmp(at_va(a, va), at_va(b, vb), len) == 0);
}

/* Dashboards expect the section headers right after the certificate, and
 * every other header pointer must still reach the same data. */
static void header_layout_matches_original(void)
{
    size_t len_a, len_b;
    uint8_t *a = read_fixture("hello.xbe", &len_a);
    uint8_t *b = read_fixture("../out/hello_icon.xbe", &len_b);

    uint32_t cert = rd32(b + 0x118);
    CHECK_EQ_U64(rd32(b + 0x120), cert + rd32(at_va(b, cert)));
    CHECK_EQ_U64(rd32(b + 0x11C), rd32(a + 0x11C) + 1);

    same_target(a, b, 0x14C, 32);                        /* debug path */
    same_target(a, b, 0x150, 8);                         /* debug file name */
    same_target(a, b, 0x154, 16);                        /* debug file name, UTF-16 */
    same_target(a, b, 0x164, 16 * rd32(a + 0x160));      /* library versions */
    same_target(a, b, 0x168, 16);                        /* kernel library version */
    same_target(a, b, 0x16C, 16);                        /* XAPI library version */
    same_target(a, b, 0x170, rd32(a + 0x174));           /* logo bitmap */

    for (uint32_t i = 0; i < rd32(a + 0x11C); i++) {
        const uint8_t *sa = at_va(a, rd32(a + 0x120)) + i * 0x38;
        const uint8_t *sb = at_va(b, rd32(b + 0x120)) + i * 0x38;
        CHECK(memcmp(sa, sb, 0x14) == 0);
        CHECK(strcmp((const char *)at_va(a, rd32(sa + 0x14)), (const char *)at_va(b, rd32(sb + 0x14))) == 0);
        CHECK(memcmp(at_va(a, rd32(sa + 0x1C)), at_va(b, rd32(sb + 0x1C)), 2) == 0);
    }
    free(a);
    free(b);
}

/* hello.xbe after tools/add_title_image.py inserted assets/title_image.xpr
 * and tools/set_title_id.py set its title ID. */
void test_title_image(void)
{
    size_t len;
    uint8_t *xbe = read_fixture("../out/hello_icon.xbe", &len);

    size_t headers_size;
    CHECK(xbe_headers_size(xbe, len, &headers_size) == XBE_OK);
    struct xbe_info info;
    CHECK(xbe_parse(xbe, headers_size, &info) == XBE_OK);
    CHECK(info.title_image.present);
    CHECK((uint64_t)info.title_image.span.offset + info.title_image.span.size <= len);

    const uint8_t *xpr = xbe + info.title_image.span.offset;
    struct xpr_size size;
    CHECK(xpr_size(xpr, info.title_image.span.size, &size) == XPR_OK);
    static uint32_t pixels[128 * 128];
    CHECK(xpr_decode(xpr, info.title_image.span.size, pixels, 128 * 128) == XPR_OK);

    char text[4096];
    int n = snprintf(text, sizeof(text),
                     "headers_size=0x%zx\ntitle=\"%s\"\ntitle_id=%08X\nimage offset=0x%x size=0x%x %ux%u flags=0x%x\n",
                     headers_size, info.title, (unsigned)info.title_id.value, (unsigned)info.title_image.span.offset,
                     (unsigned)info.title_image.span.size, (unsigned)size.width, (unsigned)size.height,
                     (unsigned)last_section_flags(xbe));
    static const char shades[] = " .:-=+*#%@";
    for (int y = 0; y < 128; y += 8) {
        for (int x = 0; x < 128; x += 4) {
            uint32_t p = pixels[y * 128 + x];
            uint32_t luma = ((p >> 16 & 0xFF) * 3 + (p >> 8 & 0xFF) * 6 + (p & 0xFF)) / 10;
            text[n++] = (p >> 24) < 128 ? '~' : shades[luma * 9 / 255];
        }
        text[n++] = '\n';
    }
    text[n] = '\0';
    check_snapshot("hello_icon", text);
    free(xbe);
    header_layout_matches_original();
}
