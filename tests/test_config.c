#include "check.h"
#include "config.h"

void test_config(void)
{
    struct config cfg;
    CHECK(config_parse("root=F:\\Games\\Rips\r\n", &cfg) == CONFIG_OK);
    CHECK_EQ_STR(cfg.root, "F:\\Games\\Rips");
    /* Files written before the mode setting existed get the default. */
    CHECK(cfg.mode == OUTPUT_REBUILT);

    CHECK(config_parse("root=E:\\ISO\nmode=full\n", &cfg) == CONFIG_OK);
    CHECK(cfg.mode == OUTPUT_FULL);
    CHECK(config_parse("mode=rebuilt\nroot=E:\\ISO\n", &cfg) == CONFIG_OK);
    CHECK(cfg.mode == OUTPUT_REBUILT);
    CHECK(config_parse("root=E:\\ISO\nmode=tiny\n", &cfg) == CONFIG_ERR_BAD_MODE);

    CHECK(config_parse("# comment\n\nroot=E:\\ISO", &cfg) == CONFIG_OK);
    CHECK_EQ_STR(cfg.root, "E:\\ISO");

    CHECK(config_parse("", &cfg) == CONFIG_ERR_MISSING_ROOT);
    CHECK(config_parse("root=\n", &cfg) == CONFIG_ERR_MISSING_ROOT);
    CHECK(config_parse("colour=blue\n", &cfg) == CONFIG_ERR_SYNTAX);

    char long_line[CONFIG_PATH_MAX + 16] = "root=E:\\";
    memset(long_line + 8, 'a', CONFIG_PATH_MAX);
    long_line[8 + CONFIG_PATH_MAX] = '\0';
    CHECK(config_parse(long_line, &cfg) == CONFIG_ERR_TOO_LONG);

    char text[CONFIG_PATH_MAX + 16];
    strcpy(cfg.root, "G:\\Backup");
    cfg.mode = OUTPUT_FULL;
    CHECK(config_format(&cfg, text, sizeof(text)));
    CHECK_EQ_STR(text, "root=G:\\Backup\r\nmode=full\r\n");

    struct config again;
    CHECK(config_parse(text, &again) == CONFIG_OK);
    CHECK_EQ_STR(again.root, cfg.root);
    CHECK(again.mode == OUTPUT_FULL);
}
