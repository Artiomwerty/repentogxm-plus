/* Vita button prompts (ISAAC_VITA_BUTTON_ICONS).
 *
 * The port shows the game an XInput pad, so the game plays the "XboxOne"
 * animation of its icon sprites.  gfx/ui/Buttons.anm2 also has a "Vita" one.
 * At the two places that pick the set, ask for "Vita", else "PS4", if the
 * loaded sprite has it, and at the places that then pick the icon, show the
 * button the port reads for that XInput element (README.md, Controls):
 *   LT = R, RT = Select, RB = Start + L, Back = Start + R (both show Start).
 * Without either animation the Xbox icons stay as they are.
 *
 *   000054f0 ret 004b54d1  Sprite::Play        gfx/ui/Buttons.anm2
 *   00005740 ret 0048f80a  Sprite::SetAnimation the first floor's controls
 *   00003c00 ret 004b5568, 0048f92f, 0048fb34  SetFrame */
#include "guest.h"

#include <string.h>

#if !defined(ISAAC_VITA_BUTTON_ICONS) || !ISAAC_VITA_BUTTON_ICONS
#error Compile the Vita button icons only when explicitly enabled
#endif

void isaac_vita_log(const char *format, ...);
void __real_sub_000054f0(CPU *__restrict c);
void __real_sub_00005740(CPU *__restrict c);
void __real_sub_00003c00(CPU *__restrict c);

enum icon_set { SET_GAME = 0, SET_VITA, SET_PS4 };
static const char *const s_names[] = { NULL, "Vita", "PS4" };
static enum icon_set s_prompts, s_controls;
static uint8_t s_logged[2];

/* Frames the game asks for (004b52e0): 11 RB, 12 LT, 13 RT, 24 Start, 25 Back.
 * In "Vita" 11 is R, 14 START and 15, next to it on the sheet, SELECT; "PS4"
 * has the numbers the game uses. */
static uint32_t icon_frame(enum icon_set set, uint32_t frame)
{
    const uint32_t start = set == SET_VITA ? 14U : 24U;
    const uint32_t select = set == SET_VITA ? 15U : 25U;
    if (set == SET_GAME)
        return frame;
    switch (frame) {
    case 11U: case 24U: case 25U: return start;
    case 12U: return 11U;
    case 13U: return select;
    default:  return frame;
    }
}

/* The names a sprite can play: 0x13c-byte entries starting with a string. */
static int sprite_has(uint32_t sprite, const char *name)
{
    const uint32_t size = (uint32_t)strlen(name), count = ld32(sprite + 0x78U);
    uint32_t entry = ld32(sprite + 0x74U);
    if (!entry || count > 256U)
        return 0;
    for (uint32_t i = 0U; i < count; ++i, entry += 0x13cU) {
        if (ld32(entry + 0x10U) != size)
            continue;
        const uint32_t text = ld32(entry + 0x14U) < 0x10U ? entry : ld32(entry);
        if (!memcmp((const void *)(uintptr_t)text, name, size))
            return 1;
    }
    return 0;
}

static enum icon_set choose(CPU *__restrict c, uint32_t screen)
{
    const enum icon_set set = sprite_has(c->ecx, "Vita") ? SET_VITA :
                              sprite_has(c->ecx, "PS4") ? SET_PS4 : SET_GAME;
    if (set != SET_GAME)
        st32(c->esp + 4U, (uint32_t)(uintptr_t)s_names[set]);
    if (!s_logged[screen]) {
        s_logged[screen] = 1U;
        isaac_vita_log("[kage-vita] Button icons %s: %s\n",
                       screen ? "controls" : "prompts",
                       set == SET_GAME ? "as the game chose" : s_names[set]);
    }
    return set;
}

void __wrap_sub_000054f0(CPU *__restrict c)
{
    if (ld32(c->esp) == 0x4b54d1U)
        s_prompts = choose(c, 0U);
    __real_sub_000054f0(c);
}

void __wrap_sub_00005740(CPU *__restrict c)
{
    if (ld32(c->esp) == 0x48f80aU)
        s_controls = choose(c, 1U);
    __real_sub_00005740(c);
}

void __wrap_sub_00003c00(CPU *__restrict c)
{
    const uint32_t from = ld32(c->esp);
    if (from == 0x4b5568U || from == 0x48f92fU || from == 0x48fb34U) {
        const float frame = c->x[1].f[0];
        if (frame >= 0.0f && frame < 64.0f)
            c->x[1].f[0] = (float)icon_frame(
                from == 0x4b5568U ? s_prompts : s_controls, (uint32_t)frame);
    }
    __real_sub_00003c00(c);
}
