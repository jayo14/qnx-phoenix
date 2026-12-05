#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sched.h>
#include <time.h>
#include <errno.h>
#include <signal.h>
#include <sys/neutrino.h>
#include <process.h>
#include "phoenix_types.h"

#define PERIOD_NS 10000000LL      /* 10 ms */
#define JITTER_THRESHOLD_US 150   /* steady-state jitter limit */

static volatile sig_atomic_t running = 1;

static void handle_signal(int sig) {
    (void)sig;
    running = 0;
}

int main(void) {
    struct sched_param param;
    struct timespec next, now;
    int64_t max_jitter_us = 0;
    int64_t tick_count = 0;
    int chid, coid;
    brake_state_t state = BRAKE_NOMINAL;
    phoenix_msg_t msg;
    int rc;

    /* Ignore SIGPIPE, handle termination */
    signal(SIGTERM, handle_signal);
    signal(SIGINT, handle_signal);

    /* Elevate to SCHED_FIFO priority 50 */
    memset(&param, 0, sizeof(param));
    param.sched_priority = 50;
    if (pthread_setschedparam(pthread_self(), SCHED_FIFO, &param) != 0) {
        fprintf(stderr, "critical_brake: failed to set SCHED_FIFO prio 50: %s\n", strerror(errno));
        return 1;
    }

    /* Connect to cockpit channel */
    coid = name_open(PHOENIX_BUS_NAME, 0);
    if (coid == -1) {
        fprintf(stderr, "critical_brake: cannot connect to %s: %s\n", PHOENIX_BUS_NAME, strerror(errno));
        return 1;
    }

    clock_gettime(CLOCK_MONOTONIC, &next);

    while (running) {
        /* Sleep until next absolute 10ms boundary */
        next.tv_nsec += PERIOD_NS;
        if (next.tv_nsec >= 1000000000L) {
            next.tv_sec += 1;
            next.tv_nsec -= 1000000000L;
        }

        rc = clock_nanosleep(CLOCK_MONOTONIC, TIMER_ABSTIME, &next, NULL);
        if (rc != 0 && rc != EINTR) {
            fprintf(stderr, "critical_brake: clock_nanosleep failed: %s\n", strerror(errno));
        }

        clock_gettime(CLOCK_MONOTONIC, &now);

        int64_t elapsed_ns = (int64_t)(now.tv_sec - next.tv_sec) * 1000000000LL
                           + (int64_t)(now.tv_nsec - next.tv_nsec);
        if (elapsed_ns < 0) elapsed_ns = -elapsed_ns;

        int64_t jitter_us = elapsed_ns / 1000;
        if (jitter_us > max_jitter_us) max_jitter_us = jitter_us;

        if (jitter_us > JITTER_THRESHOLD_US) {
            state = BRAKE_UNDER_ATTACK;
        } else if (tick_count > 0) {
            state = BRAKE_NOMINAL;
        }

        tick_count++;

        /* Build and send telemetry */
        memset(&msg, 0, sizeof(msg));
        msg.type = MSG_TYPE_TELEMETRY;
        msg.data.telemetry.pid = getpid();
        msg.data.telemetry.tick_count = tick_count;
        msg.data.telemetry.jitter_us = jitter_us;
        msg.data.telemetry.max_jitter_us = max_jitter_us;
        msg.data.telemetry.brake_state = (int32_t)state;

        if (MsgSend(coid, &msg, sizeof(msg), NULL, 0) == -1) {
            /* Cockpit may be restarting; keep ticking */
        }
    }

    name_close(coid);
    return 0;
}
