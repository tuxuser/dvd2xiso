#ifndef INPUT_H
#define INPUT_H

#include <stdbool.h>

enum button {
    BUTTON_NONE,
    BUTTON_UP,
    BUTTON_DOWN,
    BUTTON_LEFT,
    BUTTON_RIGHT,
    BUTTON_A,
    BUTTON_B,
    BUTTON_X,
    BUTTON_Y,
    BUTTON_START,
    BUTTON_BACK,
};

bool input_init(void);
/* Returns the next pressed button, or BUTTON_NONE when no press is queued. */
enum button input_poll(void);

#endif
