#ifndef TRAY_H
#define TRAY_H

#include <stdint.h>

/* Value reported by HalReadSMCTrayState. */
struct tray_raw {
    uint32_t value;
};

enum tray_phase {
    TRAY_PHASE_UNKNOWN,
    TRAY_PHASE_OPEN,
    TRAY_PHASE_OPENING,
    TRAY_PHASE_CLOSING,
    /* Moving, direction unknown: no stable state was seen yet. */
    TRAY_PHASE_MOVING,
    TRAY_PHASE_EMPTY,
    TRAY_PHASE_MEDIA,
};

enum tray_phase tray_phase_next(struct tray_raw raw, enum tray_phase previous);
const char *tray_phase_name(enum tray_phase phase);

#endif
