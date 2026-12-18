#include "xbe.h"

#include <string.h>

#define OFF_BASE_ADDRESS 0x104
#define OFF_HEADERS_SIZE 0x108
#define OFF_CERTIFICATE 0x118
#define OFF_SECTION_COUNT 0x11C
#define OFF_SECTION_HEADERS 0x120

#define CERT_TITLE_ID 0x08
#define CERT_TITLE_NAME 0x0C

#define SECTION_HEADER_SIZE 0x38
#define SECTION_RAW_ADDRESS 0x0C
#define SECTION_RAW_SIZE 0x10
#define SECTION_NAME_ADDRESS 0x14

static const char TITLE_IMAGE_SECTION[] = "$$XTIMAGE";

static uint32_t rd32(const uint8_t *p)
{
    return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}

/* Translates a virtual address inside the header region to a buffer offset
 * with at least `need` bytes available. */
static bool header_offset(uint32_t base, uint32_t va, size_t need, size_t len, size_t *out)
{
    if (va < base)
        return false;
    size_t off = va - base;
    if (off > len || len - off < need)
        return false;
    *out = off;
    return true;
}

const char *xbe_error_name(enum xbe_error err)
{
    switch (err) {
    case XBE_OK:
        return "no error";
    case XBE_ERR_TRUNCATED:
        return "truncated";
    case XBE_ERR_MAGIC:
        return "bad signature";
    case XBE_ERR_RANGE:
        return "address out of range";
    }
    return "unknown";
}

enum xbe_error xbe_headers_size(const uint8_t *buf, size_t len, size_t *out)
{
    if (len < XBE_PREFIX_SIZE)
        return XBE_ERR_TRUNCATED;
    if (memcmp(buf, "XBEH", 4) != 0)
        return XBE_ERR_MAGIC;
    *out = rd32(buf + OFF_HEADERS_SIZE);
    return XBE_OK;
}

static void copy_title(const uint8_t *utf16, char *out)
{
    int n = 0;
    for (int i = 0; i < XBE_TITLE_CHARS; i++) {
        uint16_t c = (uint16_t)(utf16[2 * i] | utf16[2 * i + 1] << 8);
        if (c == 0)
            break;
        out[n++] = (c >= 0x20 && c < 0x7F) ? (char)c : '?';
    }
    while (n > 0 && out[n - 1] == ' ')
        n--;
    out[n] = '\0';
}

static bool name_matches(const uint8_t *buf, size_t len, size_t off, const char *name)
{
    size_t n = strlen(name) + 1;
    return len - off >= n && memcmp(buf + off, name, n) == 0;
}

enum xbe_error xbe_parse(const uint8_t *buf, size_t len, struct xbe_info *out)
{
    size_t headers_size;
    enum xbe_error err = xbe_headers_size(buf, len, &headers_size);
    if (err != XBE_OK)
        return err;
    if (len < headers_size)
        return XBE_ERR_TRUNCATED;
    len = headers_size;

    memset(out, 0, sizeof(*out));
    uint32_t base = rd32(buf + OFF_BASE_ADDRESS);

    size_t cert;
    if (!header_offset(base, rd32(buf + OFF_CERTIFICATE), CERT_TITLE_NAME + 2 * XBE_TITLE_CHARS, len, &cert))
        return XBE_ERR_RANGE;
    out->title_id.value = rd32(buf + cert + CERT_TITLE_ID);
    copy_title(buf + cert + CERT_TITLE_NAME, out->title);

    uint32_t count = rd32(buf + OFF_SECTION_COUNT);
    size_t sections;
    if (count > len / SECTION_HEADER_SIZE ||
        !header_offset(base, rd32(buf + OFF_SECTION_HEADERS), (size_t)count * SECTION_HEADER_SIZE, len, &sections))
        return XBE_ERR_RANGE;

    for (uint32_t i = 0; i < count; i++) {
        const uint8_t *s = buf + sections + (size_t)i * SECTION_HEADER_SIZE;
        size_t name;
        if (!header_offset(base, rd32(s + SECTION_NAME_ADDRESS), 1, len, &name))
            return XBE_ERR_RANGE;
        if (name_matches(buf, len, name, TITLE_IMAGE_SECTION)) {
            out->title_image.present = true;
            out->title_image.span.offset = rd32(s + SECTION_RAW_ADDRESS);
            out->title_image.span.size = rd32(s + SECTION_RAW_SIZE);
        }
    }
    return XBE_OK;
}
