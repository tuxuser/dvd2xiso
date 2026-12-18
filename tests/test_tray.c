#include "check.h"
#include "tray.h"

static enum tray_phase next(uint32_t raw, enum tray_phase previous)
{
    return tray_phase_next((struct tray_raw){raw}, previous);
}

void test_tray(void)
{
    CHECK(next(0x10, TRAY_PHASE_UNKNOWN) == TRAY_PHASE_OPEN);
    CHECK(next(0x40, TRAY_PHASE_UNKNOWN) == TRAY_PHASE_EMPTY);
    CHECK(next(0x60, TRAY_PHASE_UNKNOWN) == TRAY_PHASE_MEDIA);

    /* Transitional values take their direction from the last stable state. */
    CHECK(next(0x01, TRAY_PHASE_OPEN) == TRAY_PHASE_CLOSING);
    CHECK(next(0x01, TRAY_PHASE_CLOSING) == TRAY_PHASE_CLOSING);
    CHECK(next(0x01, TRAY_PHASE_MEDIA) == TRAY_PHASE_OPENING);
    CHECK(next(0x01, TRAY_PHASE_EMPTY) == TRAY_PHASE_OPENING);
    CHECK(next(0x01, TRAY_PHASE_OPENING) == TRAY_PHASE_OPENING);
    CHECK(next(0x01, TRAY_PHASE_UNKNOWN) == TRAY_PHASE_MOVING);
    CHECK(next(0x01, TRAY_PHASE_MOVING) == TRAY_PHASE_MOVING);

    CHECK_EQ_STR(tray_phase_name(TRAY_PHASE_CLOSING), "Closing");
    CHECK_EQ_STR(tray_phase_name(TRAY_PHASE_EMPTY), "No disc");
}
