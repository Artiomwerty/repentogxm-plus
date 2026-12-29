/* Host model of ISAAC_VITA_FULLSPEED_KEEP_SPEED.  Drives the real scheduler
 * with the release flags; prints one line per load, checked by
 * recomp/vita/test_kage_vita_keep_speed.py against a build without the knob.
 * MODEL ONLY: costs are inputs, not device measurements. */
#include "kage_vita_fullspeed_scheduler.h"
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

static uint64_t s_now;
static uint32_t s_disabled;
uint64_t isaac_vita_get_process_time(void) { return s_now; }
int sceKernelDelayThread(unsigned int us) { s_now += us + 60u; return 0; }
void isaac_vita_log(const char *format, ...)
{
    if (strstr(format, "CADENCE30 DISABLE"))
        s_disabled = 1u;
}
int kage_vita_backend_admit_behind_gate(uint32_t *n) { *n = 0u; return 0; }
void kage_vita_backend_admit_behind_refused(
    uint64_t a, uint64_t b, uint64_t c, uint32_t d)
{ (void)a; (void)b; (void)c; (void)d; }
void kage_vita_backend_admit_behind_admitted(void) {}
uint32_t kage_vita_backend_admit_behind_hold_take(void) { return 0u; }

/* Laser rooms: the GPU (or the GL thread) needs s_gpu_us per frame and
 * Present waits until the frame before the last one submitted is done. */
static uint32_t s_gpu_us;
static uint64_t s_gpu_done;

static uint32_t s_rng;
static uint32_t jitter(uint32_t us, uint32_t percent)
{
    uint32_t span = us * percent / 100u;
    s_rng = s_rng * 1664525u + 1013904223u;
    return span ? us - span + (s_rng >> 8) % (2u * span + 1u) : us;
}

/* gap = longest stretch of Game updates without a Render. */
static void run(const char *name, uint32_t update, uint32_t render,
                uint32_t percent, uint32_t stall_us, uint32_t menu)
{
    uint32_t counter = 0u, frame = 0u, updates = 0u, presents = 0u, gap = 0u,
        since = 0u, sec_max = 0u, i, head = 0u, tail = 0u;
    uint64_t start_us = 1000000u, end_us = start_us + 20000000u;
    static uint64_t times[4096];

    s_rng = 1u;
    s_now = start_us;
    s_disabled = 0u;
    s_gpu_done = 0u;
    kage_vita_fullspeed_scheduler_reset();
    for (i = 0u; s_now < end_us; ++i) {
        kage_vita_fullspeed_scheduler_note_loop_head();
        kage_vita_fullspeed_scheduler_note_service();
        s_now += 500u;
        kage_vita_fullspeed_scheduler_note_manager_dispatch();
        kage_vita_fullspeed_scheduler_note_manager_entry(
            0x10000000u, counter, 1u, 0x20000000u, frame);
        /* menu: gameplay for the first 5 s, then no Game::Update. */
        if (!(counter & 1u) && !(menu && s_now > start_us + 5000000u)) {
            kage_vita_fullspeed_scheduler_note_game_update_begin(
                counter, 0x20000000u, frame);
            times[head++ & 4095u] = s_now;
            while (times[tail & 4095u] + 1000000u <= s_now)
                ++tail;
            if (head - tail > sec_max)
                sec_max = head - tail;
            s_now += jitter(update, percent);
            if (stall_us && updates == 200u)
                s_now += stall_us;
            ++frame;
            ++updates;
            if (++since > gap)
                gap = since;
            kage_vita_fullspeed_scheduler_note_game_update_end(
                0x20000000u, frame);
        } else {
            s_now += 500u;
        }
        ++counter;
        if (kage_vita_fullspeed_scheduler_plan_render(
                0x10000000u, counter, 1u, 0x20000000u, frame)) {
            kage_vita_fullspeed_scheduler_note_render_entry();
            kage_vita_fullspeed_scheduler_note_render_body(
                0x10000000u, counter, 1u);
            s_now += jitter(render, percent);
            kage_vita_fullspeed_scheduler_note_present();
            if (s_gpu_us) {
                if (s_gpu_done > s_now)
                    s_now = s_gpu_done;
                s_gpu_done = s_now + s_gpu_us;
            }
            kage_vita_fullspeed_scheduler_note_render_return();
            ++presents;
            since = 0u;
        }
    }
    {
        double sec = (double)(s_now - start_us) / 1e6;
        printf("%s update=%u render=%u ups=%.2f fps=%.2f gap=%u secmax=%u "
               "disabled=%u\n", name, update, render, updates / sec,
               presents / sec, gap, sec_max, s_disabled);
    }
}

int main(void)
{
    static const uint32_t load[][2] = {
        {5000, 8000}, {8000, 14000}, {8000, 20000}, {10000, 26000},
        {12000, 28000}, {15000, 30000}, {18000, 30000}, {12000, 45000},
        {20000, 35000}, {28000, 15000}, {36000, 12000}};
    uint32_t i;

    for (i = 0u; i < sizeof load / sizeof *load; ++i) {
        run("steady", load[i][0], load[i][1], 0u, 0u, 0u);
        run("jitter", load[i][0], load[i][1], 20u, 0u, 0u);
    }
    run("stall", 12000u, 28000u, 0u, 800000u, 0u);
    run("menu", 12000u, 28000u, 0u, 0u, 1u);
    for (s_gpu_us = 30000u; s_gpu_us <= 90000u; s_gpu_us += 20000u) {
        char name[16];

        snprintf(name, sizeof name, "gpu%u", s_gpu_us / 1000u);
        run(name, 12000u, 10000u, 10u, 0u, 0u);
    }
    s_gpu_us = 0u;
    run("lightmenu", 5000u, 8000u, 0u, 0u, 1u);
    return 0;
}
