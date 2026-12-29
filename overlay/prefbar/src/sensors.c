/*
 * PrefBar 0.4.2 console sensor readings, extracted for RKFG.
 * Copyright (C) 2026 X1NONs and the authors named in CREDITS.md
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Source: src/ps5/telemetry/prefbar_telemetry.c. Modified 2026-12-28: only the
 * sensor sections are kept, debug events are dropped, sensors_sample() added.
 */
#include "sensors.h"
#include <ps5/kernel.h>
#include <ps5/nid.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#define MAX_THREADS 3072
#define SOC_CLOCK_DOMAINS 32
#define dbg_event(...) ((void)0)
#define DBG_WARN 0
typedef struct
{
    int64_t sec, nsec;
} ps_ts;
struct ps_proc_stats
{                    /* 0x28 bytes, per thread  */
    int32_t lo_data; /* 0x00 */
    uint32_t td_tid; /* 0x04 */
    ps_ts user;      /* 0x08 user CPU time      */
    ps_ts sys;       /* 0x18 system CPU time    */
};
typedef char ps_stats_size_check[(sizeof(struct ps_proc_stats) == 0x28) ? 1 : -1];

extern int sceKernelGetCpuTemperature(int *) __attribute__((weak));
extern int sceKernelGetSocSensorTemperature(int, int *) __attribute__((weak));
extern int sceKernelGetCurrentFanDuty(uint16_t *, uint64_t *) __attribute__((weak));
extern int sceKernelGetSocPowerConsumption(void *) __attribute__((weak));
extern long sceKernelGetCpuFrequency(void) __attribute__((weak));
extern int sceKernelGetSocClock(uint32_t *) __attribute__((weak));
extern int sceKernelGetCpuUsage(struct ps_proc_stats *, int32_t *) __attribute__((weak));
extern int sceKernelGetThreadName(uint32_t, char *) __attribute__((weak));
extern int get_page_table_stats(int, int, int *, int *) __attribute__((weak));
#define SYM_PRESENT(f) ((void *)(f) != NULL)

typedef int (*soc_power_api_t)(void *);
typedef long (*cpu_frequency_api_t)(void);
typedef int (*soc_clock_api_t)(uint32_t *);

static soc_power_api_t g_soc_power_api;
static cpu_frequency_api_t g_cpu_frequency_api;
static soc_clock_api_t g_soc_clock_api;

/* Resolve optional libkernel exports by name, then by NID. The weak import is
 * preferred; fallbacks cover SDK/import-table combinations that omit a symbol. */
static intptr_t resolve_kernel_api(const char *name)
{
    const pid_t pid = getpid();
    uint32_t handle = 0;

    if (kernel_dynlib_handle(pid, "libkernel_sys.sprx", &handle) == 0 && handle)
    {
        intptr_t address = kernel_dynlib_dlsym(pid, handle, name);
        if (!address)
        {
            char nid[12];
            if (nid_encode(name, nid))
                address = kernel_dynlib_resolve(pid, handle, nid);
        }
        if (address)
            return address;
    }

    /* libkernel.sprx is handle 1 in PrefBar's existing symbol lookup path. */
    handle = 1;
    intptr_t address = kernel_dynlib_dlsym(pid, handle, name);
    if (!address)
    {
        char nid[12];
        if (nid_encode(name, nid))
            address = kernel_dynlib_resolve(pid, handle, nid);
    }
    return address;
}

static void resolve_soc_power_api(void)
{
    if (sceKernelGetSocPowerConsumption)
    {
        g_soc_power_api = sceKernelGetSocPowerConsumption;
        return;
    }
    intptr_t address = resolve_kernel_api("sceKernelGetSocPowerConsumption");
    if (address)
        g_soc_power_api = (soc_power_api_t)(uintptr_t)address;
}

static void resolve_clock_apis(void)
{
    if (sceKernelGetCpuFrequency)
        g_cpu_frequency_api = sceKernelGetCpuFrequency;
    else
    {
        intptr_t address = resolve_kernel_api("sceKernelGetCpuFrequency");
        if (address)
            g_cpu_frequency_api = (cpu_frequency_api_t)(uintptr_t)address;
    }

    if (sceKernelGetSocClock)
        g_soc_clock_api = sceKernelGetSocClock;
    else
    {
        intptr_t address = resolve_kernel_api("sceKernelGetSocClock");
        if (address)
            g_soc_clock_api = (soc_clock_api_t)(uintptr_t)address;
    }
}

static int soc_power_api_present(void)
{
    return g_soc_power_api != NULL;
}

static int soc_power_read(void *out)
{
    return g_soc_power_api ? g_soc_power_api(out) : -1;
}

static int cpu_frequency_api_present(void)
{
    return g_cpu_frequency_api != NULL;
}

static long cpu_frequency_read(void)
{
    return g_cpu_frequency_api ? g_cpu_frequency_api() : -1;
}

static int soc_clock_api_present(void)
{
    return g_soc_clock_api != NULL;
}

static int soc_clock_read(uint32_t *domains)
{
    return g_soc_clock_api ? g_soc_clock_api(domains) : -1;
}
typedef struct
{ /* CPU-usage tracking state */
    uint32_t idle_tid[NCORES];
    int idle_mask; /* bit i = idle thread i known */
    int scanned;   /* complete idle-thread scan; retry while cores are missing */
    double prev_idle_s[NCORES];
    uint64_t prev_t_ns[NCORES];
    unsigned prev_core_mask;
    ps_ts raw_user[NCORES], raw_sys[NCORES]; /* last raw idle-thread times (diag) */
    int raw_found, raw_nthreads;
} cpuu_t;

static struct ps_proc_stats g_threads[MAX_THREADS];

static double ts_sec(ps_ts t) { return (double)t.sec + (double)t.nsec / 1e9; }

static void cpu_usage_sample(cpuu_t *c, sensors_t *s, uint64_t t_ns)
{
    if (!SYM_PRESENT(sceKernelGetCpuUsage))
        return;
    int32_t n = MAX_THREADS;
    if (sceKernelGetCpuUsage(g_threads, &n) != 0 || n <= 0)
        return;
    if (n > MAX_THREADS)
        n = MAX_THREADS;

    /* Discover idle threads once all cores are known; retry incomplete scans. */
    const unsigned all_cores_mask = (1u << NCORES) - 1u;
    if ((!c->scanned || (unsigned)c->idle_mask != all_cores_mask) &&
        SYM_PRESENT(sceKernelGetThreadName))
    {
        for (int i = 0; i < n; i++)
        {
            char name[0x40];
            int core = -1;
            memset(name, 0, sizeof name);
            if (sceKernelGetThreadName(g_threads[i].td_tid, name) == 0 &&
                sscanf(name, "SceIdleCpu%d", &core) == 1 &&
                core >= 0 && core < NCORES &&
                !(c->idle_mask & (1 << core)))
            {
                c->idle_tid[core] = g_threads[i].td_tid;
                c->idle_mask |= 1 << core;
            }
        }
        c->scanned = (unsigned)c->idle_mask == all_cores_mask;
    }
    if (!c->idle_mask)
        return;

    double idle_s[NCORES] = {0};
    int found = 0;
    for (int core = 0; core < NCORES; core++)
    {
        if (!(c->idle_mask & (1 << core)))
            continue;
        for (int i = 0; i < n; i++)
        {
            if (g_threads[i].td_tid == c->idle_tid[core])
            {
                idle_s[core] = ts_sec(g_threads[i].user) + ts_sec(g_threads[i].sys);
                c->raw_user[core] = g_threads[i].user;
                c->raw_sys[core] = g_threads[i].sys;
                found |= 1 << core;
                break;
            }
        }
    }

    c->raw_found = found;
    c->raw_nthreads = n;
    double sum = 0.0;
    int cnt = 0;
    for (int core = 0; core < NCORES; core++)
    {
        const unsigned bit = 1u << core;
        s->core_ok[core] = 0;
        if (!(found & (int)bit))
        {
            /* A disappeared idle thread must be rediscovered, not replaced
             * by a zero-valued sample that corrupts its next delta. */
            if (c->idle_mask & (int)bit)
            {
                c->idle_mask &= ~(int)bit;
                c->prev_core_mask &= ~bit;
                c->scanned = 0;
            }
            continue;
        }

        if ((c->prev_core_mask & bit) && t_ns > c->prev_t_ns[core])
        {
            const double dt =
                (double)(t_ns - c->prev_t_ns[core]) / 1e9;
            double idle =
                (idle_s[core] - c->prev_idle_s[core]) / dt;
            s->dbg_ratio[core] = (float)idle; /* before clamping */
            s->dbg_dt = dt;
            s->dbg_have = 1;
            if (idle > 1.0)
                idle = 1.0;
            if (idle < 0.0)
                idle = 0.0;
            s->core[core] = (float)((1.0 - idle) * 100.0);
            s->core_ok[core] = 1;
            sum += s->core[core];
            cnt++;
        }

        /* Update only cores present in this sample. Each core keeps its own
         * timestamp so a temporarily missing thread does not skew the delta. */
        c->prev_idle_s[core] = idle_s[core];
        c->prev_t_ns[core] = t_ns;
        c->prev_core_mask |= bit;
    }
    if (cnt)
    {
        s->cpu_avg = (float)(sum / cnt);
        s->ncores_known = cnt;
        s->have_cpu = 1;
    }
}

/* Validate memory-pool readings before displaying them. */
#define POOL_MAX_MB 20480
#define POOL_HOLD_TICKS 5

typedef struct
{
    int valid, total, fr, bad_run;
} pool_hold_t;

static pool_hold_t g_pool_ram, g_pool_vram;

static int pool_sane(int total, int fr)
{
    return total > 0 && total <= POOL_MAX_MB && fr >= 0 && fr <= total;
}

static int pool_read(int type, pool_hold_t *h, const char *key, int *total, int *fr)
{
    int t = 0, f = 0, rc = -1;
    if (SYM_PRESENT(get_page_table_stats))
        rc = get_page_table_stats(1, type, &t, &f);

    if (rc != -1 && pool_sane(t, f))
    {
        h->valid = 1;
        h->total = t;
        h->fr = f;
        h->bad_run = 0;
        *total = t;
        *fr = f;
        return 1;
    }

    if (rc != -1)
        dbg_event(DBG_WARN, key, "pool read rejected: rc=%d total=%d free=%d (%s)",
                  rc, t, f,
                  h->valid && h->bad_run < POOL_HOLD_TICKS ? "holding last good value" : "row hidden");

    if (h->valid && ++h->bad_run <= POOL_HOLD_TICKS)
    {
        *total = h->total;
        *fr = h->fr;
        return 1;
    }

    h->valid = 0;
    return 0;
}

static void sensors_read(sensors_t *s, cpuu_t *c, uint64_t t_ns, int cpu_load)
{
    memset(s, 0, sizeof *s);

    int v = 0;
    if (SYM_PRESENT(sceKernelGetCpuTemperature) && sceKernelGetCpuTemperature(&v) == 0 && v > 0)
    {
        s->have_cpu_temp = 1;
        s->cpu_temp = v;
    }
    v = 0;
    if (SYM_PRESENT(sceKernelGetSocSensorTemperature) &&
        sceKernelGetSocSensorTemperature(0, &v) == 0 && v > 0)
    {
        s->have_soc_temp = 1;
        s->soc_temp = v;
    }

    /* SoC sensor channel 2 is used for the M.2 NVMe expansion drive. Keep
     * it independent from sensor 0 and reject implausible/unavailable values. */
    s->m2_temp_rc = -1;
    if (SYM_PRESENT(sceKernelGetSocSensorTemperature))
    {
        s->m2_temp_api_present = 1;
        v = 0;
        s->m2_temp_rc = sceKernelGetSocSensorTemperature(2, &v);
        s->m2_temp_raw = v;
        if (s->m2_temp_rc == 0 && v >= 20 && v <= 130)
        {
            s->have_m2_temp = 1;
            s->m2_temp = v;
        }
    }

    /* CPU frequency API returns Hz; SoC clock domain 20 reports GPU MHz. */
    if (cpu_frequency_api_present())
    {
        const long cpu_hz = cpu_frequency_read();
        if (cpu_hz >= 100000000L && cpu_hz <= 10000000000L)
        {
            s->cpu_clock_mhz = (int)((cpu_hz + 500000L) / 1000000L);
            s->have_cpu_clock = 1;
        }
    }
    if (soc_clock_api_present())
    {
        uint32_t domains[SOC_CLOCK_DOMAINS] = {0};
        if (soc_clock_read(domains) == 0 &&
            domains[20] >= 100u && domains[20] <= 5000u)
        {
            s->gpu_clock_mhz = (int)domains[20];
            s->have_gpu_clock = 1;
        }
    }

    uint16_t duty_q10 = 0;
    uint64_t chassis_info = 0;
    if (SYM_PRESENT(sceKernelGetCurrentFanDuty))
    {
        int rc = sceKernelGetCurrentFanDuty(&duty_q10, &chassis_info);
        s->fan_called = 1;
        s->fan_rc = rc;
        s->fan_chassis = chassis_info;
        s->fan_duty_q10 = duty_q10;
        /* The API reports Q10 duty (0..1024), not tachometer RPM. */
        if (rc == 0 && duty_q10 <= 1024u)
        {
            s->have_fan = 1;
            s->fan = (int)(((uint32_t)duty_q10 * 100u + 512u) / 1024u);
        }
    }

    /* SoC power API exposes milliwatt lanes in a 28-word output block.
     * The eight aggregate lanes are at offsets 0, 3, ... 21. */
    if (soc_power_api_present())
    {
        uint32_t raw[28] = {0};
        if (soc_power_read(raw) == 0)
        {
            uint64_t total_mw = 0;
            for (int lane = 0; lane < 8; ++lane)
                total_mw += raw[lane * 3];
            if (total_mw > 0)
            {
                s->power_w = (float)total_mw / 1000.0f;
                s->have_power = 1;
            }
        }
    }

    /* The only costly reading: it walks every thread on the console. */
    if (cpu_load)
        cpu_usage_sample(c, s, t_ns);
    else
        c->prev_core_mask = 0;

    int total = 0, fr = 0;
    if (pool_read(1, &g_pool_ram, "sensors.ram.reject", &total, &fr))
    {
        s->have_ram = 1;
        s->ram_total_mb = total;
        s->ram_used_mb = total - fr;
        s->ram_pct = 100.0f * (float)(total - fr) / (float)total;
    }
    total = 0;
    fr = 0;
    if (pool_read(2, &g_pool_vram, "sensors.vram.reject", &total, &fr))
    {
        s->have_vram = 1;
        s->vram_total_mb = total;
        s->vram_used_mb = total - fr;
        s->vram_pct = 100.0f * (float)(total - fr) / (float)total;
    }
}

void sensors_sample(sensors_t *out, int cpu_load)
{
    static cpuu_t usage;
    static int resolved;
    struct timespec ts;
    if (!resolved)
    {
        resolved = 1;
        resolve_soc_power_api();
        resolve_clock_apis();
    }
    clock_gettime(CLOCK_MONOTONIC, &ts);
    sensors_read(out, &usage, (uint64_t)ts.tv_sec * 1000000000ull + (uint64_t)ts.tv_nsec, cpu_load);
}
