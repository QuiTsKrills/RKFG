// SPDX-License-Identifier: GPL-3.0-or-later
#include "overlay/overlay.hpp"
#include "profile.hpp"
#include "ps5_injection.hpp"
#include "ps5_platform.hpp"
#include "sensors.h"
#include "flips.h"
#include "prefbar/telemetry_wire.h"
#include <arpa/inet.h>
#include <algorithm>
#include <atomic>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <netinet/in.h>
#include <pthread.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

namespace rkfg::overlay {
namespace {
std::atomic<bool> g_want{false};
std::atomic<int> g_state{0}; // see Control::ovlState
std::atomic<bool> g_game{false};     // a game is running
std::atomic<bool> g_frozen{false};   // it was drawing and has stopped
std::atomic<bool> g_disabled{false}; // /data/rkfg/disable exists
std::atomic<bool> g_busy{false};     // ShellUI is being changed right now
std::atomic<bool> g_cpu_load{true};
int g_fd = -1;
uint64_t g_seq = 0;
bool g_stopped = false;
pthread_mutex_t g_sensor_lock = PTHREAD_MUTEX_INITIALIZER;
sensors_t g_sensors{};
std::atomic<bool> g_read_sensors{false}, g_read_flips{false};
std::atomic<unsigned> g_session{0}; // changes when a game starts or closes
flips_t g_flips{-1, -1, -1};
constexpr char kDisable[] = "/data/rkfg/disable";
constexpr char kLog[] = "/data/rkfg/rkfg-ovl.log";
constexpr uint64_t kStartWaitUs = 3000000; // let a starting game settle first
constexpr uint64_t kFrozenNs = 5000000000; // longer than a normal loading hitch
int g_control = -1;

void log_line(const char* fmt, ...)
{
    FILE* f = fopen(kLog, "a");
    if (!f) return;
    va_list ap;
    va_start(ap, fmt);
    vfprintf(f, fmt, ap);
    va_end(ap);
    fputc('\n', f);
    fclose(f);
}

uint64_t now_us()
{
    timespec t{};
    clock_gettime(CLOCK_MONOTONIC, &t);
    return uint64_t(t.tv_sec) * 1000000 + t.tv_nsec / 1000;
}

// /system_tmp is lost on reboot; keep the renderer's own log next to ours.
void copy_renderer_log()
{
    static off_t copied = -1;
    struct stat s{};
    if (stat("/system_tmp/prefbar_shellui.log", &s) || s.st_size == copied ||
        s.st_size > 256 * 1024)
        return;
    FILE* in = fopen("/system_tmp/prefbar_shellui.log", "rb");
    if (!in) return;
    if (FILE* out = fopen("/data/rkfg/rkfg-renderer.log", "wb")) {
        char b[4096];
        for (size_t n; (n = fread(b, 1, sizeof b, in)) > 0;) fwrite(b, 1, n, out);
        fclose(out);
        copied = s.st_size;
    }
    fclose(in);
}

// Injection can take a while, so it stays off the web loop. As in PrefBar, the
// renderer is only installed once a game and ShellUI have both been stable.
void* worker(void*)
{
    using namespace prefbar::ps5;
    GameSessionTracker game(3, 2000000);
    pid_t shell = -1;
    unsigned stable = 0, ticks = 0, crashes = 0;
    uint64_t first_crash = 0;
    bool online = false, was_game = false, seen_none = false;
    uint64_t show_at = 0;
    // Listing every process is not free: slower once everything is in place.
    for (;; usleep(online && g_game ? 1000000 : 500000)) {
        if (++ticks % 10 == 0) copy_renderer_log();
        const bool disabled = access(kDisable, F_OK) == 0;
        if (disabled != g_disabled) {
            g_disabled = disabled;
            log_line(disabled ? "disabled by %s" : "%s removed, enabled again", kDisable);
        }
        if (!g_want || disabled) {
            seen_none = false; // switched on later, in the middle of a game: no wait
            continue;
        }
        const pid_t pid = observe_shellui_pid();
        if (pid != shell) {
            if (shell > 0) {
                log_line("ShellUI pid %d -> %d", shell, pid);
                // It restarted with our renderer inside. Twice in ten minutes
                // is a pattern, so stop putting it back.
                if (online) {
                    const uint64_t t = now_us();
                    if (!crashes || t - first_crash > 600000000) {
                        crashes = 0;
                        first_crash = t;
                    }
                    if (++crashes == 2)
                        log_line("ShellUI restarted twice with the overlay loaded: giving up until RKFG is started again");
                }
            }
            shell = pid;
            stable = 0;
            online = false;
            g_state = crashes >= 2 ? -1 : 0;
        } else if (pid > 0 && stable < 3) {
            ++stable;
        }
        const ProcessLookupResult found = find_game_process(
            game.active() ? &game.identity() : nullptr,
            game.active() ? game.active_pid() : -1);
        GameProcessObservation o{};
        o.scan_complete = found.size_query_rc == 0 && found.data_query_rc == 0;
        o.launch_pid = found.pid;
        o.launch_identity = found.launch_identity;
        memcpy(o.launch_command, found.launch_command, sizeof found.launch_command);
        o.launch_ambiguous = found.launch_ambiguous;
        o.tracked_pid = found.tracked_pid;
        o.tracked_process_count = found.tracked_process_count;
        o.tracked_identity = found.tracked_identity;
        memcpy(o.tracked_command, found.tracked_command, sizeof found.tracked_command);
        (void)game.update(o, now_us());
        if (o.scan_complete && !game.active() && found.pid <= 0) seen_none = true;
        if (game.active() != was_game) {
            was_game = game.active();
            show_at = seen_none ? now_us() + kStartWaitUs : 0;
            if (was_game) seen_none = false;
            log_line(was_game ? "game running: %s" : "game closed",
                     game.identity().title_id);
        }
        const bool ready = was_game && now_us() >= show_at;
        if (ready != g_game) {
            g_game = ready;
            ++g_session;
        }
        if (online || !ready || stable < 3 || crashes >= 2) continue;
        g_busy = true;
        // quit() may have started meanwhile; it only waits once g_busy is set.
        online = g_want && ensure_shellui_renderer();
        g_busy = false;
        if (!online && !g_want) continue;
        g_state = online ? 1 : -1;
        copy_renderer_log();
    }
    return nullptr;
}

// Separate from the injection worker, which can block for a minute.
void* sensor_worker(void*)
{
    for (;; usleep(1000000)) {
        static sensors_t now;
        static bool on = false;
        if (!g_read_sensors) {
            if (on) { // never show old readings later
                on = false;
                pthread_mutex_lock(&g_sensor_lock);
                g_sensors = {};
                pthread_mutex_unlock(&g_sensor_lock);
            }
            continue;
        }
        on = true;
        sensors_sample(&now, g_cpu_load);
        static bool logged = false;
        if (!logged && now.have_cpu) {
            logged = true;
            log_line("sensors: cpu=%d cpu_temp=%d cpu_clock=%d soc_temp=%d gpu_clock=%d "
                     "ram=%d vram=%d fan=%d power=%d ssd=%d",
                     now.have_cpu, now.have_cpu_temp, now.have_cpu_clock, now.have_soc_temp,
                     now.have_gpu_clock, now.have_ram, now.have_vram, now.have_fan,
                     now.have_power, now.have_m2_temp);
        }
        pthread_mutex_lock(&g_sensor_lock);
        g_sensors = now;
        pthread_mutex_unlock(&g_sensor_lock);
    }
    return nullptr;
}

// Every flip is timed, which is what makes a real 1% low possible. The same
// clock notices a game that has stopped drawing.
void* flip_worker(void*)
{
    unsigned session = 0;
    uint64_t report = 0, drawn = 0; // drawn: last report with new frames
    auto publish = [](flips_t f) {
        pthread_mutex_lock(&g_sensor_lock);
        g_flips = f;
        pthread_mutex_unlock(&g_sensor_lock);
    };
    auto frozen = [](bool v) {
        if (v == g_frozen) return;
        g_frozen = v;
        log_line(v ? "game stopped drawing: overlay hidden" : "game is drawing again");
    };
    for (;;) {
        const uint64_t t = now_us() * 1000;
        if (session != g_session) {
            session = g_session;
            flips_reset();
            g_frozen = false;
            report = drawn = 0;
        }
        const int wait = g_read_flips ? flips_poll(t) : -1;
        if (wait < 0) {
            // Off, or no display counter (normal on the home screen).
            flips_reset();
            publish({-1, -1, -1});
            g_frozen = false;
            report = drawn = 0;
            usleep(500000);
            continue;
        }
        if (!report) report = t + 1000000000;
        if (t >= report) {
            report = t + 1000000000;
            const flips_t f = flips_read(t);
            publish(f);
            if (f.fps > 0) {
                drawn = t;
                frozen(false);
            } else if (drawn && t - drawn > kFrozenNs) {
                frozen(true);
            }
        }
        usleep(wait);
    }
    return nullptr;
}

// Triple touchpad clicks arrive here from the renderer.
void poll_touchpad(Control& c, double now)
{
    static double retry = 0;
    if (c.prefLive) { // the port is PrefBar's
        if (g_control >= 0) close(g_control);
        g_control = -1;
        return;
    }
    if (g_control < 0) {
        if (now < retry) return;
        retry = now + 5;
        const int fd = socket(AF_INET, SOCK_DGRAM, 0);
        if (fd < 0) return;
        sockaddr_in a{};
        a.sin_family = AF_INET;
        a.sin_port = htons(PREFBAR_CONTROL_PORT);
        a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
        if (bind(fd, reinterpret_cast<sockaddr*>(&a), sizeof a)) { close(fd); return; }
        g_control = fd;
    }
    char b[48];
    for (ssize_t n; (n = recv(g_control, b, sizeof b - 1, MSG_DONTWAIT)) > 0;) {
        b[n] = 0;
        if (!strcmp(b, "PBCTL1:OVERLAY:ON")) c.prefEnabled = true;
        else if (!strcmp(b, "PBCTL1:OVERLAY:OFF")) c.prefEnabled = false;
    }
}

// One row of PrefBar's PC card: a category label, then coloured cells.
struct Row {
    char text[PREFBAR_ROW_LEN] = "";
    unsigned char category;
    const char* label;
    Row(unsigned char c, const char* l) : category(c), label(l) {}
    __attribute__((format(printf, 3, 4))) void cell(unsigned char style, const char* fmt, ...)
    {
        size_t n = strlen(text);
        if (!n && label)
            n = snprintf(text, sizeof text, "%c%s", category, label);
        if (n + 3 >= sizeof text) return;
        if (n) text[n++] = PREFBAR_CELL_SEP;
        text[n++] = char(style);
        va_list ap;
        va_start(ap, fmt);
        vsnprintf(text + n, sizeof text - n, fmt, ap);
        va_end(ap);
    }
};

void send_rows(const Row* rows, int count, int corner, int font, bool visible)
{
    if (g_fd < 0) g_fd = socket(AF_INET, SOCK_DGRAM, 0);
    if (g_fd < 0) return;
    prefbar_wire_t p;
    memset(&p, 0, sizeof p);
    p.magic = PREFBAR_WIRE_MAGIC;
    p.version = PREFBAR_WIRE_VERSION;
    p.size = sizeof p;
    p.sequence = ++g_seq;
    p.corner = uint8_t(corner);
    p.flags = PREFBAR_WIRE_FLAG_TEXT_SHADOW | PREFBAR_WIRE_FLAG_TOUCHPAD_TOGGLE |
        (visible ? PREFBAR_WIRE_FLAG_OVERLAY_ENABLED : 0);
    p.background_enabled = 1;
    p.background_opacity = 60;
    p.layout = PREFBAR_LAYOUT_PC;
    p.spacing = PREFBAR_SPACING_TIGHT;
    p.font_size = uint16_t(font);
    p.margin_x = p.margin_y = 20;
    p.r = p.g = p.b = 0.95f;
    p.a = 1;
    for (int i = 0; i < count; ++i)
        if (rows[i].text[0]) memcpy(p.text[p.rows++], rows[i].text, PREFBAR_ROW_LEN);
    sockaddr_in a{};
    a.sin_family = AF_INET;
    a.sin_port = htons(PREFBAR_WIRE_PORT);
    a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    sendto(g_fd, &p, sizeof p, MSG_DONTWAIT, reinterpret_cast<sockaddr*>(&a), sizeof a);
}

unsigned char calm(int level)
{
    return level == PREFBAR_LEVEL_GOOD ? PREFBAR_ST_VALUE : prefbar_style_for_level(level, 0);
}
unsigned char load(double pct) { return calm(prefbar_level_load(pct)); }
unsigned char heat(int c) { return calm(prefbar_level_temp(c)); }

std::string readings_json()
{
    pthread_mutex_lock(&g_sensor_lock);
    const sensors_t s = g_sensors;
    pthread_mutex_unlock(&g_sensor_lock);
    std::string out;
    auto add = [&](bool have, const char* key, double v) {
        if (!have) return;
        char b[48];
        snprintf(b, sizeof b, "%s\"%s\":%.1f", out.empty() ? "" : ",", key, v);
        out += b;
    };
    add(s.have_cpu, "cpu", s.cpu_avg);
    add(s.have_cpu_temp, "cpuTemp", s.cpu_temp);
    add(s.have_cpu_clock, "cpuClock", s.cpu_clock_mhz);
    add(s.have_soc_temp, "gpuTemp", s.soc_temp);
    add(s.have_gpu_clock, "gpuClock", s.gpu_clock_mhz);
    add(s.have_ram, "ram", s.ram_used_mb);
    add(s.have_ram, "ramTotal", s.ram_total_mb);
    add(s.have_vram, "vram", s.vram_used_mb);
    add(s.have_vram, "vramTotal", s.vram_total_mb);
    add(s.have_fan, "fan", s.fan);
    add(s.have_power, "power", s.power_w);
    add(s.have_m2_temp, "ssd", s.m2_temp);
    return out;
}
}

void init()
{
    mkdir("/data/rkfg", 0777);
    struct stat s{};
    if (!stat(kLog, &s) && s.st_size > 256 * 1024) rename(kLog, "/data/rkfg/rkfg-ovl.old.log");
    g_disabled = access(kDisable, F_OK) == 0;
    if (g_disabled) log_line("disabled by %s", kDisable);
    log_line("--- RKFG 0.7.1 overlay (PUI) sdk=0x%08x",
             unsigned(prefbar::ps5::firmware_sdk_version()));
    pthread_t t;
    if (pthread_create(&t, nullptr, worker, nullptr) == 0) pthread_detach(t);
    else { log_line("worker thread failed"); g_state = -1; }
    if (pthread_create(&t, nullptr, sensor_worker, nullptr) == 0) pthread_detach(t);
    else log_line("sensor thread failed");
    if (pthread_create(&t, nullptr, flip_worker, nullptr) == 0) pthread_detach(t);
    else log_line("frame timing thread failed");
}

void flips(Control& c)
{
    pthread_mutex_lock(&g_sensor_lock);
    const flips_t f = g_flips;
    pthread_mutex_unlock(&g_sensor_lock);
    c.displayFps = f.fps > 0 ? std::round(f.fps * 10) / 10 : -1;
    c.displayMs = f.ms;
    c.displayLow = f.low;
}

bool running(int& pid, std::string& title)
{
    const auto found = prefbar::ps5::find_game_process(nullptr, -1);
    if (found.size_query_rc || found.data_query_rc || found.launch_ambiguous) return false;
    pid = found.pid;
    title.assign(found.launch_identity.title_id, strnlen(found.launch_identity.title_id, 9));
    return true;
}

void tick(Control& c, double now)
{
    static double next = 0;
    if (g_stopped) return;
    // A running PrefBar owns the renderer and its rows.
    poll_touchpad(c, now);
    g_want = c.prefEnabled && !c.prefLive && !g_disabled;
    const bool watched = now < c.sysUntil;
    // Nothing is measured while nobody can see it.
    const bool hidden = g_frozen || !g_game;
    g_read_sensors = (g_want && !hidden && c.ovlItems >> ovlCpu) || watched || c.fgState;
    g_cpu_load = watched || (c.ovlItems >> ovlCpu & 1);
    g_read_flips = ((g_want && g_game) || watched) && !c.online && !c.prefLive;
    pthread_mutex_lock(&g_sensor_lock);
    c.fgTemp = std::max(g_sensors.have_cpu_temp ? g_sensors.cpu_temp : -1, g_sensors.have_soc_temp ? g_sensors.soc_temp : -1);
    pthread_mutex_unlock(&g_sensor_lock);
    static double next_sys = 0;
    if (now >= next_sys) {
        next_sys = now + 1;
        c.sys = now < c.sysUntil ? readings_json() : "";
    }
    c.ovlState = g_disabled ? -2 : g_state > 0 && g_frozen ? -3 : int(g_state);
    // A changed setting is sent at once.
    static int shown = -1;
    const int setting = Profile::packOverlay(c) << 1 | hidden;
    if (c.prefLive || (now < next && setting == shown)) return;
    next = now + 0.5;
    shown = setting;

    // Mint heading, dim labels, white values; amber or red only when high.
    constexpr unsigned char value = PREFBAR_ST_VALUE, dim = PREFBAR_ST_LABEL;
    const auto on = [&](int item) { return c.ovlItems >> item & 1; };
    Row fps(0, nullptr), mix(dim, "FG"), low(dim, "1% low"), cpu(dim, "CPU"), gpu(dim, "GPU"),
        mem(dim, on(ovlRam) && on(ovlVram) ? "MEM" : on(ovlRam) ? "RAM" : "VRAM"), sys(dim, "SYS");
    const bool client = c.online && c.outFps > 0;
    const double rate = client ? c.outFps : c.displayFps;
    const double ms = client || c.displayMs <= 0 ? 1000 / rate : c.displayMs;
    const double worst = client ? c.lowFps : c.displayLow;
    if (on(ovlFps)) {
        if (rate > 0) fps.cell(PREFBAR_ST_BIG_GOOD, "%.0f", rate);
        else fps.cell(PREFBAR_ST_BIG_VALUE, "--");
        fps.cell(PREFBAR_ST_GOOD, "FPS");
    }
    if (on(ovlMs) && rate > 0) fps.cell(value, "%.1f ms", ms);
    if (on(ovlMix) && client && c.genFps > 0) mix.cell(value, "%d + %d", c.realFps, c.genFps);
    else if (on(ovlMix) && c.fgState == 2 && c.fgGen > 0) mix.cell(value, "%d + %d", c.fgReal, c.fgGen);
    if (on(ovlLow) && worst > 0) low.cell(value, "%.0f FPS", worst);
    pthread_mutex_lock(&g_sensor_lock);
    const sensors_t s = g_sensors;
    pthread_mutex_unlock(&g_sensor_lock);
    if (on(ovlCpu) && s.have_cpu) cpu.cell(load(s.cpu_avg), "%.0f%%", s.cpu_avg);
    if (on(ovlCpuTemp) && s.have_cpu_temp) cpu.cell(heat(s.cpu_temp), "%d C", s.cpu_temp);
    if (on(ovlCpuClock) && s.have_cpu_clock) cpu.cell(value, "%d MHz", s.cpu_clock_mhz);
    if (on(ovlGpuTemp) && s.have_soc_temp) gpu.cell(heat(s.soc_temp), "%d C", s.soc_temp);
    if (on(ovlGpuClock) && s.have_gpu_clock) gpu.cell(value, "%d MHz", s.gpu_clock_mhz);
    // RAM and VRAM are two shares of the same 16 GB; each colour still follows its own share.
    const bool r = on(ovlRam) && s.have_ram, v = on(ovlVram) && s.have_vram;
    if (r) mem.cell(load(s.ram_pct), v ? "%.1f" : "%.1f GB", s.ram_used_mb / 1024.);
    if (v) mem.cell(load(s.vram_pct), r ? "+ %.1f GB" : "%.1f GB", s.vram_used_mb / 1024.);
    if (on(ovlPower) && s.have_power) sys.cell(value, "%.0f W", s.power_w);
    if (on(ovlFan) && s.have_fan) sys.cell(load(s.fan), "FAN %d%%", s.fan);
    if (on(ovlSsd) && s.have_m2_temp)
        sys.cell(calm(prefbar_level_ssd_temp(s.m2_temp)), "SSD %d C", s.m2_temp);
    Row rows[] = {fps, mix, low, cpu, gpu, mem, sys};
    bool any = false;
    for (const Row& row : rows) any |= row.text[0] != 0;
    if (!any) rows[0].cell(value, "-"); // a packet needs one row; it stays hidden
    static constexpr int fonts[] = {18, 22, 26};
    send_rows(rows, sizeof rows / sizeof *rows, c.ovlCorner, fonts[c.ovlSize],
              c.prefEnabled && any && !hidden && !g_disabled);
}

void quit()
{
    if (g_stopped) return;
    g_stopped = true;
    g_want = false;
    // Leaving in the middle of an injection would take ShellUI down with us.
    for (int i = 0; g_busy && i < 750; ++i) usleep(100000);
    Row blank(0, nullptr);
    blank.cell(PREFBAR_ST_VALUE, "-");
    send_rows(&blank, 1, 0, 18, false); // hide at once instead of after three seconds
}
}
