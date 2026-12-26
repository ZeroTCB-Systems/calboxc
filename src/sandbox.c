#define _GNU_SOURCE
#include "calbox.h"
static int g_ready_w = -1;
static int g_go_r = -1;
#include <stdio.h>
#include <stdarg.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <errno.h>
#include <fcntl.h>
#include <sys/mount.h>
#include <sys/stat.h>
#include <sys/vfs.h>
#include <sys/types.h>
#include <sys/syscall.h>
#include <sys/wait.h>
#include <sched.h>
#include <sys/prctl.h>
#include <ftw.h>
#include <signal.h>
extern void setup_cgroups(void);
extern void cleanup_cgroups(void);

static int xsnprintf(char *buf, size_t size, const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    int n = vsnprintf(buf, size, fmt, ap);
    va_end(ap);
    if (n < 0 || (size_t)n >= size) die("path too long");
    return n;
}

static int write_file(const char *path, const char *val) {
    FILE *f = fopen(path, "w");
    if (!f) return -1;
    if (fputs(val, f) == EOF) { fclose(f); return -1; }
    if (fclose(f) != 0) return -1;
    return 0;
}

static int run_cmd(const char *c) {
    pid_t p = fork();
    if (p == 0) {
        execl("/bin/sh", "sh", "-c", c, (char*)NULL);
        _exit(127);
    }
    if (p < 0) return -1;
    int st = 0;
    if (waitpid(p, &st, 0) < 0) return -1;
    return WIFEXITED(st) ? WEXITSTATUS(st) : -1;
}

static void child_main(void) {
    if (opt.detach) {
        setsid();
    }
    if (opt.detach && !opt.log_file) {
        int fd = open("/dev/null", O_RDWR);
        if (fd >= 0) {
            dup2(fd, STDIN_FILENO);
            dup2(fd, STDOUT_FILENO);
            dup2(fd, STDERR_FILENO);
            if (fd > 2) close(fd);
        }
    } else if (opt.log_file) {
        int fd = open(opt.log_file, O_WRONLY | O_CREAT | O_APPEND, 0600);
        if (fd >= 0) {
            dup2(fd, STDOUT_FILENO);
            dup2(fd, STDERR_FILENO);
            close(fd);
        }
    }
    /* make root rprivate */
    if (mount(NULL, "/", NULL, MS_REC | MS_PRIVATE, NULL) != 0) {
        die("mount make-rprivate / failed");
    }

    char newroot[8192];
    xsnprintf(newroot, sizeof newroot, "%s/newroot", workdir);
    mkdir(newroot, 0755);

    if (opt.image) {
        char upper[8192], work[8192], opts[16384];
        xsnprintf(upper, sizeof upper, "%s/upper", workdir);
        xsnprintf(work, sizeof work, "%s/ovlwork", workdir);
        mkdir(upper, 0700);
        mkdir(work, 0700);
        xsnprintf(opts, sizeof opts, "lowerdir=%s,upperdir=%s,workdir=%s", opt.rootfs, upper, work);
        if (mount("overlay", newroot, "overlay", 0, opts) != 0) {
            /* fallback to bind mount */
            if (mount(opt.rootfs, newroot, NULL, MS_BIND, NULL) != 0) {
                die("bind mount rootfs failed");
            }
        }
    } else {
        if (mount(opt.rootfs, newroot, NULL, MS_BIND, NULL) != 0) {
            die("bind mount rootfs failed");
        }
    }

    /* bind mounts from -v */
    for (int i = 0; i < opt.volume_count; i++) {
        char spec[8192];
        xsnprintf(spec, sizeof spec, "%s", opt.volumes[i]);
        char *host = spec;
        char *cont = strchr(spec, ':');
        if (!cont) continue;
        *cont = '\0';
        cont++;
        char hostpath[8192];
        if (strchr(host, '/') == NULL) {
            const char *home = getenv("CALBOXC_HOME");
            if (!home || !home[0]) home = "/tmp/.calboxc";
            xsnprintf(hostpath, sizeof hostpath, "%s/volumes/%s", home, host);
        } else {
            xsnprintf(hostpath, sizeof hostpath, "%s", host);
        }
        int ro = 0;
        char *flag = strchr(cont, ':');
        if (flag) { *flag = '\0'; if (strcmp(flag+1, "ro") == 0) ro = 1; }
        char dst[8192];
        xsnprintf(dst, sizeof dst, "%s%s", newroot, cont);
        /* ensure parent dirs */
        char tmp[8192];
        xsnprintf(tmp, sizeof tmp, "%s", dst);
        for (char *q = tmp + strlen(newroot); *q; q++) {
            if (*q == '/') {
                *q = '\0';
                mkdir(tmp, 0755);
                *q = '/';
            }
        }
        if (mkdir(dst, 0755) != 0 && errno != EEXIST) {
            die("mkdir volume dest failed: %s", strerror(errno));
        }
        if (mount(hostpath, dst, NULL, MS_BIND, NULL) != 0) {
            die("bind mount volume failed: %s", strerror(errno));
        }
        if (ro) {
            mount(dst, dst, NULL, MS_BIND | MS_REMOUNT | MS_RDONLY, NULL);
        }
    }

    /* DNS config */
    if (opt.dns_count > 0) {
        char resolv[8192];
        xsnprintf(resolv, sizeof resolv, "%s/etc/resolv.conf", newroot);
        FILE *rf = fopen(resolv, "w");
        if (rf) {
            for (int i = 0; i < opt.dns_count; i++) {
                fprintf(rf, "nameserver %s\n", opt.dns_servers[i]);
            }
            fclose(rf);
        }
    }

    /* /dev */
    char devpath[8192];
    xsnprintf(devpath, sizeof devpath, "%s/dev", newroot);
    mkdir(devpath, 0755);
    if (mount("tmpfs", devpath, "tmpfs", MS_NOSUID | MS_NOEXEC, "mode=755,size=64k") != 0) {
        die("mount /dev tmpfs failed");
    }
    const char *devs[] = { "null", "zero", "full", "random", "urandom", "tty" };
    for (int d = 0; d < 6; d++) {
        char src[256], dst[8192];
        xsnprintf(src, sizeof src, "/dev/%s", devs[d]);
        if (access(src, F_OK) != 0) continue;
        xsnprintf(dst, sizeof dst, "%s/%s", devpath, devs[d]);
        int fd = open(dst, O_WRONLY | O_CREAT | O_TRUNC, 0644);
        if (fd < 0) {
            die("create device node %s failed: %s", dst, strerror(errno));
        }
        close(fd);
        if (mount(src, dst, NULL, MS_BIND, NULL) != 0) {
            die("bind device %s failed: %s", devs[d], strerror(errno));
        }
    }
    /* symlinks */
    char linkpath[8192];
    xsnprintf(linkpath, sizeof linkpath, "%s/fd", devpath);
    if (symlink("/proc/self/fd", linkpath) != 0) { }
    xsnprintf(linkpath, sizeof linkpath, "%s/stdin", devpath);
    if (symlink("/proc/self/fd/0", linkpath) != 0) { }
    xsnprintf(linkpath, sizeof linkpath, "%s/stdout", devpath);
    if (symlink("/proc/self/fd/1", linkpath) != 0) { }
    xsnprintf(linkpath, sizeof linkpath, "%s/stderr", devpath);
    if (symlink("/proc/self/fd/2", linkpath) != 0) { }

    /* /proc */
    char procpath[8192];
    xsnprintf(procpath, sizeof procpath, "%s/proc", newroot);
    mkdir(procpath, 0755);
    if (mount("proc", procpath, "proc", MS_NOSUID | MS_NOEXEC | MS_NODEV, NULL) != 0) {
        die("mount /proc failed: %s", strerror(errno));
    }

    /* /tmp */
    char tmppath[8192];
    xsnprintf(tmppath, sizeof tmppath, "%s/tmp", newroot);
    mkdir(tmppath, 0755);
    if (mount("tmpfs", tmppath, "tmpfs", MS_NOSUID | MS_NODEV, "mode=1777,size=64m") != 0) {
        die("mount /tmp failed");
    }

    /* pivot root */
    char oldroot[8192];
    xsnprintf(oldroot, sizeof oldroot, "%s/.old_root", newroot);
    mkdir(oldroot, 0755);
    if (syscall(SYS_pivot_root, newroot, oldroot) != 0) {
        die("pivot_root failed");
    }
    if (chdir("/") != 0) die("chdir / failed");

    /* detach old root */
    if (umount2("/.old_root", MNT_DETACH) != 0) {
        die("failed to detach host root (/.old_root)");
    }
    rmdir("/.old_root");

    /* readonly remount */
    if (opt.readonly) {
        if (mount(NULL, "/", NULL, MS_BIND | MS_REMOUNT | MS_RDONLY, NULL) != 0) {
            /* ignore failure */
        }
    }

    /* hostname */
    if (opt.hostname && opt.hostname[0]) {
        if (sethostname(opt.hostname, strlen(opt.hostname)) != 0) { }
    }

    /* now drop privs + seccomp + exec */
    apply_shim_and_exec();
}

static int container_child(void *arg) {
    (void)arg;

    /* bridge sync */
    if (opt.bridge && opt.no_net) {
        char msg[16] = "ready\n";
        if (write(g_ready_w, msg, 6) != 6) _exit(127);
        close(g_ready_w);

        char peer[128];
        memset(peer, 0, sizeof peer);
        ssize_t r = read(g_go_r, peer, sizeof peer - 1);
        if (r <= 0) _exit(127);
        close(g_go_r);
        for (char *p = peer; *p; p++) if (*p == '\n') *p = '\0';

        /* configure eth0 */
        char cmd[512];
        xsnprintf(cmd, sizeof cmd, "ip link set %s name eth0 2>/dev/null", peer);
        run_cmd(cmd);
        run_cmd("ip link set eth0 up");
        if (opt.container_ip) {
            xsnprintf(cmd, sizeof cmd, "ip addr add %s dev eth0 2>/dev/null", opt.container_ip);
            run_cmd(cmd);
        }
        if (opt.bridge_ip) {
            char gw[128];
            xsnprintf(gw, sizeof gw, "%s", opt.bridge_ip);
            char *slash = strchr(gw, '/');
            if (slash) *slash = '\0';
            xsnprintf(cmd, sizeof cmd, "ip route add default via %s dev eth0 2>/dev/null", gw);
            run_cmd(cmd);
        }
    } else {
        close(g_ready_w);
        close(g_go_r);
    }

    child_main();
    _exit(127);
    return 0;
}

int run_sandbox(void) {
    /* setup cgroups (parent) */
    setup_cgroups();

    /* pipes for bridge sync */
    int ready_pipe[2], go_pipe[2];
    if (pipe(ready_pipe) != 0 || pipe(go_pipe) != 0) die("pipe failed");

    /* clone child into new namespaces */
    size_t stack_size = 1 << 20;
    char *stack = malloc(stack_size);
    if (!stack) die("malloc stack failed");

    int clone_flags = CLONE_NEWPID | CLONE_NEWNS | CLONE_NEWUTS | CLONE_NEWIPC | SIGCHLD;
    if (opt.no_net) clone_flags |= CLONE_NEWNET;
    if (opt.userns) clone_flags |= CLONE_NEWUSER;

    /* pass pipe fds to child via globals */
    /* We'll store in opt? Use global variables */
    g_ready_w = ready_pipe[1];
    g_go_r = go_pipe[0];

    pid_t pid = clone(container_child, stack + stack_size, clone_flags, NULL);
    if (pid < 0) die("clone failed");

    /* parent closes child-side fds */
    close(ready_pipe[1]);
    close(go_pipe[0]);

    /* userns uid_map: parent writes for child if userns */
    if (opt.userns) {
        char path[128], buf[128];
        xsnprintf(path, sizeof path, "/proc/%d/uid_map", (int)pid);
        xsnprintf(buf, sizeof buf, "0 %d 1\n", (int)getuid());
        FILE *f = fopen(path, "w");
        if (f) { fputs(buf, f); fclose(f); }
        xsnprintf(path, sizeof path, "/proc/%d/setgroups", (int)pid);
        write_file(path, "deny\n");
        xsnprintf(path, sizeof path, "/proc/%d/gid_map", (int)pid);
        f = fopen(path, "w");
        if (f) { fputs(buf, f); fclose(f); }
    }

    /* bridge setup */
    if (opt.bridge && opt.no_net) {
        char buf[16];
        if (read(ready_pipe[0], buf, 6) != 6) die("pipe read failed");
        close(ready_pipe[0]);

        char cmd[512];
        xsnprintf(cmd, sizeof cmd, "ip link add %s type bridge 2>/dev/null", opt.bridge);
        run_cmd(cmd);
        xsnprintf(cmd, sizeof cmd, "ip link set %s up", opt.bridge);
        run_cmd(cmd);
        if (opt.bridge_ip) {
            xsnprintf(cmd, sizeof cmd, "ip addr add %s dev %s 2>/dev/null", opt.bridge_ip, opt.bridge);
            run_cmd(cmd);
        }

        char vethh[64], vethc[64];
        xsnprintf(vethh, sizeof vethh, "vethh%d", (int)pid);
        xsnprintf(vethc, sizeof vethc, "vethc%d", (int)pid);
        xsnprintf(cmd, sizeof cmd, "ip link add %s type veth peer name %s", vethh, vethc);
        if (run_cmd(cmd) != 0) die("veth create failed");
        xsnprintf(cmd, sizeof cmd, "ip link set %s master %s", vethh, opt.bridge);
        run_cmd(cmd);
        xsnprintf(cmd, sizeof cmd, "ip link set %s up", vethh);
        run_cmd(cmd);
        xsnprintf(cmd, sizeof cmd, "ip link set %s netns %d", vethc, (int)pid);
        if (run_cmd(cmd) != 0) die("move veth failed");

        /* IP forwarding */
        run_cmd("sysctl -w net.ipv4.ip_forward=1 >/dev/null 2>&1");

        /* port mapping */
        char cip[128];
        xsnprintf(cip, sizeof cip, "%s", opt.container_ip ? opt.container_ip : "10.88.0.2/24");
        char *slash = strchr(cip, '/');
        if (slash) *slash = '\0';
        for (int i = 0; i < opt.publish_count; i++) {
            char hostport[64], contport[64];
            if (sscanf(opt.publish[i], "%63[^:]:%63s", hostport, contport) == 2) {
                xsnprintf(cmd, sizeof cmd, "iptables -t nat -A PREROUTING -p tcp --dport %s -j DNAT --to-destination %s:%s", hostport, cip, contport);
                run_cmd(cmd);
            }
        }
        if (opt.publish_count > 0) {
            run_cmd("iptables -t nat -A POSTROUTING -s 10.88.0.0/24 -j MASQUERADE");
        }

        xsnprintf(cmd, sizeof cmd, "%s\n", vethc);
        if (write(go_pipe[1], cmd, strlen(cmd)) != (ssize_t)strlen(cmd)) die("pipe write failed");
        close(go_pipe[1]);
    } else {
        close(ready_pipe[0]);
        close(go_pipe[1]);
    }

    if (opt.detach) {
        if (opt.pid_file) {
            FILE *pf = fopen(opt.pid_file, "w");
            if (pf) { fprintf(pf, "%d\n", (int)pid); fclose(pf); }
        }
        workdir = NULL;
        return 0;
    }

    int status = 0;
    if (waitpid(pid, &status, 0) < 0) die("waitpid failed");

    cleanup_cgroups();

    if (WIFEXITED(status)) return WEXITSTATUS(status);
    if (WIFSIGNALED(status)) return 128 + WTERMSIG(status);
    return 1;
}


