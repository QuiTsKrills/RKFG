/* PrefBar 0.4.2 sensor data, extracted for RKFG. Copyright (C) 2026 X1NONs. SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include <stdint.h>
#define NCORES 8
typedef struct
{
    int have_cpu_temp, cpu_temp;
    int have_soc_temp, soc_temp;
    int have_m2_temp, m2_temp;
    int m2_temp_api_present, m2_temp_rc, m2_temp_raw;
    int have_cpu_clock, cpu_clock_mhz;
    int have_gpu_clock, gpu_clock_mhz;
    int have_fan, fan;
    int have_cpu, ncores_known;
    float core[NCORES], cpu_avg;
    int core_ok[NCORES];
    int have_ram, ram_used_mb, ram_total_mb;
    float ram_pct;
    int have_power;
    float power_w;
    int have_vram;
    float vram_pct;
    int vram_used_mb, vram_total_mb;
    int fan_called, fan_rc;
    uint64_t fan_chassis;
    uint16_t fan_duty_q10; /* API duty is Q10 (0..1024), not RPM */
    int dbg_have;
    double dbg_dt;
    float dbg_ratio[NCORES]; /* unclamped idle/dt (overlay debug) */
} sensors_t;
#ifdef __cplusplus
extern "C"
#endif
void sensors_sample(sensors_t *out, int cpu_load); /* one caller thread, about once a second */
