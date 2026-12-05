#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <errno.h>
#include <time.h>
#include <sys/neutrino.h>
#include <sys/dispatch.h>
#include <termios.h>
#include <signal.h>
#include "phoenix_types.h"

#define TRACE_PATH "/tmp/phoenix_trace.jsonl"
#define UI_REFRESH_MS 100
#define SPARKLEN 20

static volatile sig_atomic_t running = 1;
static int dispatch_context_alloced = 0;

static int32_t g_pid = 0;
static int64_t g_tick = 0;
static int64_t g_jitter = 0;
static int64_t g_max_jitter = 0;
static int g_state = BRAKE_NOMINAL;
static int g_ham_status = 0;   /* 0=unknown, 1=armed */
static int64_t g_recovery_latency_us = 0;
static int32_t g_old_pid = 0, g_new_pid = 0;
static int g_event_count = 0;
static char g_events[64][128];

static int64_t jitter_ring[SPARKLEN];
static int ring_idx = 0;
static int ring_filled = 0;

static FILE *trace_fp = NULL;

static void handle_signal(int sig) {
    (void)sig;
    running = 0;
}

static const char *state_color(int s) {
    switch (s) {
        case BRAKE_NOMINAL:      return "\033[32m";   /* green */
        case BRAKE_UNDER_ATTACK: return "\033[33m";   /* yellow */
        case BRAKE_RECOVERED:    return "\033[36m";   /* cyan */
        default:                 return "\033[0m";
    }
}

static const char *state_name(int s) {
    switch (s) {
        case BRAKE_NOMINAL:      return "NOMINAL";
        case BRAKE_UNDER_ATTACK: return "UNDER ATTACK";
        case BRAKE_RECOVERED:    return "RECOVERED";
        default:                 return "UNKNOWN";
    }
}

static void add_event(const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(g_events[g_event_count % 64], sizeof(g_events[0]), fmt, ap);
    va_end(ap);
    g_event_count++;
}

static void write_trace(const char *line) {
    if (trace_fp) {
        fprintf(trace_fp, "%s\n", line);
        fflush(trace_fp);
    }
}

static void render_ui(void) {
    int i;
    int64_t avg_j = 0;
    int n = ring_filled ? SPARKLEN : ring_idx;
    for (i = 0; i < n; i++) avg_j += jitter_ring[i];
    if (n > 0) avg_j /= n;

    printf("\033[H\033[J");  /* clear screen, home cursor */

    printf("\033[1;36m===== QNX-PHOENIX COCKPIT =====\033[0m\n");
    printf(" critical_brake PID : %d\n", g_pid);
    printf(" Scheduling         : SCHED_FIFO Prio 50\n");
    printf(" HAM Status         : %s%s\033[0m\n", g_ham_status ? "\033[32m" : "\033[33m",
            g_ham_status ? "ARMED / GUARDIAN ACTIVE" : "INITIALIZING");

    printf("\n Jitter sparkline   : ");
    for (i = 0; i < SPARKLEN; i++) {
        int64_t v = jitter_ring[(ring_idx + i) % SPARKLEN];
        if (ring_filled || i < ring_idx) {
            const char *bar = (v < 50) ? "\033[32m|\033[0m"
                        : (v < 150) ? "\033[33m|\033[0m"
                                    : "\033[31m|\033[0m";
            printf("%s", bar);
        } else {
            printf(" ");
        }
    }
    printf(" %lld us\n", (long long)g_jitter);
    printf(" Max jitter         : %lld us\n", (long long)g_max_jitter);
    printf(" Avg jitter         : %lld us\n", (long long)avg_j);
    printf(" Brake state        : %s%s\033[0m\n", state_color(g_state), state_name(g_state));

    printf("\n Recovery latency   : %lld us\n", (long long)g_recovery_latency_us);
    if (g_new_pid) {
        printf(" Restarted PID      : %d -> %d\n", g_old_pid, g_new_pid);
    }

    printf("\n Event log:\n");
    int start = g_event_count > 12 ? g_event_count - 12 : 0;
    for (i = start; i < g_event_count; i++) {
        printf("  %s\n", g_events[i % 64]);
    }

    printf("\n [1] CPU Flood   [2] SIGKILL Brake   [q] Quit\n");
    fflush(stdout);
}

int main(void) {
    name_attach_t *attach;
    int rcid;
    struct _msg_info info;
    struct termios term, oldterm;

    signal(SIGTERM, handle_signal);
    signal(SIGINT, handle_signal);

    trace_fp = fopen(TRACE_PATH, "a");
    if (!trace_fp) {
        fprintf(stderr, "phoenix_cockpit: cannot open %s\n", TRACE_PATH);
    }

    attach = name_attach(NULL, PHOENIX_BUS_NAME, 0);
    if (!attach) {
        fprintf(stderr, "phoenix_cockpit: name_attach failed: %s\n", strerror(errno));
        return 1;
    }

    /* Raw mode for single-key input */
    tcgetattr(STDIN_FILENO, &oldterm);
    term = oldterm;
    term.c_lflag &= ~(ICANON | ECHO);
    tcsetattr(STDIN_FILENO, TCSANOW, &term);

    while (running) {
        phoenix_msg_t msg;
        memset(&msg, 0, sizeof(msg));
        rcid = MsgReceive(attach->chid, &msg, sizeof(msg), &info);
        if (rcid == -1) {
            if (errno == EINTR) continue;
            break;
        }

        if (info.code != 0) {
            /* Pulse received (from ham) */
            g_ham_status = 1;
            add_event("HAM pulse: process event (code %d)", info.code);
            char trace[256];
            snprintf(trace, sizeof(trace),
                     "{\"ts\":%lld,\"type\":\"ham_pulse\",\"code\":%d,\"coid\":%d}",
                     (long long)time(NULL), info.code, info.coid);
            write_trace(trace);
            MsgReply(rcid, EOK, NULL, 0);
            continue;
        }

        /* Message received */
        if (msg.type == MSG_TYPE_TELEMETRY) {
            brake_telemetry_t *t = &msg.data.telemetry;
            g_pid = t->pid;
            g_tick = t->tick_count;
            g_jitter = t->jitter_us;
            g_max_jitter = t->max_jitter_us;
            g_state = t->brake_state;

            jitter_ring[ring_idx % SPARKLEN] = t->jitter_us;
            ring_idx++;
            if (ring_idx >= SPARKLEN) ring_filled = 1;

            char trace[512];
            snprintf(trace, sizeof(trace),
                "{\"ts\":%lld,\"type\":\"telemetry\",\"pid\":%d,\"tick\":%lld,\"jitter_us\":%lld,\"max_jitter_us\":%lld,\"brake_state\":%d}",
                (long long)time(NULL), t->pid, (long long)t->tick_count,
                (long long)t->jitter_us, (long long)t->max_jitter_us, t->brake_state);
            write_trace(trace);

            if (t->brake_state == BRAKE_RECOVERED) {
                add_event("HAM RESTARTED -> NEW PID %d in ~%lld ms", g_new_pid, g_recovery_latency_us / 1000);
            }

            MsgReply(rcid, EOK, NULL, 0);
        } else if (msg.type == MSG_TYPE_PULSE) {
            g_old_pid = msg.data.pulse.old_pid;
            g_new_pid = msg.data.pulse.new_pid;
            g_recovery_latency_us = msg.data.pulse.latency_us;
            g_ham_status = 1;
            add_event("PROCESS DEATH -> HAM RESTART %d->%d (%lld us)",
                      g_old_pid, g_new_pid, g_recovery_latency_us);
            MsgReply(rcid, EOK, NULL, 0);
        } else {
            MsgReply(rcid, ENOSYS, NULL, 0);
        }
    }

    tcsetattr(STDIN_FILENO, TCSANOW, &oldterm);
    if (trace_fp) fclose(trace_fp);
    name_detach(attach, 0);
    return 0;
}
