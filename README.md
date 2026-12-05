# QNX-Phoenix

Self-healing, real-time automotive fault-tolerance sandbox built natively on QNX OS 8.0.

## Overview

QNX-Phoenix runs a hard real-time 100 Hz brake-by-wire control loop alongside a live fault-injection harness and an automated recovery supervisor powered by QNX's High Availability Manager (ham).

During live execution, an operator triggers two real-world vehicle faults:
- **100% CPU Starvation** — proves braking loop jitter stays in the microsecond range via SCHED_FIFO priority-50 preemption
- **Fatal Process Termination (SIGKILL)** — proves ham auto-resurrects the killed control process in <20 ms

## Stack

| Component | Language | QNX Primitive |
|-----------|----------|---------------|
| critical_brake | C | SCHED_FIFO, clock_nanosleep, MsgSend |
| phoenix_cockpit | C | name_attach, MsgReceive, ANSI TUI |
| chaos_injector | C | SCHED_RR, pthread, kill(SIGKILL) |
| ham_launcher | C | ham_connect, ham_attach, CONDDEATH |
| ai_auditor | Python | JSONL trace ingestion, LLM audit |

## Build

Requires QNX SDP 8.0 with the `qcc` toolchain.

```bash
# Build all 4 C binaries for QNX x86_64
make

# Outputs: bin/critical_brake, bin/phoenix_cockpit, bin/chaos_injector, bin/ham_launcher

# Host syntax check (gcc, no QNX needed)
make run-host
```

Compile flags: `qcc -Vgcc_ntox86_64 -Wall -O2`

## Run (inside QNX 8.0 QEMU x86_64)

1. Copy binaries to the QEMU target (via `scp` or shared filesystem).
2. Start the cockpit:
   ```bash
   ./phoenix_cockpit &
   ```
3. Start the ham Guardian:
   ```bash
   ./ham_launcher &
   ```
4. Start the brake loop:
   ```bash
   ./critical_brake &
   ```
5. Run the chaos injector:
   ```bash
   ./chaos_injector
   ```
   - `[1]` CPU Flood (10s)
   - `[2]` SIGKILL critical_brake
   - `[3]` Combined stress
   - `[q]` Quit

## AI Safety Audit (Linux host)

Pull the trace from QEMU and generate the ISO 26262 audit:

```bash
python3 ai_auditor.py --trace /tmp/phoenix_trace.jsonl --ssh-host <qemu-host>
```

## Project Layout

```
qnx-phoenix/
├── PRD.md
├── Makefile
├── README.md
├── LICENSE
├── ai_auditor.py
└── src/
    ├── phoenix_types.h
    ├── critical_brake.c
    ├── phoenix_cockpit.c
    ├── chaos_injector.c
    └── ham_launcher.c
```

## Compliance

- MIT License
- QNX SDP 8.0, qcc toolchain, x86_64 QEMU
- Reproducible build: `make`
- Reproducible demo: single keypress chaos scenarios

## Roadmap (Dec 5 – Dec 15, 2026)

- Days 1–2: QEMU boot + Hello QNX
- Days 3–4: Core C primitives
- Day 5: HAM self-healing
- Day 6: AI diagnostician + MVP freeze
- Days 7–8: Demo video + repo compliance
- Days 9–10: Devpost submission (Dec 15, 2:00 PM EST)
