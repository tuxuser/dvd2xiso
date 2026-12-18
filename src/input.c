#include "input.h"

#include <SDL.h>

bool input_init(void)
{
    return SDL_Init(SDL_INIT_GAMECONTROLLER) == 0;
}

static enum button map(Uint8 b)
{
    switch (b) {
    case SDL_CONTROLLER_BUTTON_DPAD_UP:
        return BUTTON_UP;
    case SDL_CONTROLLER_BUTTON_DPAD_DOWN:
        return BUTTON_DOWN;
    case SDL_CONTROLLER_BUTTON_DPAD_LEFT:
        return BUTTON_LEFT;
    case SDL_CONTROLLER_BUTTON_DPAD_RIGHT:
        return BUTTON_RIGHT;
    case SDL_CONTROLLER_BUTTON_A:
        return BUTTON_A;
    case SDL_CONTROLLER_BUTTON_B:
        return BUTTON_B;
    case SDL_CONTROLLER_BUTTON_X:
        return BUTTON_X;
    case SDL_CONTROLLER_BUTTON_Y:
        return BUTTON_Y;
    case SDL_CONTROLLER_BUTTON_START:
        return BUTTON_START;
    case SDL_CONTROLLER_BUTTON_BACK:
        return BUTTON_BACK;
    default:
        return BUTTON_NONE;
    }
}

enum button input_poll(void)
{
    SDL_Event e;
    while (SDL_PollEvent(&e)) {
        if (e.type == SDL_CONTROLLERDEVICEADDED) {
            SDL_GameControllerOpen(e.cdevice.which);
        } else if (e.type == SDL_CONTROLLERDEVICEREMOVED) {
            SDL_GameControllerClose(SDL_GameControllerFromInstanceID(e.cdevice.which));
        } else if (e.type == SDL_CONTROLLERBUTTONDOWN) {
            enum button b = map(e.cbutton.button);
            if (b != BUTTON_NONE)
                return b;
        }
    }
    return BUTTON_NONE;
}
