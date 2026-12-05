#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sched.h>
#include <signal.h>
#include <dirent.h>
#include <errno.h>
#include <pthread.h>
#include <sys/neutrino.h>
#include <process.h>
#include "phoenix_types.h"

#define CPU_FLOOD_SEC 10
#define MAX_WORKERS 64

static volatile sig_atomic_t flood_active = 0;
static pthread_t flood_workers[MAX_WORKERS];
static int worker_count = 0;

static void *cpu_flood_worker(void *arg) {
    (void)arg;
    volatile unsigned long x = 0;
    while (flood_active) {
        x = x * 1103515245UL + 12345UL;
    }
    return NULL;
}

static int is_critical_brake(pid_t pid) {
    char path[64];
    char buf[256];
    snprintf(path, sizeof(path), "/proc/%d/cmdline", (int)pid);
    FILE *fp = fopen(path, "r");
    if (!fp) return 0;
    size_t n = fread(buf, 1, sizeof(buf) - 1, fp);
    fclose(fp);
    buf[n] = '\0';
    return strstr(buf, "critical_brake") != NULL;
}

static pid_t find_critical_brake_pid(void) {
    DIR *d = opendir("/proc");
    if (!d) return -1;
    struct dirent *de;
    pid_t found = -1;
    while ((de = readdir(d)) != NULL) {
        if (de->d_name[0] < '0' || de->d_name[0] > '9') continue;
        pid_t pid = (pid_t)atoi(de->d_name);
        if (is_critical_brake(pid)) { found = pid; break; }
    }
    closedir(d);
    return found;
}

static void start_cpu_flood(void) {
    if (flood_active) return;
    flood_active = 1;
    worker_count = 0;
    long nproc = sysconf(_SC_NPROCESSORS_ONLN);
    if (nproc < 1) nproc = 1;
    int workers = nproc > MAX_WORKERS ? MAX_WORKERS : (int)nproc;
    int i;
    for (i = 0; i < workers; i++) {
        if (pthread_create(&flood_workers[i], NULL, cpu_flood_worker, NULL) == 0) {
            worker_count++;
        }
    }
    printf("\n[!] CPU Flood started: %d busy-loop workers across cores (10s)\n", workers);
    fflush(stdout);
}

static void stop_cpu_flood(void) {
    if (!flood_active) return;
    flood_active = 0;
    int i;
    for (i = 0; i < worker_count; i++) {
        pthread_join(flood_workers[i], NULL);
    }
    worker_count = 0;
    printf("\n[!] CPU Flood stopped.\n");
    fflush(stdout);
}

static void inject_sigkill(void) {
    pid_t pid = find_critical_brake_pid();
    if (pid <= 0) {
        printf("\n[!] critical_brake not running.\n");
        fflush(stdout);
        return;
    }
    printf("\n[!] Sending SIGKILL to critical_brake (PID %d)...\n", (int)pid);
    fflush(stdout);
    if (kill(pid, SIGKILL) == 0) {
        printf("[!] SIGKILL sent. Waiting for HAM resurrection...\n");
    } else {
        printf("[!] kill failed: %s\n", strerror(errno));
    }
    fflush(stdout);
}

static void set_sched_rr_prio_10(void) {
    struct sched_param param;
    memset(&param, 0, sizeof(param));
    param.sched_priority = 10;
    pthread_setschedparam(pthread_self(), SCHED_RR, &param);
}

int main(void) {
    signal(SIGPIPE, SIG_IGN);
    set_sched_rr_prio_10();

    printf("\033[H\033[J");
    printf("\033[1;35m===== QNX-PHOENIX CHAOS INJECTOR =====\033[0m\n");
    printf(" Priority: SCHED_RR Prio 10 (untrusted workload)\n\n");

    while (1) {
        printf("\n Chaos Menu:\n");
        printf("  [1] CPU Flood (%d sec)\n", CPU_FLOOD_SEC);
        printf("  [2] SIGKILL critical_brake\n");
        printf("  [3] Combined Stress (Flood + SIGKILL)\n");
        printf("  [q] Quit\n");
        printf("> ");
        fflush(stdout);

        int c = getchar();
        while (getchar() != '\n');  /* consume rest of line */

        if (c == 'q' || c == 'Q') break;

        if (c == '1') {
            start_cpu_flood();
            sleep(CPU_FLOOD_SEC);
            stop_cpu_flood();
        } else if (c == '2') {
            inject_sigkill();
        } else if (c == '3') {
            start_cpu_flood();
            inject_sigkill();
            sleep(CPU_FLOOD_SEC);
            stop_cpu_flood();
        }
    }

    stop_cpu_flood();
    printf("\nChaos injector exiting.\n");
    return 0;
}
