# Changelog

## 1.0.0

- First stable release.
- Hardened Linux sandbox with namespaces, seccomp, and cgroups.
- Container lifecycle commands: create, start, ps, inspect, logs, exec, stats, rm, attach.
- Image storage: import, images, rmi.
- Volumes: bind mounts and named volumes.
- Networking: bridge, IP assignment, port publishing.
- Detached mode and PID files.
- JSON output for ps and inspect.
- Version command and --version flag.
- Security audit and tests.
- Unit tests: 12 passed.
- Security tests: 4 passed.
- Fuzz tests: 200 inputs, 0 crashes.
- Stress tests: 50 runs, 0 failures.
- Lean math proof.
- Static analysis: scan-build 4 false-positive warnings, no critical bugs.
- Static binary build with -Werror.
- Apache 2.0 license.
- Documentation: README, usage, install, man page, philosophy, comparison, audit.

## 0.9.0

- Added bridge networking and port publishing.
- Added exec via nsenter.
- Added stats and attach.
- Fixed read-only rootfs remount order.
- Fixed gid mapping order.

## 0.5.0

- Added container lifecycle commands.
- Added image storage and volumes.
- Added detached mode.
- Added DNS and cgroup limits.

## 0.1.0

- Initial beta release.
- Basic sandbox with namespaces and mounts.
