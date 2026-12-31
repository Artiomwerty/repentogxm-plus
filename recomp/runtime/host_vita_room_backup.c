/* Room backup fast path (ISAAC_VITA_ROOM_BACKUP_FAST).
 *
 * Every door runs 002cc850: it resets a GameState (00520160) and copies the
 * floor into it (00314fc0).  Both walk all 525 RoomDescriptors, and each one
 * owns a 0x3800-byte grid, though a floor uses a few dozen.  The reset builds
 * a temporary descriptor per slot (five allocations), moves it in and frees
 * the old buffers; the copy then writes all 7 MB again.
 *
 * Three calls are wrapped, each only at its call site in those two loops:
 *   002c4260 ret 0052037b  RoomDescriptor() on the reset's temporary
 *   003063a0 ret 0052038a  slot = move(temporary)
 *   002cc5b0 ret 0031524d  slot = floor descriptor
 * A slot whose buffers already have the shape a fresh descriptor gets, and
 * whose lists and set are empty, is reset in place: same field values, the old
 * buffers instead of new ones, and only grid rows that differ are written.
 * The copy skips floor rows that hold the default when the slot was reset by
 * the pass just before.  Any other slot takes the original code.
 *
 * ISAAC_VITA_ROOM_BACKUP_COMPACT also cuts what the descriptors hold.  The game
 * keeps four sets of 525: the floor, two rewind states (Game+24364c, stride
 * 20298) and the save state (Manager+f34), about 40 MB of the 81 MB heap.
 *   - The two lists reserve 16 and 32 entries (5 KB) per descriptor.  They
 *     start empty and reserve 32 when the first entry arrives, so entries move
 *     no more often than before.
 *   - A rewind descriptor whose grid is all default points at one shared grid
 *     (14 KB each).  Only the reset, the copy and the destructor write or free
 *     a rewind grid; each is wrapped here.  A restore only reads it.
 *
 * Grid rows: bytes 25..27 are padding the original never initializes. */
#include "guest.h"

#include <stdatomic.h>
#include <string.h>

#if !defined(ISAAC_VITA_ROOM_BACKUP_FAST) || !ISAAC_VITA_ROOM_BACKUP_FAST
#error Compile the room backup fast path only when explicitly enabled
#endif

#if defined(__arm__) && defined(__ARM_NEON)
#include <arm_neon.h>
#define ROOM_BACKUP_NEON 1
#else
#define ROOM_BACKUP_NEON 0
#endif

void isaac_vita_log(const char *format, ...);

enum {
    SLOTS = 0x20dU, SLOT_BYTES = 0xb8U, SLOTS_AT = 0x254U,
    GRID_BYTES = 0x3800U, ROW = 32U, GROUP = 8U * ROW,
    LIST_A_BYTES = 0x10U * 0x68U, LIST_B_BYTES = 0x20U * 0x68U,
    RET_CONSTRUCT = 0x52037bU, RET_MOVE = 0x52038aU, RET_COPY = 0x31524dU,
    /* 00520160's frame */
    FRAME_STATE = 0xd4U, FRAME_TEMP = 0xd0U, FRAME_CURSOR = 0xecU
};
#define GRID_SEED 0x16a9de81U

#if defined(ISAAC_VITA_ROOM_BACKUP_COMPACT) && ISAAC_VITA_ROOM_BACKUP_COMPACT
#define COMPACT 1
#if defined(__vita__)
#include <malloc.h>
#include <psp2/kernel/processmgr.h>
#include "host_vita_heap.h"
#endif
enum { GAME_POINTER = 0x987fd65cU, REWIND_AT = 0x24364cU,
       REWIND_BYTES = 0x20298U, REWINDS = 2U, LIST_RESERVE = 0x20U };
static uint32_t s_shared_grid[GRID_BYTES / 4U] __attribute__((aligned(32)));
static uint32_t s_shared_ready;
#else
#define COMPACT 0
#endif

static CPU *s_owner;
static uint32_t s_state, s_pending;
static uint8_t s_default_grid[SLOTS];
static atomic_flag s_reported = ATOMIC_FLAG_INIT;
#ifdef ISAAC_VITA_ROOM_BACKUP_ORACLE
uint32_t g_room_backup_counts[4]; /* reset fast/slow, copy fast/slow */
#define COUNT(i) (++g_room_backup_counts[i])
#else
#define COUNT(i) ((void)0)
#endif

void __real_sub_002c4260(CPU *__restrict c);
void __real_sub_003063a0(CPU *__restrict c);
void __real_sub_002cc5b0(CPU *__restrict c);
void sub_005eacf8(CPU *__restrict c);
#if COMPACT
void __real_sub_0001ad80(CPU *__restrict c);
void __real_sub_002c46a0(CPU *__restrict c);
void __real_sub_002da150(CPU *__restrict c);
void __real_sub_002da780(CPU *__restrict c);
void __real_sub_000c3d60(CPU *__restrict c);
void sub_000c0300(CPU *__restrict c);
#endif

static inline uint32_t *words(uint32_t address)
{
    return (uint32_t *)(uintptr_t)address;
}

static inline int row_is_default(const uint32_t *w)
{
    return !(w[0] | w[1] | w[2] | w[3] | (w[4] ^ GRID_SEED) | w[5] |
             (w[6] & 0xffU) | (w[7] ^ GRID_SEED));
}

/* Eight rows at once; a NEON to core transfer per row would cost more than
 * the rows themselves. */
static inline int group_is_default(uint32_t address)
{
#if ROOM_BACKUP_NEON
    static const uint32_t pattern[4] = { GRID_SEED, 0U, 0U, GRID_SEED };
    static const uint32_t mask[4] = { ~0U, ~0U, 0xffU, ~0U };
    const uint32x4_t p = vld1q_u32(pattern), m = vld1q_u32(mask);
    const uint32_t *w = words(address);
    uint32x4_t low = vdupq_n_u32(0U), high = low;
    for (uint32_t i = 0U; i < GROUP / ROW; ++i, w += 8) {
        __builtin_prefetch((const uint8_t *)w + GROUP);
        low = vorrq_u32(low, vld1q_u32(w));
        high = vorrq_u32(high, veorq_u32(vld1q_u32(w + 4), p));
    }
    low = vorrq_u32(low, vandq_u32(high, m));
    const uint32x2_t half = vorr_u32(vget_low_u32(low), vget_high_u32(low));
    return vget_lane_u64(vreinterpret_u64_u32(half), 0) == 0U;
#else
    for (uint32_t i = 0U; i < GROUP; i += ROW)
        if (!row_is_default(words(address + i)))
            return 0;
    return 1;
#endif
}

static void grid_make_default(uint32_t grid)
{
    for (uint32_t at = 0U; at < GRID_BYTES; at += GROUP) {
        if (group_is_default(grid + at))
            continue;
        for (uint32_t row = 0U; row < GROUP; row += ROW) {
            uint32_t *w = words(grid + at + row);
            w[0] = w[1] = w[2] = w[3] = 0U;
            w[4] = GRID_SEED;
            w[5] = 0U;
            *(uint8_t *)&w[6] = 0U;
            w[7] = GRID_SEED;
        }
    }
}

/* The destination holds default rows, so default source rows are done. */
static void grid_copy_over_default(uint32_t to, uint32_t from)
{
    for (uint32_t at = 0U; at < GRID_BYTES; at += GROUP)
        if (!group_is_default(from + at))
            memcpy(words(to + at), words(from + at), GROUP);
}

static int grid_shape(uint32_t slot)
{
    const uint32_t begin = ld32(slot + 0x68U);
    return begin && !(begin & (ROW - 1U)) &&
           ld32(slot + 0x6cU) == begin + GRID_BYTES &&
           ld32(slot + 0x70U) == begin + GRID_BYTES;
}

static int lists_empty(uint32_t slot)
{
    const uint32_t a = ld32(slot + 0x74U), b = ld32(slot + 0x88U);
    const uint32_t head = ld32(slot + 0x80U);
    return ld32(slot + 0x78U) == a && ld32(slot + 0x8cU) == b &&
           head && !ld32(slot + 0x84U) && ld32(head) == head &&
           ld32(head + 4U) == head && ld32(head + 8U) == head;
}

static int fresh_capacity(uint32_t slot)
{
#if COMPACT
    return !(ld32(slot + 0x74U) | ld32(slot + 0x7cU) |
             ld32(slot + 0x88U) | ld32(slot + 0x90U));
#else
    const uint32_t a = ld32(slot + 0x74U), b = ld32(slot + 0x88U);
    return a && b && ld32(slot + 0x7cU) == a + LIST_A_BYTES &&
           ld32(slot + 0x90U) == b + LIST_B_BYTES;
#endif
}

#if COMPACT
static uint32_t shared_grid(void)
{
    const uint32_t grid = (uint32_t)(uintptr_t)s_shared_grid;
    if (!s_shared_ready) {
        s_shared_ready = 1U;
        grid_make_default(grid);
    }
    return grid;
}

static void grid_set(uint32_t slot, uint32_t begin)
{
    st32(slot + 0x68U, begin);
    st32(slot + 0x6cU, begin ? begin + GRID_BYTES : 0U);
    st32(slot + 0x70U, begin ? begin + GRID_BYTES : 0U);
}

static int grid_is_shared(uint32_t slot)
{
    return ld32(slot + 0x68U) == (uint32_t)(uintptr_t)s_shared_grid;
}

static int grid_is_default(uint32_t grid)
{
    for (uint32_t at = 0U; at < GRID_BYTES; at += GROUP)
        if (!group_is_default(grid + at))
            return 0;
    return 1;
}

static int is_rewind(uint32_t state)
{
    const uint32_t game = ld32(GAME_POINTER);
    const uint32_t offset = state - (game + REWIND_AT);
    return game && offset < REWINDS * REWIND_BYTES && !(offset % REWIND_BYTES);
}

/* Free a rewind descriptor's own (default) grid and point it at the shared
 * one. */
static void grid_share(CPU *__restrict c, uint32_t slot)
{
    if (grid_is_shared(slot))
        return;
    const uint32_t eax = c->eax, ecx = c->ecx;
    c->ecx = slot + 0x68U;
    c->esp -= 4U;
    st32(c->esp, 0x5203c0U);
    __real_sub_0001ad80(c);
    c->eax = eax;
    c->ecx = ecx;
    grid_set(slot, shared_grid());
}

/* A write to the shared grid would show up in every empty rewind room.  None
 * is known; look once per backup, say so and put the default back. */
static void shared_grid_check(void)
{
    static uint32_t reported;
    if (grid_is_default(shared_grid()))
        return;
    grid_make_default(shared_grid());
    if (!reported) {
        reported = 1U;
        isaac_vita_log("[kage-vita] Room backup: shared grid was written, restored\n");
    }
}

/* One line a minute, at a door: what the heap holds, to see it grow. */
static void memory_log(void)
{
#if defined(__vita__)
    static uint64_t last;
    static uint32_t doors;
    const uint64_t now = sceKernelGetProcessTimeWide();
    ++doors;
    if (last && now - last < 60000000ULL)
        return;
    last = now;
    const struct mallinfo m = mallinfo();
    isaac_vita_guest_heap_telemetry_snapshot pool;
    memset(&pool, 0, sizeof pool);
    (void)isaac_vita_guest_heap_telemetry_snapshot_get(&pool);
    isaac_vita_log("[kage-vita] memory: %u s, %u doors, heap used %u KB of 82944, "
                   "free pieces %u KB in %u, second pool %u KB in %u\n",
                   (unsigned)(now / 1000000ULL), (unsigned)doors,
                   (unsigned)(m.uordblks / 1024), (unsigned)(m.fordblks / 1024),
                   (unsigned)m.ordblks,
                   (unsigned)(pool.owned_requested_bytes / 1024U),
                   (unsigned)pool.owned_live_count);
#endif
}

static void list_reserve(CPU *__restrict c, uint32_t list)
{
    const uint32_t stack = c->esp;
    c->ecx = list;
    c->esp -= 4U;
    st32(c->esp, LIST_RESERVE);
    c->esp -= 4U;
    st32(c->esp, 0x2c44a8U);
    __real_sub_002da150(c);
    c->esp = stack;
}

/* vector<EntityState>::reserve, from RoomDescriptor(): nothing to hold yet. */
void __wrap_sub_002da150(CPU *__restrict c)
{
    const uint32_t from = ld32(c->esp);
    if ((from == 0x2c4444U || from == 0x2c44a8U) && !ld32(c->ecx)) {
        c->esp += 8U;
        return;
    }
    __real_sub_002da150(c);
}

/* emplace when full: a first entry goes into a list of the usual size. */
void __wrap_sub_000c3d60(CPU *__restrict c)
{
    const uint32_t list = c->ecx, stack = c->esp;
    if (ld32(list) || c->fault) {
        __real_sub_000c3d60(c);
        return;
    }
    list_reserve(c, list);
    const uint32_t entry = ld32(list);
    if (c->fault || !entry)
        return;
    c->ecx = entry;
    c->esp = stack - 4U;
    st32(c->esp, ld32(stack + 8U));
    c->esp -= 4U;
    st32(c->esp, 0xc3e34U);
    sub_000c0300(c);
    if (c->fault)
        return;
    st32(list + 4U, entry + 0x68U);
    c->eax = entry;
    c->esp = stack + 12U;
}

/* assign(first, last) */
void __wrap_sub_002da780(CPU *__restrict c)
{
    const uint32_t list = c->ecx;
    const uint32_t bytes = ld32(c->esp + 8U) - ld32(c->esp + 4U);
    if (!c->fault && !ld32(list) && bytes && bytes <= LIST_RESERVE * 0x68U) {
        list_reserve(c, list);
        if (c->fault)
            return;
        c->ecx = list;
    }
    __real_sub_002da780(c);
}

/* vector<grid row>: free, and the copy of it at the end of ~RoomDescriptor. */
void __wrap_sub_0001ad80(CPU *__restrict c)
{
    if (ld32(c->ecx) == (uint32_t)(uintptr_t)s_shared_grid)
        grid_set(c->ecx - 0x68U, 0U);
    __real_sub_0001ad80(c);
}

void __wrap_sub_002c46a0(CPU *__restrict c)
{
    if (grid_is_shared(c->ecx))
        grid_set(c->ecx, 0U);
    __real_sub_002c46a0(c);
}
#endif

/* Index of a slot in the state being reset, or SLOTS. */
static uint32_t slot_index(uint32_t slot)
{
    const uint32_t offset = slot - (s_state + SLOTS_AT);
    if (offset >= SLOTS * SLOT_BYTES || offset % SLOT_BYTES)
        return SLOTS;
    return offset / SLOT_BYTES;
}

/* What 002c4260 followed by 003063a0 leaves in the slot's own fields. */
static void slot_reset_fields(uint32_t slot, uint32_t temporary)
{
    uint32_t *w = words(slot);
    w[0] = w[1] = w[2] = 0xffffffffU;
    for (uint32_t i = 0x0cU / 4U; i < 0x1cU / 4U; ++i) w[i] = 0U;
    for (uint32_t i = 0x1cU / 4U; i < 0x3cU / 4U; ++i) w[i] = 0xffffffffU;
    for (uint32_t i = 0x3cU / 4U; i < 0x68U / 4U; ++i) w[i] = 0U;
    for (uint32_t i = 0x94U / 4U; i < 0xa4U / 4U; ++i) w[i] = 0U;
    /* The constructor leaves these eight bytes alone; the move copies them. */
    w[0xa4U / 4U] = ld32(temporary + 0xa4U);
    w[0xa8U / 4U] = ld32(temporary + 0xa8U);
    w[0xacU / 4U] = 0xffffffffU;
    w[0xb0U / 4U] = 0U;
    w[0xb4U / 4U] = 0xffffffffU;
}

void __wrap_sub_002c4260(CPU *__restrict c)
{
    s_pending = 0U;
    if (ld32(c->esp) != RET_CONSTRUCT || c->fault) {
        __real_sub_002c4260(c);
        return;
    }
    const uint32_t temporary = c->ecx, frame = c->ebp, index = c->edi;
    const uint32_t state = ld32(frame - FRAME_STATE);
    const uint32_t slot = ld32(frame - FRAME_CURSOR) - 8U;
    if (index == 0U || s_owner != c || s_state != state) {
        memset(s_default_grid, 0, sizeof s_default_grid);
        s_owner = c;
        s_state = state;
#if COMPACT
        shared_grid_check();
        memory_log();
#endif
    }
    if (temporary != frame - FRAME_TEMP || index >= SLOTS ||
        slot_index(slot) != index || !grid_shape(slot) ||
        !lists_empty(slot) || !fresh_capacity(slot)) {
        COUNT(1);
        __real_sub_002c4260(c);
        return;
    }
    COUNT(0);
    /* The caller destroys the temporary: null buffers are skipped, the set's
     * head node is read and freed, so that one has to be real. */
    const uint32_t stack = c->esp;
    c->esp = stack - 4U;
    st32(c->esp, 0x14U);
    c->esp -= 4U;
    st32(c->esp, 0x2c4394U);
    sub_005eacf8(c);
    c->esp = stack;
    const uint32_t head = c->eax;
    if (c->fault || !head)
        return;
    st32(head, head);
    st32(head + 4U, head);
    st32(head + 8U, head);
    st16(head + 0xcU, 0x101U);
    for (uint32_t at = 0x68U; at < 0x80U; at += 4U) st32(temporary + at, 0U);
    st32(temporary + 0x80U, head);
    for (uint32_t at = 0x84U; at < 0x94U; at += 4U) st32(temporary + at, 0U);

    slot_reset_fields(slot, temporary);
#if COMPACT
    if (is_rewind(state)) {
        grid_share(c, slot);
        if (c->fault)
            return;
    } else
#endif
        grid_make_default(ld32(slot + 0x68U));
    s_pending = slot;
    c->eax = temporary;
    c->ecx = 0U;
    c->esp = stack + 4U;
    if (!atomic_flag_test_and_set_explicit(&s_reported, memory_order_relaxed))
        isaac_vita_log("[kage-vita] Room backup fast path engaged neon=%u\n",
                       (unsigned)ROOM_BACKUP_NEON);
}

void __wrap_sub_003063a0(CPU *__restrict c)
{
    const uint32_t slot = c->ecx, pending = s_pending;
    const int reset = ld32(c->esp) == RET_MOVE && s_owner == c;
    s_pending = 0U;
    if (reset && pending && pending == slot) {
        c->eax = slot;
        c->esp += 8U;
    } else {
        __real_sub_003063a0(c);
        if (!reset || c->fault)
            return;
#if COMPACT
        if (is_rewind(s_state) && slot_index(slot) < SLOTS)
            grid_share(c, slot);
#endif
    }
    const uint32_t index = slot_index(slot);
    if (index < SLOTS)
        s_default_grid[index] = 1U;
}

void __wrap_sub_002cc5b0(CPU *__restrict c)
{
    if (ld32(c->esp) != RET_COPY || c->fault) {
#if COMPACT
        if (grid_is_shared(c->ecx))
            grid_set(c->ecx, 0U);
#endif
        __real_sub_002cc5b0(c);
        return;
    }
    const uint32_t to = c->ecx, from = ld32(c->esp + 4U);
    uint32_t known_default = 0U;
    if (s_owner == c) {
        const uint32_t index = slot_index(to);
        if (index < SLOTS) {
            known_default = s_default_grid[index];
            s_default_grid[index] = 0U; /* one copy per reset */
        }
    }
    if (!known_default || to == from || !grid_shape(to) || !grid_shape(from) ||
        !lists_empty(to) || !lists_empty(from)
#if COMPACT
        || (grid_is_shared(to) && !grid_is_default(ld32(from + 0x68U)))
#endif
        ) {
        COUNT(3);
#if COMPACT
        /* The original allocates a grid for a list without one. */
        if (grid_is_shared(to))
            grid_set(to, 0U);
#endif
        __real_sub_002cc5b0(c);
        return;
    }
    COUNT(2);
    memcpy(words(to), words(from), 0x68U);
    memcpy(words(to + 0x94U), words(from + 0x94U), SLOT_BYTES - 0x94U);
#if COMPACT
    if (!grid_is_shared(to))
#endif
        grid_copy_over_default(ld32(to + 0x68U), ld32(from + 0x68U));
    c->eax = to;
    c->esp += 8U;
}
