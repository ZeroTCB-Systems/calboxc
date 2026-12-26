#define _GNU_SOURCE
#include "calbox.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <errno.h>
#include <fcntl.h>
#include <grp.h>
#include <sys/prctl.h>
#include <sys/syscall.h>
#include <linux/capability.h>
#include <linux/audit.h>
#include <linux/filter.h>
#include <linux/seccomp.h>
#include <sched.h>

#if defined(__x86_64__)
#define CALBOX_AUDIT_ARCH AUDIT_ARCH_X86_64
#elif defined(__aarch64__)
#define CALBOX_AUDIT_ARCH AUDIT_ARCH_AARCH64
#elif defined(__riscv) && (__riscv_xlen == 64)
#define CALBOX_AUDIT_ARCH AUDIT_ARCH_RISCV64
#else
#error "unsupported architecture for seccomp"
#endif

#ifndef TIOCSTI
#define TIOCSTI 0x5412
#endif
#ifndef TIOCLINUX
#define TIOCLINUX 0x541C
#endif

#define NS_FLAGS (CLONE_NEWNS | CLONE_NEWUTS | CLONE_NEWIPC | CLONE_NEWUSER | \
                  CLONE_NEWPID | CLONE_NEWNET | CLONE_NEWCGROUP)

static int drop_all_caps(void) {
    for (int cap = 0; cap <= 63; cap++) {
        if (prctl(PR_CAPBSET_DROP, cap, 0, 0, 0) < 0 && errno != EINVAL && errno != EPERM) {
            /* ignore if not permitted */
        }
    }
    struct __user_cap_header_struct hdr = {
        .version = _LINUX_CAPABILITY_VERSION_3,
        .pid = 0
    };
    struct __user_cap_data_struct data[2];
    memset(data, 0, sizeof(data));
    if (syscall(SYS_capset, &hdr, data) < 0) {
        return -1;
    }
    return 0;
}

static int install_seccomp(int cap_drop) {
    struct sock_filter f[512];
    int i = 0;
    int keep_caps = (cap_drop == 0);

    /* arch check */
    f[i++] = (struct sock_filter)BPF_STMT(BPF_LD | BPF_W | BPF_ABS,
                                          offsetof(struct seccomp_data, arch));
    f[i++] = (struct sock_filter)BPF_JUMP(BPF_JMP | BPF_JEQ | BPF_K,
                                          CALBOX_AUDIT_ARCH, 1, 0);
    f[i++] = (struct sock_filter)BPF_STMT(BPF_RET | BPF_K, SECCOMP_RET_KILL_PROCESS);

    /* load nr */
    f[i++] = (struct sock_filter)BPF_STMT(BPF_LD | BPF_W | BPF_ABS,
                                          offsetof(struct seccomp_data, nr));

    /* x32 abi kill */
    f[i++] = (struct sock_filter)BPF_JUMP(BPF_JMP | BPF_JGE | BPF_K,
                                          0x40000000, 0, 1);
    f[i++] = (struct sock_filter)BPF_STMT(BPF_RET | BPF_K, SECCOMP_RET_KILL_PROCESS);

    /* deny list */
#ifdef SYS_mount
    if (1) {
        unsigned int ds[] = {
#ifdef SYS_kexec_load
            SYS_kexec_load,
#endif
#ifdef SYS_ptrace
            SYS_ptrace,
#endif
#ifdef SYS_mount
            SYS_mount,
#endif
#ifdef SYS_umount2
            SYS_umount2,
#endif
#ifdef SYS_pivot_root
            SYS_pivot_root,
#endif
#ifdef SYS_chroot
            SYS_chroot,
#endif
#ifdef SYS_unshare
            SYS_unshare,
#endif
#ifdef SYS_setns
            SYS_setns,
#endif
#ifdef SYS_bpf
            SYS_bpf,
#endif
#ifdef SYS_reboot
            SYS_reboot,
#endif
        };
        for (size_t n = 0; n < sizeof(ds)/sizeof(ds[0]); n++) {
            if (keep_caps && (ds[n] == SYS_mount || ds[n] == SYS_umount2 ||
                ds[n] == SYS_pivot_root || ds[n] == SYS_chroot ||
                ds[n] == SYS_unshare || ds[n] == SYS_setns)) {
                continue;
            }
            f[i++] = (struct sock_filter)BPF_JUMP(BPF_JMP | BPF_JEQ | BPF_K, ds[n], 0, 1);
            f[i++] = (struct sock_filter)BPF_STMT(BPF_RET | BPF_K, SECCOMP_RET_ERRNO | EPERM);
        }
    }
#endif

    /* clone ns flags */
    if (!keep_caps) {
        f[i++] = (struct sock_filter)BPF_JUMP(BPF_JMP | BPF_JEQ | BPF_K, SYS_clone, 0, 3);
        f[i++] = (struct sock_filter)BPF_STMT(BPF_LD | BPF_W | BPF_ABS,
                                              offsetof(struct seccomp_data, args[0]));
        f[i++] = (struct sock_filter)BPF_JUMP(BPF_JMP | BPF_JSET | BPF_K, NS_FLAGS, 0, 1);
        f[i++] = (struct sock_filter)BPF_STMT(BPF_RET | BPF_K, SECCOMP_RET_ERRNO | EPERM);
        /* reload nr */
        f[i++] = (struct sock_filter)BPF_STMT(BPF_LD | BPF_W | BPF_ABS,
                                              offsetof(struct seccomp_data, nr));
    }

    /* ioctl TIOCSTI/TIOCLINUX */
    f[i++] = (struct sock_filter)BPF_JUMP(BPF_JMP | BPF_JEQ | BPF_K, SYS_ioctl, 0, 4);
    f[i++] = (struct sock_filter)BPF_STMT(BPF_LD | BPF_W | BPF_ABS,
                                          offsetof(struct seccomp_data, args[1]));
    f[i++] = (struct sock_filter)BPF_JUMP(BPF_JMP | BPF_JEQ | BPF_K, TIOCSTI, 1, 0);
    f[i++] = (struct sock_filter)BPF_JUMP(BPF_JMP | BPF_JEQ | BPF_K, TIOCLINUX, 0, 1);
    f[i++] = (struct sock_filter)BPF_STMT(BPF_RET | BPF_K, SECCOMP_RET_ERRNO | EPERM);

    f[i++] = (struct sock_filter)BPF_STMT(BPF_RET | BPF_K, SECCOMP_RET_ALLOW);

    struct sock_fprog prog = { .len = (unsigned short)i, .filter = f };
    if (prctl(PR_SET_SECCOMP, SECCOMP_MODE_FILTER, &prog) < 0) {
        return -1;
    }
    return 0;
}

void apply_shim_and_exec(void) {
    if (opt.drop_uid && opt.drop_uid[0]) {
        uid_t target = (uid_t)strtoul(opt.drop_uid, NULL, 10);
        int userns = 0;
        FILE *umap = fopen("/proc/self/uid_map", "r");
        if (umap) {
            unsigned int lo, hi, k;
            while (fscanf(umap, "%u %u %u", &lo, &hi, &k) == 3) {
                if (!(lo == 0 && hi == 0 && k == 0xFFFFFFFFu)) userns = 1;
            }
            rewind(umap);
            int ok = 0;
            unsigned int lo2, hi2, k2;
            while (fscanf(umap, "%u %u %u", &lo2, &hi2, &k2) == 3) {
                if (target >= lo2 && (unsigned long long)target - lo2 < (unsigned long long)k2) { ok = 1; break; }
            }
            fclose(umap);
            if (!ok) {
                fprintf(stderr, "calbox: uid %lu not in uid_map\n", (unsigned long)target);
                exit(1);
            }
        }
        if (userns && target == 0) {
            fprintf(stderr, "calbox: note: uid 0 in userns is invoking user; no privilege drop\n");
        }
        FILE *gmap = fopen("/proc/self/gid_map", "r");
        if (gmap) {
            unsigned int glo, ghi, gk;
            int g_ok = 0;
            while (fscanf(gmap, "%u %u %u", &glo, &ghi, &gk) == 3) {
                if ((gid_t)target >= glo && (unsigned long long)(gid_t)target - glo < (unsigned long long)gk) { g_ok = 1; break; }
            }
            fclose(gmap);
            if (!g_ok && userns) {
                fprintf(stderr, "calbox: gid %lu not in gid_map\n", (unsigned long)target);
                exit(1);
            }
        }
        if (setgroups(0, NULL) < 0 && errno != EPERM) { }
        if (setgid((gid_t)target) < 0) { perror("setgid"); exit(1); }
        if (setuid(target) < 0) { perror("setuid"); exit(1); }
    }

    if (!opt.keep_caps) {
        if (drop_all_caps() < 0) { perror("drop_all_caps"); exit(1); }
    }

    if (!opt.allow_new_privs || opt.seccomp) {
        if (prctl(PR_SET_NO_NEW_PRIVS, 1, 0, 0, 0) < 0) { perror("prctl NNP"); exit(1); }
    }

    if (opt.seccomp) {
        int cap_drop_flag = opt.keep_caps ? 0 : 1;
        if (install_seccomp(cap_drop_flag) < 0) { perror("seccomp"); exit(1); }
    }

    if (prctl(PR_CAP_AMBIENT, PR_CAP_AMBIENT_CLEAR_ALL, 0, 0, 0) < 0 && errno != EINVAL && errno != EPERM) {
    }

    if (opt.cmd_count > 0 && opt.cmd) {
        execvp(opt.cmd[0], opt.cmd);
        perror("execvp");
        exit(127);
    }
    char *av[] = { "/bin/sh", NULL };
    execvp("/bin/sh", av);
    perror("execvp");
    exit(127);
}
