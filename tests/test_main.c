#include "check.h"

void test_xbe(void);
void test_xpr(void);
void test_xdvdfs(void);
void test_split(void);
void test_fatx_name(void);
void test_progress(void);
void test_config(void);
void test_path(void);
void test_title_image(void);
void test_tray(void);
void test_chunk(void);
void test_batch(void);
void test_layout(void);

int main(void)
{
    test_xbe();
    test_xpr();
    test_xdvdfs();
    test_split();
    test_fatx_name();
    test_progress();
    test_config();
    test_path();
    test_title_image();
    test_tray();
    test_chunk();
    test_batch();
    test_layout();
    if (check_failures) {
        fprintf(stderr, "%d check(s) failed\n", check_failures);
        return 1;
    }
    printf("all tests passed\n");
    return 0;
}
