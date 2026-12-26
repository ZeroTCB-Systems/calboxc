# Usage guide

This file describes how to use `calbox.sh` and `calboxc`.

## calboxc

`calboxc` is a C command-line tool that runs a command inside a hardened Linux sandbox.

### Build

```bash
cd calboxc
make
```

The binary is `bin/calboxc`.

### Basic usage

```text
calboxc [OPTIONS] ROOTFS [--] [COMMAND [ARGS...]]
```

`ROOTFS` must be a directory with an executable `bin/sh`.

### Container commands

```text
calboxc create [OPTIONS] ROOTFS [--] [COMMAND [ARGS...]]
calboxc start CONTAINER_ID [--detach] [--bridge NAME]
calboxc ps
calboxc inspect CONTAINER_ID
calboxc logs CONTAINER_ID
calboxc attach CONTAINER_ID
calboxc exec CONTAINER_ID -- COMMAND [ARGS...]
calboxc stats CONTAINER_ID
calboxc rm CONTAINER_ID
calboxc images
calboxc import ROOTFS NAME
calboxc rmi NAME
calboxc volume create NAME
```

### Options

| Flag | Description | Default |
| :--- | :--- | :--- |
| `-m, --mem SIZE` | Memory limit | `100M` |
| `-c, --cpu "Q P"` | CPU quota and period | `50000 100000` |
| `-p, --pids N` | Maximum processes | `20` |
| `-H, --hostname NAME` | Hostname inside the box | `calbox` |
| `-n, --net` | Share host network | Isolated |
| `-w, --writable` | Mount rootfs read-write | Read-only |
| `-u, --user UID` | Drop to UID:GID | Root inside box |
| `--userns` | Run in user namespace | Off |
| `--keep-caps` | Keep capabilities | Drop all |
| `--allow-new-privs` | Do not set NO_NEW_PRIVS | Set |
| `--no-seccomp` | Disable seccomp | Enabled |
| `-i, --interactive` | Force interactive shell | Auto |
| `-v, --volume SRC:DST[:ro]` | Bind mount a volume | None |
| `--image NAME` | Use a stored image | None |
| `--dns IP` | Add DNS server | None |
| `--bridge NAME` | Create bridge and veth | None |
| `--bridge-ip IP/PREFIX` | Bridge address | `10.88.0.1/24` |
| `--ip IP/PREFIX` | Container address | `10.88.0.2/24` |
| `-p, --publish HOST:CONTAINER` | Publish a port | None |
| `--log-file PATH` | Write logs to file | Auto |
| `-d, --detach` | Run in background | Off |
| `--pid-file PATH` | Write PID to file | Auto |
| `--json` | JSON output for ps/inspect | Off |
| `-h, --help` | Show help | — |

### Examples

#### Interactive shell

```bash
calboxc /path/to/rootfs
```

#### Run a command with limits

```bash
calboxc -m 64M -c "25000 100000" -p 10 /path/to/rootfs -- /bin/sh /app/run.sh
```

#### Rootless execution

```bash
calboxc --userns -w /path/to/user-rootfs -- /bin/sh
```

#### Import and run an image

```bash
calboxc import /path/to/rootfs myimage
calboxc --userns --image myimage -- /bin/echo HELLO
```

#### Create and start a container

```bash
id=$(calboxc create --userns /path/to/rootfs -- /bin/sh -c "while :; do :; done")
calboxc start --detach "$id"
calboxc exec "$id" -- /bin/echo executed-ok
calboxc logs "$id"
calboxc stats "$id"
calboxc rm "$id"
```

#### Bind mount a volume

```bash
calboxc --userns -v /host/data:/mnt/data:ro /path/to/rootfs -- /bin/ls /mnt/data
```

#### Named volume

```bash
calboxc volume create myvol
calboxc --userns -v myvol:/mnt/myvol /path/to/rootfs -- /bin/ls /mnt/myvol
```

#### Bridge networking

```bash
calboxc --userns --bridge br0 -- /bin/sh
```

#### Port publishing

```bash
calboxc --userns --bridge br0 -p 8080:80 /path/to/rootfs -- /bin/sh
```

### Security notes

- Rootfs is read-only by default.
- Host root is detached with pivot_root and lazy unmount.
- /dev is a small tmpfs with basic device nodes.
- /proc is fresh.
- Capabilities are dropped by default.
- NO_NEW_PRIVS and seccomp are enabled by default.
- Cgroups v1/v2 limits apply when running as root.

### Testing

You can run on your own risk. Safety is secured in user namespace mode. Root mode on host needs caution.

#### Podman

```bash
podman run --rm --privileged \
  -v /path/to/calboxc:/calbox \
  -v /path/to/rootfs:/rootfs:ro \
  debian /calbox/bin/calboxc --userns -w /rootfs -- /bin/echo HELLO
```

#### LXD

```bash
lxc launch ubuntu:24.04 calbox-test
lxc file push /path/to/calboxc/bin/calboxc calbox-test/root/calboxc
lxc exec calbox-test -- /root/calboxc -w /root/rootfs -- /bin/echo HELLO
lxc delete calbox-test --force
```

## calbox.sh

`calbox.sh` is the original shell-based sandbox launcher. It uses the same core approach: namespaces, pivot_root, seccomp, and cgroups.

### Usage

```bash
./calbox.sh [OPTIONS] ROOTFS [--] [COMMAND [ARGS...]]
```

Run `./calbox.sh -h` for options.

### Testing

Test only inside Podman or LXD. Do not run directly on the host.
