# Install guide

This file explains how to build and install `calboxc`.

## Requirements

- Linux kernel with namespace support.
- GCC and make.
- Optional: Podman or LXD for testing.

## Build

```bash
cd calboxc
make
```

The binary is `bin/calboxc`.

## Install

Use the provided script:

```bash
cd calboxc
./install.sh
```

By default, it installs to `/usr/local`.

### Custom prefix

```bash
cd calboxc
PREFIX=/opt/calbox ./install.sh
```

### Manual install

```bash
cd calboxc
make
install -d /usr/local/bin /usr/local/share/man/man1
install -m 0755 bin/calboxc /usr/local/bin/calboxc
install -m 0644 calboxc.1 /usr/local/share/man/man1/calboxc.1
```

## Uninstall

```bash
rm -f /usr/local/bin/calboxc
rm -f /usr/local/share/man/man1/calboxc.1
```

## Notes

- You can run on your own risk. Safety is secured in user namespace mode. Root mode on host needs caution.
- Do not run the sandbox directly on the host for tests.
