#include "tray.h"

#define RAW_OPEN 0x10
#define RAW_CLOSED_EMPTY 0x40
#define RAW_CLOSED_MEDIA 0x60

enum tray_phase tray_phase_next(struct tray_raw raw, enum tray_phase previous)
{
    switch (raw.value) {
    case RAW_OPEN:
        return TRAY_PHASE_OPEN;
    case RAW_CLOSED_EMPTY:
        return TRAY_PHASE_EMPTY;
    case RAW_CLOSED_MEDIA:
        return TRAY_PHASE_MEDIA;
    }
    switch (previous) {
    case TRAY_PHASE_OPEN:
    case TRAY_PHASE_CLOSING:
        return TRAY_PHASE_CLOSING;
    case TRAY_PHASE_EMPTY:
    case TRAY_PHASE_MEDIA:
    case TRAY_PHASE_OPENING:
        return TRAY_PHASE_OPENING;
    case TRAY_PHASE_UNKNOWN:
    case TRAY_PHASE_MOVING:
        break;
    }
    return TRAY_PHASE_MOVING;
}

const char *tray_phase_name(enum tray_phase phase)
{
    switch (phase) {
    case TRAY_PHASE_OPEN:
        return "Open";
    case TRAY_PHASE_OPENING:
        return "Opening";
    case TRAY_PHASE_CLOSING:
        return "Closing";
    case TRAY_PHASE_MOVING:
        return "Moving";
    case TRAY_PHASE_EMPTY:
        return "No disc";
    case TRAY_PHASE_MEDIA:
        return "Disc present";
    case TRAY_PHASE_UNKNOWN:
        break;
    }
    return "Unknown";
}
