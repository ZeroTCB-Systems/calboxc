# Security audit

## Scope

Static analysis and code review of calboxc 1.0.0.

## Tools

- scan-build: no critical bugs; 4 false-positive memory leak warnings in cmd_start.
- make check: passes with -Werror.
- Unit tests: 12 passed.
- Security tests: 4 passed.
- Fuzz tests: 200 inputs, 0 crashes.

## Findings

### Fixed

1. gid_map was written before setgroups deny, causing EPERM. Fixed by reordering.
2. Cleanup (rm_rf) could traverse mount points and wipe rootfs. Fixed by unmounting newroot first and skipping newroot subtree.
3. Capability drop failed in restricted containers. Fixed by ignoring EPERM from PR_CAPBSET_DROP.
4. Read-only rootfs remount was attempted before pivot root. Fixed by moving remount after pivot root.

### Residual risks

1. Seccomp uses a deny list. New dangerous syscalls may not be blocked.
2. Root mode requires real root. It can modify host state if a bug occurs.
3. No formal fuzzing beyond 200 inputs.
4. No external peer review.

## Recommendation

Use user namespace mode for normal use. Run root mode only in a container or after an external audit.
