#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <signal.h>
#include <sys/neutrino.h>
#include <ha/ham.h>
#include "phoenix_types.h"

#define CRITICAL_BRAKE_PATH "/tmp/critical_brake"

static int ham_coid = -1;

static void attach_guardian(void) {
    ham_entity_t *entity;
    ham_condition_t *cond;
    ham_action_t *actions[2];

    if (ham_connect(0) == -1) {
        fprintf(stderr, "ham_launcher: ham_connect failed: %s\n", strerror(errno));
        exit(1);
    }

    entity = ham_attach("critical_brake", CRITICAL_BRAKE_PATH, 0, 0, 0);
    if (!entity) {
        fprintf(stderr, "ham_launcher: ham_attach failed: %s\n", strerror(errno));
        exit(1);
    }

    /* CONDDEATH condition */
    cond = ham_condition(entity, CONDDEATH, 0);
    if (!cond) {
        fprintf(stderr, "ham_launcher: ham_condition failed: %s\n", strerror(errno));
        exit(1);
    }

    /* Action 1: restart the process */
    actions[0] = ham_action_restart(cond, HREARMAFTERRESTART, CRITICAL_BRAKE_PATH, NULL, 0);
    if (!actions[0]) {
        fprintf(stderr, "ham_launcher: ham_action_restart failed\n");
        exit(1);
    }

    /* Action 2: notify pulse to cockpit */
    actions[1] = ham_action_notify_pulse(cond, HREARMAFTERRESTART,
                                          getpid(), _PULSE_CODE_MINAVAIL, 0, 0);
    if (!actions[1]) {
        fprintf(stderr, "ham_launcher: ham_action_notify_pulse failed\n");
        exit(1);
    }

    printf("ham_launcher: Guardian armed on %s (CONDDEATH + restart + pulse)\n", CRITICAL_BRAKE_PATH);
    fflush(stdout);
}

int main(void) {
    printf("ham_launcher: starting ham daemon...\n");
    fflush(stdout);

    /* Launch ham daemon in background */
    if (fork() == 0) {
        execlp("ham", "ham", NULL);
        _exit(1);
    }
    sleep(1);

    attach_guardian();

    /* Keep running as the Guardian */
    while (1) {
        sleep(3600);
    }

    return 0;
}
