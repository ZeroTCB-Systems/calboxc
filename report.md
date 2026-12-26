# Test Report

Date: 2026-12-26
Version: 1.0.0

## Environment
- Podman 3.4.4 (user namespace mode)
- LXD (privileged) for root mode
- Distrobox (on an debian)

## Scenarios

| # | Scenario | Command | Result |
| :--- | :--- | :--- | :--- |
| 1 | Version | `calboxc --version` | PASS: calboxc 1.0.0 |
| 2 | Read-only rootfs | write to /hello | PASS: Read-only file system |
| 3 | Simple command | `-- /bin/echo HELLO` | PASS: HELLO |
| 4 | Capabilities dropped | grep CapEff | PASS: 0000000000000000 |
| 5 | Mount blocked | mount tmpfs | PASS: permission denied |
| 6 | Injection blocked | bridge name with semicolon | PASS: rejected |
| 7 | Image import/run | import + --image | PASS: IMAGE_OK |
| 8 | Container lifecycle | create/start/exec/stats/rm | PASS: EXEC_OK |
| 9 | Stats output | stats | PASS: memory.current, memory.max, pids.current |
| 10 | Fuzz (200 inputs) | fuzz_test.sh | PASS: 0 crashes |
| 11 | Unit tests (12) | unit_test.sh | PASS: 12/12 |
| 12 | Security tests (4) | security_test.sh | PASS: 4/4 |

## LXD root-mode tests

| # | Scenario | Result |
| :--- | :--- | :--- |
| 1 | Simple command | PASS: LXD_OK |
| 2 | UID drop 65534 | PASS: uid=65534 |
| 3 | Cap drop | PASS: CapEff 0 |
| 4 | Read-only rootfs | PASS: Read-only file system |
| 5 | Container lifecycle | PASS: EXEC_OK |
| 6 | Cgroup limits | PASS: memory.max=104857600 |

## Distrobox final tests

| # | Scenario | Result |
| :--- | :--- | :--- |
| 1 | Build | PASS: static, -Werror |
| 2 | make check | PASS |
| 3 | Unit tests | PASS: 12/12 |
| 4 | Security tests | PASS: 4/4 |
| 5 | Fuzz (200 inputs) | PASS: 0 crashes |
| 6 | Stress (50 runs) | PASS: 0 failures |
| 7 | Lean math proof | PASS |
| 8 | Scenario test | PASS: 4/4 |
| 9 | scan-build | 4 false-positive leak warnings; no critical bugs |

## Notes
- You can run on your own risk. Safety is secured in user namespace mode. Root mode on host needs caution.
- Root mode requires a privileged LXD container with CAP_SETPCAP.
- Cross-architecture builds not tested (no toolchains).
