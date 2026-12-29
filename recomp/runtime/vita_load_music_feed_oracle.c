/* Host oracle of ISAAC_VITA_LOAD_MUSIC_FEED (test_load_music_feed.py).
 * The queue model at the end uses made-up load times, not device ones. */
#define _GNU_SOURCE
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/mman.h>

#include "guest.h"
#include "host_vita_audio.h"
#include "host_vita_audio_cooperative.h"

#define BYTES 0x00800000U
#define FLOOR (GUEST_IMAGE_BASE + 0x007c0000U)
#define CEILING (GUEST_IMAGE_BASE + 0x007ff000U)

void __real_sub_0056c7e0(CPU *__restrict c);
void __wrap_sub_0056c7e0(CPU *__restrict c);

static uint64_t s_now = 1000000U, s_queued_until, s_dry_us;
static unsigned s_updates, s_failures;
static int s_load_faults;
static uint32_t s_load_us;

#define CHECK(x) do { if (!(x)) { ++s_failures; \
    printf("CHECK failed %d: %s\n", __LINE__, #x); } } while (0)

uint64_t isaac_vita_get_process_time(void) { return s_now; }
int isaac_vita_audio_manager_is_active(void) { return 1; }
void isaac_vita_log(const char *format, ...) { (void)format; }
void guest_fault(CPU *__restrict c, uint32_t address, const char *what)
{
    c->fault_addr = address;
    c->fault = what;
    c->stop_kind = GUEST_RUN_FAULT;
}

/* Sound::Manager::Update: trashes the CPU, queues up to 1.5 s of music. */
void guest_call(CPU *__restrict c, uint32_t target)
{
    uint32_t esp;

    CHECK(target == GUEST_IMAGE_BASE + ISAAC_VITA_AUDIO_MANAGER_UPDATE_RVA);
    ++s_updates;
    if (s_now > s_queued_until) {
        s_dry_us += s_now - s_queued_until;
        s_queued_until = s_now;
    }
    s_queued_until += 370000U;
    if (s_queued_until > s_now + 1500000U)
        s_queued_until = s_now + 1500000U;
    s_now += 2000U;
    (void)gpop(c);
    esp = c->esp;
    memset(c->r, 0xa5, sizeof c->r);
    memset(c->x, 0x5a, sizeof c->x);
    c->st_top = 6;
    c->last_error = 1U;
    c->esp = esp;
}

/* ImageManager::Load: `ret 0x10`, result in EAX. */
void __real_sub_0056c7e0(CPU *__restrict c)
{
    s_now += s_load_us;
    c->esp += 0x14U;
    c->eax = 0x1234U;
    if (s_load_faults)
        guest_fault(c, 1U, "load");
}

static void fresh(CPU *c)
{
    memset(c, 0, sizeof *c);
    memset(c->r, 0x11, sizeof c->r);
    c->esp = CEILING - 0x1000U;
    c->stop_kind = GUEST_RUN_RETURNED;
    c->stack_owner = c;
    c->stack_floor = FLOOR;
    c->stack_ceiling = CEILING;
    c->stack_low_water = CEILING - 0x1000U;
}

static uint64_t dry_during_load(CPU *c, int fed)
{
    unsigned i;

    s_now += 10000000U;
    s_dry_us = 0U;
    s_queued_until = s_now + 1500000U;
    isaac_vita_load_music_feed_own(fed ? c : NULL);
    for (i = 0U; i < 60U; ++i) {            /* 60 images of 50 ms: 3 s */
        fresh(c);
        __wrap_sub_0056c7e0(c);
    }
    if (s_now > s_queued_until)
        s_dry_us += s_now - s_queued_until;
    return s_dry_us;
}

int main(void)
{
    static CPU c, other, want;
    uint32_t manager = GUEST_IMAGE_BASE + ISAAC_VITA_AUDIO_MANAGER_RVA;
    uint64_t without, with;

    if (mmap((void *)(uintptr_t)GUEST_IMAGE_BASE, BYTES,
             PROT_READ | PROT_WRITE,
             MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED_NOREPLACE, -1, 0) !=
            (void *)(uintptr_t)GUEST_IMAGE_BASE) {
        puts("map failed");
        return 2;
    }
    st8(manager + ISAAC_VITA_AUDIO_MANAGER_RUNNING_OFFSET, 1U);
    s_load_us = 50000U;

    fresh(&c);                               /* before any Level::Init */
    __wrap_sub_0056c7e0(&c);
    CHECK(s_updates == 0U && c.eax == 0x1234U);

    isaac_vita_load_music_feed_own(&c);      /* game thread: fed, CPU intact */
    fresh(&c);
    want = c;
    want.esp += 0x14U;
    want.eax = 0x1234U;
    __wrap_sub_0056c7e0(&c);
    want.stack_low_water = c.stack_low_water;
    CHECK(s_updates == 1U && memcmp(&c, &want, sizeof c) == 0);

    fresh(&c);                               /* throttled inside 50 ms */
    s_load_us = 10000U;
    __wrap_sub_0056c7e0(&c);
    CHECK(s_updates == 1U);
    s_load_us = 50000U;

    fresh(&other);                           /* another CPU */
    __wrap_sub_0056c7e0(&other);
    CHECK(s_updates == 1U);

    fresh(&c);                               /* deep guest stack */
    c.esp = c.stack_low_water = FLOOR + 0x8000U;
    __wrap_sub_0056c7e0(&c);
    CHECK(s_updates == 1U && !c.fault);

    fresh(&c);                               /* a fault in Load stays */
    s_load_faults = 1;
    __wrap_sub_0056c7e0(&c);
    CHECK(s_updates == 1U && c.fault != NULL);
    s_load_faults = 0;

    without = dry_during_load(&c, 0);
    with = dry_during_load(&c, 1);
    CHECK(without > 1000000U && with == 0U);
    printf("LOAD MUSIC FEED %s: modelled 3 s load, silence %u ms -> %u ms\n",
           s_failures ? "FAIL" : "PASS", (unsigned)(without / 1000U),
           (unsigned)(with / 1000U));
    return s_failures != 0U;
}
