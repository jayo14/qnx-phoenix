#ifndef PHOENIX_TYPES_H
#define PHOENIX_TYPES_H

#include <stdint.h>
#include <sys/types.h>

#define PHOENIX_BUS_NAME "phoenix_bus"

typedef enum {
    BRAKE_NOMINAL = 0,
    BRAKE_UNDER_ATTACK = 1,
    BRAKE_RECOVERED = 2
} brake_state_t;

typedef struct {
    int32_t pid;
    int64_t tick_count;
    int64_t jitter_us;
    int64_t max_jitter_us;
    int32_t brake_state;
} brake_telemetry_t;

#define MSG_TYPE_TELEMETRY 0x01
#define MSG_TYPE_PULSE     0x02

typedef struct {
    int32_t type;
    union {
        brake_telemetry_t telemetry;
        struct {
            int32_t event;     /* 0=death, 1=restart */
            int64_t latency_us;
            int32_t old_pid;
            int32_t new_pid;
        } pulse;
    } data;
} phoenix_msg_t;

#endif
