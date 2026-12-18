#include "check.h"
#include "path.h"

void test_path(void)
{
    char p[PATH_MAX_LEN];

    strcpy(p, "E:\\Games\\Rips");
    CHECK(path_parent(p));
    CHECK_EQ_STR(p, "E:\\Games");
    CHECK(path_parent(p));
    CHECK_EQ_STR(p, "E:");
    CHECK(!path_parent(p));
    CHECK_EQ_STR(p, "E:");

    strcpy(p, "E:");
    CHECK(path_join(p, sizeof(p), "Games"));
    CHECK_EQ_STR(p, "E:\\Games");
    CHECK(path_join(p, sizeof(p), "Halo"));
    CHECK_EQ_STR(p, "E:\\Games\\Halo");

    char small[10] = "E:\\Games";
    CHECK(!path_join(small, sizeof(small), "Halo"));
    CHECK_EQ_STR(small, "E:\\Games");
}
