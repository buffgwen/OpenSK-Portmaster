#include "platform/input.h"

#include <string.h>

#ifdef OSK_PORTMASTER
#include <SDL.h>
#include "platform/portmaster.h"

static SDL_GameController *s_pad;
static f32 s_deadzone = 0.2f;
static u32 s_prev;
static int s_pad_tried;
static u32 s_tried_at;

static void pad_open(void)
{
    SDL_GameControllerEventState(SDL_ENABLE);
    for (int i = 0; i < SDL_NumJoysticks() && !s_pad; i++) {
        if (SDL_IsGameController(i)) {
            s_pad = SDL_GameControllerOpen(i);
            if (s_pad)
                break;
        }
    }
    s_pad_tried = 1;
}

static int btn(SDL_GameControllerButton b) { return SDL_GameControllerGetButton(s_pad, b) != 0; }
static f32 axis(SDL_GameControllerAxis a)
{
    const Sint16 v = SDL_GameControllerGetAxis(s_pad, a);
    return v < 0 ? (f32)v / 32768.f : (f32)v / 32767.f;
}

void osk_input_set_deadzone(f32 deadzone)
{
    s_deadzone = deadzone < 0 ? 0 : (deadzone > 0.9f ? 0.9f : deadzone);
}

int osk_input_script_push(const OskInput *state) { (void)state; return 0; }
void osk_input_script_clear(void) {}

void osk_input_poll(OskInput *out)
{
    memset(out, 0, sizeof *out);
    osk_pm_poll_events();
    if (!s_pad) {
        if (!s_pad_tried || SDL_GetTicks() - s_tried_at >= 2000u) {
            s_tried_at = SDL_GetTicks();
            pad_open();
        }
    }
    if (!s_pad) {
        out->pressed = 0;
        s_prev = 0;
        return;
    }
    u32 b = 0;
    if (btn(SDL_CONTROLLER_BUTTON_A)) b |= OSK_BTN_CROSS;
    if (btn(SDL_CONTROLLER_BUTTON_B)) b |= OSK_BTN_CIRCLE;
    if (btn(SDL_CONTROLLER_BUTTON_X)) b |= OSK_BTN_SQUARE;
    if (btn(SDL_CONTROLLER_BUTTON_Y)) b |= OSK_BTN_TRIANGLE;
    if (btn(SDL_CONTROLLER_BUTTON_BACK)) b |= OSK_BTN_SELECT;
    if (btn(SDL_CONTROLLER_BUTTON_START)) b |= OSK_BTN_START;
    if (btn(SDL_CONTROLLER_BUTTON_DPAD_UP)) b |= OSK_BTN_UP;
    if (btn(SDL_CONTROLLER_BUTTON_DPAD_RIGHT)) b |= OSK_BTN_RIGHT;
    if (btn(SDL_CONTROLLER_BUTTON_DPAD_DOWN)) b |= OSK_BTN_DOWN;
    if (btn(SDL_CONTROLLER_BUTTON_DPAD_LEFT)) b |= OSK_BTN_LEFT;
    if (btn(SDL_CONTROLLER_BUTTON_LEFTSHOULDER)) b |= OSK_BTN_L;
    if (btn(SDL_CONTROLLER_BUTTON_RIGHTSHOULDER)) b |= OSK_BTN_R;
    if (btn(SDL_CONTROLLER_BUTTON_LEFTSTICK)) b |= 0x0002u;  /* L3 */
    if (btn(SDL_CONTROLLER_BUTTON_RIGHTSTICK)) b |= 0x0004u; /* R3 */
    if (axis(SDL_CONTROLLER_AXIS_TRIGGERLEFT) > 0.55f) b |= 0x0400u;  /* L2 */
    if (axis(SDL_CONTROLLER_AXIS_TRIGGERRIGHT) > 0.55f) b |= 0x0800u; /* R2 */
    out->buttons = b;
    out->pressed = b & ~s_prev;
    s_prev = b;
    out->lx = axis(SDL_CONTROLLER_AXIS_LEFTX);
    out->ly = -axis(SDL_CONTROLLER_AXIS_LEFTY);
    out->rx = axis(SDL_CONTROLLER_AXIS_RIGHTX);
    out->ry = -axis(SDL_CONTROLLER_AXIS_RIGHTY);
    osk_input_apply_deadzone(&out->lx, &out->ly, s_deadzone);
    osk_input_apply_deadzone(&out->rx, &out->ry, s_deadzone);
}
#else

#define SCRIPT_MAX 256

static OskInput s_script[SCRIPT_MAX];
static u32 s_head, s_count, s_prev;
static f32 s_deadzone = 0.2f;

void osk_input_set_deadzone(f32 deadzone)
{
    s_deadzone = deadzone < 0 ? 0 : (deadzone > 0.9f ? 0.9f : deadzone);
}

int osk_input_script_push(const OskInput *state)
{
    if (s_count == SCRIPT_MAX)
        return 0;
    s_script[(s_head + s_count++) % SCRIPT_MAX] = *state;
    return 1;
}

void osk_input_script_clear(void)
{
    s_head = s_count = s_prev = 0;
}

void osk_input_poll(OskInput *out)
{
    memset(out, 0, sizeof *out);
    if (s_count) {
        *out = s_script[s_head];
        s_head = (s_head + 1) % SCRIPT_MAX;
        s_count--;
        osk_input_apply_deadzone(&out->lx, &out->ly, s_deadzone);
        osk_input_apply_deadzone(&out->rx, &out->ry, s_deadzone);
    }
    out->pressed = out->buttons & ~s_prev;
    s_prev = out->buttons;
}
#endif
