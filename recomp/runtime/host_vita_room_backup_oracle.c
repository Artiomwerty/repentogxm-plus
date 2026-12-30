/* Differential driver for host_vita_room_backup.c.  Linked twice with the real
 * generated reset, copy, constructor, move, list and set code: once with the
 * wraps, once without.  Both runs replay the same doors and print a digest of
 * the backup after every step; test_vita_room_backup.py compares them. */
#include "guest.h"
#include <stdio.h>
#include <stdlib.h>
#include <sys/mman.h>

#define REQUIRE(x) do { if (!(x)) { \
    fprintf(stderr, "room backup oracle line %d: %s\n", __LINE__, #x); exit(1); } } while (0)

enum { SLOTS = 0x20d, SLOT = 0xb8, STATE = 0x1fb00, LEVEL = 0x19000, STACK = 0x40000 };
unsigned char *g_guest_coverage_functions, *g_guest_coverage_cases;
uint32_t g_guest_fs_base_cached;
#ifdef ISAAC_VITA_ROOM_BACKUP_ORACLE
extern uint32_t g_room_backup_counts[4];
#endif
static uint8_t *s_stack;
static uint32_t s_allocations, s_live, s_tib[64];
static CPU s_cpu;

void sub_00520160(CPU *__restrict c);
void sub_00314fc0(CPU *__restrict c);
void sub_002c4260(CPU *__restrict c);
void sub_002da780(CPU *__restrict c);

uint32_t (guest_fs_base)(CPU *__restrict c) { (void)c; return (uint32_t)(uintptr_t)s_tib; }
void guest_fault(CPU *__restrict c, uint32_t a, const char *what)
{ (void)c; fprintf(stderr, "guest fault %08x %s\n", a, what); exit(1); }
void guest_call(CPU *__restrict c, uint32_t t) { guest_fault(c, t, "indirect call"); }
void guest_int3(CPU *__restrict c, uint32_t a) { guest_fault(c, a, "int3"); }
void guest_check(uint32_t a, uint32_t n, int w) { (void)a; (void)n; (void)w; }
int guest_stack_violation(CPU *__restrict c, uint32_t a, uint32_t n, uint32_t f, uint32_t t)
{ (void)n; (void)f; (void)t; guest_fault(c, a, "stack violation"); return 0; }
int guest_stack_owner_violation(CPU *__restrict c, uint32_t pc) { guest_fault(c, pc, "stack owner"); return 0; }
#define NEVER(name) void name(CPU *__restrict c) { guest_fault(c, 0U, #name); }
NEVER(sub_00001f50) NEVER(sub_0031f920)
void isaac_vita_log(const char *format, ...) { (void)format; }

/* Fresh memory holds garbage, as on the device. */
static uint32_t take(uint32_t n)
{
    uint8_t *p = NULL;
    REQUIRE(!posix_memalign((void **)&p, 32, n + 64U));
    memset(p, 0xa5 ^ (int)(++s_allocations * 7U), n + 64U);
    ++s_live;
    return (uint32_t)(uintptr_t)p;
}
void __wrap_sub_005eacf8(CPU *__restrict c) { c->eax = take(ld32(c->esp + 4U)); c->ecx = 0xc0dec0deU; c->edx = 0xd0d0U; c->esp += 4U; }
void __wrap_sub_005eb08e(CPU *__restrict c)
{ uint32_t p = ld32(c->esp + 4U); if (p) { free((void *)(uintptr_t)p); --s_live; } c->eax = c->ecx = 0xdeadU; c->esp += 4U; }
void __wrap_sub_005ec152(CPU *__restrict c)
{ memset((void *)(uintptr_t)ld32(c->esp + 4U), (int)ld32(c->esp + 8U), ld32(c->esp + 12U)); c->eax = ld32(c->esp + 4U); c->esp += 4U; }
void __wrap_sub_005ec358(CPU *__restrict c)
{ memmove((void *)(uintptr_t)ld32(c->esp + 4U), (void *)(uintptr_t)ld32(c->esp + 8U), ld32(c->esp + 12U)); c->eax = ld32(c->esp + 4U); c->esp += 4U; }
/* Parts of the state outside the descriptors: not touched by the wraps. */
#define STUB(name, pop) void __wrap_##name(CPU *__restrict c) { c->esp += 4U + (pop); }
STUB(sub_0031ede0, 4) STUB(sub_00526dd0, 0) STUB(sub_00526d80, 0) STUB(sub_0053bdf0, 4) STUB(sub_00314340, 12)

static uint32_t s_seed;
static uint32_t rnd(uint32_t n) { s_seed = s_seed * 1664525U + 1013904223U; return (s_seed >> 8) % n; }

static void call(void (*f)(CPU *__restrict), uint32_t ecx, uint32_t n, const uint32_t *args)
{
    CPU *c = &s_cpu;
    const uint32_t top = c->esp, saved[4] = { 0x11111111U, 0x22222222U, 0x33333333U, 0x44444444U };
    for (uint32_t i = n; i--;) { c->esp -= 4U; st32(c->esp, args[i]); }
    c->esp -= 4U; st32(c->esp, 0x77777777U);
    c->ecx = ecx; c->ebx = saved[0]; c->esi = saved[1]; c->edi = saved[2]; c->ebp = saved[3];
    f(c);
    REQUIRE(c->esp == top && c->ebx == saved[0] && c->esi == saved[1] && c->edi == saved[2] && c->ebp == saved[3]);
}

static uint32_t node(uint32_t head, uint32_t parent, uint32_t key)
{
    uint32_t p = take(0x14U);
    st32(p, head); st32(p + 4U, parent); st32(p + 8U, head); st16(p + 0xcU, 1U); st32(p + 0x10U, key);
    return p;
}

/* Play in a room: grid rows, list entries, set entries, plain fields. */
static void visit(uint32_t slot, int lists)
{
    const uint32_t grid = ld32(slot + 0x68U);
    for (uint32_t i = 0U, n = 1U + rnd(200U); i < n; ++i)
        st32(grid + rnd(448U) * 32U + 4U * rnd(6U), rnd(5U));
    if (rnd(2U)) st8(grid + rnd(448U) * 32U + 24U, (uint8_t)rnd(3U));
    if (rnd(2U)) st32(grid + rnd(448U) * 32U + 28U, rnd(999U));
    /* +0x10 is a pointer the copy follows; leave it null. */
    for (uint32_t i = 0U; i < 6U; ++i) { uint32_t k = rnd(0x68U / 4U); if (k != 4U) st32(slot + 4U * k, rnd(0xffffffU)); }
    for (uint32_t i = 0U; i < 6U; ++i) st32(slot + 0x94U + 4U * rnd(9U), rnd(0xffffffU));
    if (!lists) return;
    for (uint32_t at = 0x74U; at <= 0x88U; at += 0x14U) {
        uint32_t n = rnd(3U) ? 0U : 1U + rnd(40U);
        uint8_t *tmp = calloc(n + 1U, 0x68U);
        for (uint32_t i = 0U; i < n; ++i)
            for (uint32_t k = 0U; k < 0x14U; ++k) ((uint32_t *)(void *)(tmp + i * 0x68U))[k] = rnd(1000U);
        uint32_t a = (uint32_t)(uintptr_t)tmp, args[3] = { a, a + n * 0x68U, 0U };
        call(sub_002da780, slot + at, 3U, args);
        free(tmp);
    }
    if (!ld32(slot + 0x84U) && !rnd(3U)) {
        const uint32_t head = ld32(slot + 0x80U), root = node(head, head, 50U);
        const uint32_t left = node(head, root, 10U + rnd(9U));
        st32(root, left); st32(head + 4U, root); st32(head, left); st32(head + 8U, root);
        st32(slot + 0x84U, 2U);
    }
}

static uint64_t s_hash;
static void mix(uint32_t v) { s_hash = (s_hash ^ v) * 1099511628211ULL; }
static void mix_tree(uint32_t n) { if (ld8(n + 0xdU)) return; mix_tree(ld32(n)); mix(ld32(n + 0x10U)); mix_tree(ld32(n + 8U)); }
/* After a reset +a4..+ab are leftovers of the caller's stack. */
static void digest_slot(uint32_t slot, int garbage)
{
    for (uint32_t at = 0U; at < 0x68U; at += 4U) mix(ld32(slot + at));
    for (uint32_t at = 0x94U; at < SLOT; at += 4U) if (garbage || (at != 0xa4U && at != 0xa8U)) mix(ld32(slot + at));
    const uint32_t grid = ld32(slot + 0x68U);
    mix(ld32(slot + 0x6cU) - grid); mix(ld32(slot + 0x70U) - grid);
    for (uint32_t at = 0U; at < 0x3800U; at += 4U) mix(ld32(grid + at) & ((at & 31U) == 24U ? 0xffU : ~0U));
    for (uint32_t v = 0x74U; v <= 0x88U; v += 0x14U) {
        const uint32_t b = ld32(slot + v), e = ld32(slot + v + 4U);
        mix(e - b); mix(ld32(slot + v + 8U) - b);
        /* +51..+53 and +64..+67 are padding the element copy skips. */
        for (uint32_t p = b; p < e; p += 4U) {
            const uint32_t at = (p - b) % 0x68U;
            if (at != 0x64U) mix(ld32(p) & (at == 0x50U ? 0xffU : ~0U));
        }
    }
    mix(ld32(slot + 0x84U)); mix(ld32(slot + 0x80U) != 0U); mix_tree(ld32(ld32(slot + 0x80U) + 4U));
}
static void report(const char *what, uint32_t round, uint32_t state)
{
    s_hash = 1469598103934665603ULL;
    for (uint32_t i = 0U; i < SLOTS; ++i) digest_slot(state + 0x254U + i * SLOT, *what == 'c');
    for (uint32_t at = 0U; at < 0x254U; at += 4U) mix(ld32(state + at));
    for (uint32_t at = 0x254U + SLOTS * SLOT; at < 0x19ca0U; at += 4U) if (at < 0x19440U || at >= 0x1945cU) mix(ld32(state + at) & (at == 0x19c68U || at == 0x19c70U ? 0xffU : ~0U)); /* one-byte fields copied as words */
    printf("%s %u %016llx live=%u\n", what, round, (unsigned long long)s_hash, s_live);
}

int main(int argc, char **argv)
{
    REQUIRE(argc == 4);
    /* argv: raw image dump, seed, doors */
    uint8_t *image = mmap((void *)(uintptr_t)GUEST_IMAGE_BASE, 0x900000, PROT_READ | PROT_WRITE,
                          MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED_NOREPLACE, -1, 0);
    REQUIRE(image == (uint8_t *)(uintptr_t)GUEST_IMAGE_BASE);
    FILE *f = fopen(argv[1], "rb"); REQUIRE(f && fread(image, 1, 0x900000, f) > 0x600000); fclose(f);
    s_seed = (uint32_t)strtoul(argv[2], NULL, 0);
    s_stack = aligned_alloc(4096, STACK); memset(s_stack, 0x5a, STACK);
    s_cpu.stack_floor = (uint32_t)(uintptr_t)s_stack + 64U;
    s_cpu.stack_ceiling = (uint32_t)(uintptr_t)s_stack + STACK;
    s_cpu.esp = s_cpu.stack_ceiling - 0x1000U;
    uint32_t states[2], level = (uint32_t)(uintptr_t)calloc(1, LEVEL);
    for (int k = 0; k < 2; ++k) {
        states[k] = (uint32_t)(uintptr_t)calloc(1, STATE);
        for (uint32_t i = 0U; i < SLOTS; ++i) call(sub_002c4260, states[k] + 0x254U + i * SLOT, 0U, NULL);
    }
    for (uint32_t i = 0U; i < SLOTS; ++i) call(sub_002c4260, level + 0x14U + i * SLOT, 0U, NULL);
    /* The constructor leaves +a4..+ab as heap garbage; make both runs equal. */
    for (uint32_t i = 0U; i < SLOTS; ++i) { st32(level + 0xb8U + i * SLOT, 0U); st32(level + 0xbcU + i * SLOT, 0U); }
    const uint32_t doors = (uint32_t)strtoul(argv[3], NULL, 0);
    for (uint32_t d = 0U; d < doors; ++d) {
        const uint32_t state = states[rnd(4U) == 0U];
        for (uint32_t i = 0U, n = 1U + rnd(4U); i < n; ++i) visit(level + 0x14U + rnd(rnd(3U) ? 30U : SLOTS) * SLOT, 1);
        /* Something else wrote to the old backup: a load, an earlier floor. */
        if (rnd(2U)) for (uint32_t i = 0U; i < 5U; ++i) visit(state + 0x254U + rnd(SLOTS) * SLOT, rnd(2U) == 0U);
        call(sub_00520160, state, 0U, NULL); report("reset", d, state);
        call(sub_00314fc0, level, 1U, &state); report("copy", d, state);
    }
#ifdef ISAAC_VITA_ROOM_BACKUP_ORACLE
    fprintf(stderr, "%u %u %u %u %u\n", g_room_backup_counts[0], g_room_backup_counts[1],
            g_room_backup_counts[2], g_room_backup_counts[3], s_allocations);
#else
    fprintf(stderr, "0 0 0 0 %u\n", s_allocations);
#endif
    return 0;
}
