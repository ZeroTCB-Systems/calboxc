# Philosophy

## What calboxc is

calboxc is a small, static Linux sandbox tool. It runs one command in an isolated space. It does not need a daemon. It does not need a runtime.

## User side

- Run a command in a clean rootfs.
- Keep the host safe.
- Use simple flags.
- Get clear errors.

## Developer side

- Keep the code small and auditable.
- Use only C and standard libraries.
- Build a static binary.
- Test every change.

## Security side

- Default to user namespace mode.
- Drop capabilities.
- Use seccomp to block dangerous calls.
- Clean up mounts on exit.

## Operations side

- Work in containers and Distrobox.
- Work on x86_64, arm64, and riscv64.
- Need no extra services.
- Fail safe when root is missing.

## Vision

calboxc should stay simple. It should do one job well. It should be easy to read and easy to trust.