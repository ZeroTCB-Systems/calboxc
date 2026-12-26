# calboxc security audit

## CLI
calboxc is a command-line tool. It accepts options, a ROOTFS, and an optional command.

## Findings fixed
- Added `umask(077)` so created files are not world-readable.
- Validated `-u/--user` is numeric; non-numeric values are rejected.
- Validated pids range and rejected newlines in mem/cpu values.
- `drop_all_caps()` now returns an error and the caller exits on failure.
- Replaced `system("rm -rf ...")` cleanup with a recursive remove using nftw.
- Seccomp filter reloads the syscall number register before the ioctl check.
- Removed shell injection from import copy, rm, and cleanup by using fork/exec and nftw.
- Validated bridge names, IP addresses, ports, DNS servers, and volume specs.
- Guarded overlay mount options against comma and newline injection.
- Marked `die()` as `_Noreturn` for static analysis.
- Added atexit cleanup for workdir.
- Replaced `strcpy` with bounded copy.

## Verified
- Built as a static binary with `-Wall -Wextra -Werror`.
- Tested in Podman (user namespace mode).
- Tested in LXD (root mode with cgroup v2).
- Unit tests pass (`make test`).
- Security tests pass (read-only rootfs, seccomp mount denial, capability drop, injection).
- Static analysis with scan-build completed; remaining warnings are minor ownership leaks.

## Remaining
- Formal fuzzing and root-mode cgroup limits were not stress-tested.
- Some mkdir calls ignore return values; failures surface as mount errors.
- Cross-architecture builds (arm64, riscv64) were not tested due to missing toolchains.
