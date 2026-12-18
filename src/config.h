#ifndef CONFIG_H
#define CONFIG_H

#include <stdbool.h>
#include <stddef.h>

#include "path.h"

#define CONFIG_PATH_MAX PATH_MAX_LEN

enum config_error {
    CONFIG_OK,
    CONFIG_ERR_SYNTAX,
    CONFIG_ERR_MISSING_ROOT,
    CONFIG_ERR_TOO_LONG,
    CONFIG_ERR_BAD_MODE,
};

enum output_mode {
    /* Directory tables and files packed together. */
    OUTPUT_REBUILT,
    /* The whole game partition, sector for sector. */
    OUTPUT_FULL,
};

struct config {
    /* Folder that receives one sub-folder per ripped game. */
    char root[CONFIG_PATH_MAX];
    enum output_mode mode;
};

/* Text larger than any formatted configuration. */
#define CONFIG_TEXT_MAX (CONFIG_PATH_MAX + 64)

const char *config_error_name(enum config_error err);
const char *config_mode_name(enum output_mode mode);
enum config_error config_parse(const char *text, struct config *out);
bool config_format(const struct config *cfg, char *out, size_t cap);

#endif
