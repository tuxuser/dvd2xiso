#include "config.h"

#include <stdio.h>
#include <string.h>

static const char ROOT_KEY[] = "root=";
static const char MODE_KEY[] = "mode=";
static const char *const MODE_NAMES[] = {
    [OUTPUT_REBUILT] = "rebuilt",
    [OUTPUT_FULL] = "full",
};

const char *config_error_name(enum config_error err)
{
    switch (err) {
    case CONFIG_OK:
        return "no error";
    case CONFIG_ERR_SYNTAX:
        return "unknown setting";
    case CONFIG_ERR_MISSING_ROOT:
        return "no root folder";
    case CONFIG_ERR_TOO_LONG:
        return "path too long";
    case CONFIG_ERR_BAD_MODE:
        return "unknown output mode";
    }
    return "unknown";
}

const char *config_mode_name(enum output_mode mode)
{
    return MODE_NAMES[mode];
}

static bool has_key(const char *line, size_t len, const char *key)
{
    size_t key_len = strlen(key);
    return len >= key_len && memcmp(line, key, key_len) == 0;
}

static bool parse_mode(const char *value, size_t len, enum output_mode *out)
{
    for (size_t i = 0; i < sizeof(MODE_NAMES) / sizeof(MODE_NAMES[0]); i++) {
        if (strlen(MODE_NAMES[i]) == len && memcmp(value, MODE_NAMES[i], len) == 0) {
            *out = (enum output_mode)i;
            return true;
        }
    }
    return false;
}

enum config_error config_parse(const char *text, struct config *out)
{
    bool have_root = false;
    /* The recommended output when the file does not name one. */
    out->mode = OUTPUT_REBUILT;
    while (*text) {
        size_t len = strcspn(text, "\r\n");
        const char *line = text;
        text += len;
        text += strspn(text, "\r\n");

        if (len == 0 || line[0] == '#')
            continue;
        if (has_key(line, len, MODE_KEY)) {
            size_t key_len = sizeof(MODE_KEY) - 1;
            if (!parse_mode(line + key_len, len - key_len, &out->mode))
                return CONFIG_ERR_BAD_MODE;
            continue;
        }
        if (!has_key(line, len, ROOT_KEY))
            return CONFIG_ERR_SYNTAX;
        size_t key_len = sizeof(ROOT_KEY) - 1;
        size_t value_len = len - key_len;
        if (value_len >= sizeof(out->root))
            return CONFIG_ERR_TOO_LONG;
        memcpy(out->root, line + key_len, value_len);
        out->root[value_len] = '\0';
        have_root = value_len > 0;
    }
    return have_root ? CONFIG_OK : CONFIG_ERR_MISSING_ROOT;
}

bool config_format(const struct config *cfg, char *out, size_t cap)
{
    int n = snprintf(out, cap, "%s%s\r\n%s%s\r\n", ROOT_KEY, cfg->root, MODE_KEY, MODE_NAMES[cfg->mode]);
    return n >= 0 && (size_t)n < cap;
}
