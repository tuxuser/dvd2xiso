#include "check.h"
#include "fatx_name.h"

static void name(const char *title, const char *expected)
{
    char out[FATX_STEM_MAX + 1];
    fatx_stem_from_title(out, title, (struct xbe_title_id){0x4D530064});
    CHECK_EQ_STR(out, expected);
}

void test_fatx_name(void)
{
    name("Halo", "Halo");
    name("Halo: Combat Evolved", "Halo_ Combat Evolved");
    name("A<B>C\"D/E\\F|G?H*I", "A_B_C_D_E_F_G_H_I");
    name("Tony Hawk's Pro Skater 2x + 3, Vol;1=", "Tony Hawk's Pro Skater 2x _ 3_ Vol_1");
    name("(Disc 1) [PAL] {a~b} #1 @x $5 %&!^`-", "(Disc 1) [PAL] {a~b} #1 @x $5 %&!^`-");
    name("  Padded title. ", "Padded title");
    name("", "4D530064");
    name("...", "4D530064");
    name("Tom Clancy's Splinter Cell Pandora Tomorrow Extra", "Tom Clancy's Splinter Cell Pandora T");
}
