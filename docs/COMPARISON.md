# Comparison with bubblewrap

## Similarities

- Both use Linux namespaces (mount, pid, uts, ipc, user, net).
- Both pivot to a new root and detach the host root.
- Both support read-only rootfs by default.
- Both drop capabilities and set NO_NEW_PRIVS.
- Both use seccomp filters.

## Differences

| Feature | calboxc | bubblewrap |
| :--- | :--- | :--- |
| Language | C | C |
| Image storage | Built-in (import, images, rmi) | External (needs OCI tools) |
| Container lifecycle | Built-in (create, start, ps, inspect, logs, exec, stats, rm) | Single run only |
| Networking | Bridge, veth, IP assignment, port publishing | None built-in |
| Volumes | Bind mounts and named volumes | Bind mounts only |
| Logging | Built-in log capture | None |
| Cgroups | Built-in v1/v2 | None |
| Seccomp | Custom filter | Custom filter |
| Multi-arch | x86_64, arm64, riscv64 | x86_64, arm64 |

## Summary

calboxc is a small container engine. bubblewrap is a sandbox runner. calboxc adds image storage, lifecycle, networking, and cgroups.

---

# calboxc vs Docker

| Feature | calboxc | Docker |
| :--- | :--- | :--- |
| Image format | Simple tarball/rootfs | OCI images |
| Daemon | None | Required (dockerd) |
| Rootless | User namespace mode | Rootless mode |
| Networking | Bridge + veth | Multiple drivers |
| Volumes | Bind + named | Bind + named + plugins |
| Compose | No | Yes |
| Registry | No | Yes |
| Size | ~1MB static | ~100MB+ |

calboxc is smaller and simpler. Docker has more features.

---

# calboxc vs LXD

| Feature | calboxc | LXD |
| :--- | :--- | :--- |
| Type | CLI tool | System daemon |
| Images | Tarball rootfs | OS images |
| Clustering | No | Yes |
| Storage pools | No | Yes |
| Networking | Bridge | OVN, fan, macvlan |
| Snapshots | No | Yes |
| Root needed | Optional | Yes (for system) |

calboxc is a lightweight CLI. LXD is a full container manager.

---

# calboxc vs Podman

| Feature | calboxc | Podman |
| :--- | :--- | :--- |
| Daemon | None | None |
| Rootless | User namespace | User namespace |
| Image format | Tarball rootfs | OCI images |
| OCI registry | No | Yes |
| Compose | No | Yes (podman-compose) |
| systemd | No | Yes |
| Size | ~1MB | ~50MB |

calboxc is minimal. Podman is feature-rich and OCI-compliant.
