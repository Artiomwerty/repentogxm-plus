/* Runs the game's own prompt code (004b5460) over every button with sprites
 * that have the Vita set, only the PS4 set, or neither. */
#include "guest.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#define REQUIRE(x) do { if (!(x)) { fprintf(stderr, "button icons oracle line %d: %s\n", __LINE__, #x); exit(1); } } while (0)

unsigned char *g_guest_coverage_functions, *g_guest_coverage_cases;
uint32_t g_guest_fs_base_cached;
static CPU s_cpu;
static uint32_t s_code, s_frames, s_plays;
static char s_played[16];
static float s_frame;
void sub_004b5460(CPU *__restrict c);
void sub_000054f0(CPU *__restrict c);
void sub_00005740(CPU *__restrict c);
void sub_00003c00(CPU *__restrict c);
void guest_fault(CPU *__restrict c, uint32_t a, const char *w) { (void)c; fprintf(stderr, "fault %08x %s\n", a, w); exit(1); }
void guest_check(uint32_t a, uint32_t n, int w) { (void)a; (void)n; (void)w; }
void isaac_vita_log(const char *f, ...) { (void)f; }
/* Controller: +484 connected, +488 type 0, virtual +80 returns the bindings. */
void guest_call(CPU *__restrict c, uint32_t t)
{
    REQUIRE(t == 0x1234U);
    uint32_t out = ld32(c->esp + 8U);
    st32(out, s_code); st32(out + 4U, 0xffffffffU);
    c->esp += 12U;
}
static uint32_t s_vtable[0x40], s_pad[0x200], s_sprite_entries[3 * 0x13c / 4];
void __wrap_sub_0056b080(CPU *__restrict c) { c->eax = (uint32_t)(uintptr_t)s_pad; c->esp += 8U; }
void __wrap_sub_00005190(CPU *__restrict c) { c->esp += 16U; }
static void play(CPU *__restrict c) { snprintf(s_played, sizeof s_played, "%s", (const char *)(uintptr_t)ld32(c->esp + 4U)); ++s_plays; c->eax = 1U; c->esp += 12U; }
void sub_000054f0(CPU *__restrict c) { play(c); }
void sub_00005740(CPU *__restrict c) { play(c); }
void sub_00003c00(CPU *__restrict c) { s_frame = c->x[1].f[0]; ++s_frames; c->esp += 4U; }

static void names(uint32_t sprite, const char *const *n)
{
    memset(s_sprite_entries, 0, sizeof s_sprite_entries);
    uint32_t e = (uint32_t)(uintptr_t)s_sprite_entries, k = 0U;
    for (; n[k]; ++k) {
        const uint32_t a = e + k * 0x13cU, len = (uint32_t)strlen(n[k]);
        if (k == 1U) { st32(a, (uint32_t)(uintptr_t)n[k]); st32(a + 0x14U, 0x1fU); } /* long form */
        else { memcpy((void *)(uintptr_t)a, n[k], len + 1U); st32(a + 0x14U, 0xfU); }
        st32(a + 0x10U, len);
    }
    st32(sprite + 0x74U, e); st32(sprite + 0x78U, k);
}

int main(int argc, char **argv)
{
    REQUIRE(argc == 2);
    uint8_t *image = mmap((void *)(uintptr_t)GUEST_IMAGE_BASE, 0x900000, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED_NOREPLACE, -1, 0);
    REQUIRE(image == (uint8_t *)(uintptr_t)GUEST_IMAGE_BASE);
    FILE *f = fopen(argv[1], "rb"); REQUIRE(f && fread(image, 1, 0x900000, f) > 0x600000);
    fclose(f);
    CPU *c = &s_cpu;
    uint8_t *stack = aligned_alloc(4096, 0x10000), *manager = calloc(1, 0x4b000);
    c->stack_floor = (uint32_t)(uintptr_t)stack; c->stack_ceiling = c->stack_floor + 0x10000U; c->esp = c->stack_ceiling - 0x1000U;
    st32(0x987fd680U, (uint32_t)(uintptr_t)manager);
    s_vtable[0x20] = 0x1234U; s_pad[0] = (uint32_t)(uintptr_t)s_vtable; s_pad[0x484 / 4] = 1U;
    const uint32_t sprite = (uint32_t)(uintptr_t)manager + 0x4a284U;
    st32((uint32_t)(uintptr_t)manager + 0x4a2b8U, 1U);
    static const char *const sets[3][4] = { { "XboxOne", "PS4", "Vita" }, { "XboxOne", "PS4" }, { "XboxOne", "WiiU" } };
    /*                          left rt up dn  A  B  X  Y  LB  LT  L3 RB  RT  R3 Back Start */
    static const int want[3][16] = {
        { 7, 6, 5, 4, 1, 2, 3, 0, 10, 11, 8, 14, 15, 9, 14, 14 },
        { 7, 6, 5, 4, 1, 2, 3, 0, 10, 11, 8, 24, 25, 9, 24, 24 },
        { 7, 6, 5, 4, 1, 2, 3, 0, 10, 12, 8, 11, 13, 9, 25, 24 } };
    static const char *const played[3] = { "Vita", "PS4", "XboxOne" };
    for (int k = 0; k < 3; ++k) {
        names(sprite, sets[k]);
        for (s_code = 0U; s_code < 16U; ++s_code) {
            const uint32_t top = c->esp, args[6] = { 1U, 9U, 0U, 0U, 0U, 0U };
            for (int i = 6; i--;) { c->esp -= 4U; st32(c->esp, args[i]); }
            c->esp -= 4U; st32(c->esp, 0x77777777U);
            s_frame = -1.0f; s_played[0] = 0;
            sub_004b5460(c);
            if (c->esp != top || (int)s_frame != want[k][s_code] || strcmp(s_played, played[k])) {
                fprintf(stderr, "set %d button %u: %s frame %d, want %s %d\n", k, s_code, s_played, (int)s_frame, played[k], want[k][s_code]);
                return 1;
            }
        }
    }
    /* Any other caller is left alone. */
    static const char other[] = "Idle";
    c->esp -= 12U; st32(c->esp, 0x1111U); st32(c->esp + 4U, (uint32_t)(uintptr_t)other); c->ecx = sprite;
    sub_000054f0(c); REQUIRE(!strcmp(s_played, "Idle"));
    c->esp -= 4U; st32(c->esp, 0x1111U); c->x[1].f[0] = 12.0f; sub_00003c00(c); REQUIRE(s_frame == 12.0f);
    printf("button icons: PASS (%u prompts)\n", s_frames - 1U);
    return 0;
}
