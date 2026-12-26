#include "calbox.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/stat.h>
#include <errno.h>

static int write_file(const char *path, const char *val) {
    FILE *f = fopen(path, "w");
    if (!f) return -1;
    if (fputs(val, f) == EOF) { fclose(f); return -1; }
    if (fclose(f) != 0) return -1;
    return 0;
}

static int setup_cgroup_v2(void) {
    cg_ver = 2;
    char suffix[16];
    snprintf(suffix, sizeof suffix, "%d-%04x", (int)getpid(), (unsigned)rand() & 0xffff);
    cg_name = xmalloc(64);
    snprintf(cg_name, 64, "calbox-%s", suffix);
    cg_path = xmalloc(256);
    snprintf(cg_path, 256, "/sys/fs/cgroup/%s", cg_name);

    if (access("/sys/fs/cgroup/cgroup.procs", R_OK) == 0) {
        /* move root pids to host.leaf if not systemd-managed */
        struct stat st;
        if (stat("/sys/fs/cgroup/init.scope", &st) != 0) {
            FILE *fp = fopen("/sys/fs/cgroup/cgroup.procs", "r");
            if (fp) {
                /* ensure host.leaf exists */
                mkdir("/sys/fs/cgroup/host.leaf", 0755);
                if (access("/sys/fs/cgroup/host.leaf", W_OK) == 0) {
                    char line[64];
                    int failed = 0;
                    while (fgets(line, sizeof line, fp)) {
                        /* write pid to host.leaf */
                        char path[256];
                        snprintf(path, sizeof path, "/sys/fs/cgroup/host.leaf/cgroup.procs");
                        if (write_file(path, line) != 0) failed++;
                    }
                    fclose(fp);
                    if (failed > 0) {
                        die("cgroup v2: %d host PID(s) could not be moved; cannot enforce limits safely", failed);
                    }
                } else {
                    fclose(fp);
                }
            }
        }
    }

    /* enable controllers */
    if (access("/sys/fs/cgroup/cgroup.subtree_control", W_OK) == 0) {
        write_file("/sys/fs/cgroup/cgroup.subtree_control", "+memory");
        write_file("/sys/fs/cgroup/cgroup.subtree_control", "+cpu");
        write_file("/sys/fs/cgroup/cgroup.subtree_control", "+pids");
    }

    if (mkdir(cg_path, 0755) != 0) return -1;

    char buf[128];
    snprintf(buf, sizeof buf, "%s", opt.mem_max);
    char path[512];
    snprintf(path, sizeof path, "%s/memory.max", cg_path);
    if (write_file(path, buf) != 0) { rmdir(cg_path); return -1; }

    /* cpu.max format: "quota period" */
    snprintf(path, sizeof path, "%s/cpu.max", cg_path);
    if (write_file(path, opt.cpu_max) != 0) { rmdir(cg_path); return -1; }

    snprintf(buf, sizeof buf, "%d", opt.pids_max);
    snprintf(path, sizeof path, "%s/pids.max", cg_path);
    if (write_file(path, buf) != 0) { rmdir(cg_path); return -1; }

    snprintf(path, sizeof path, "%s/cgroup.procs", cg_path);
    char pidbuf[64];
    snprintf(pidbuf, sizeof pidbuf, "%d", (int)getpid());
    if (write_file(path, pidbuf) != 0) { rmdir(cg_path); return -1; }

    info("cgroup v2 active (mem=%s, cpu='%s', pids=%d)", opt.mem_max, opt.cpu_max, opt.pids_max);
    return 0;
}

static int setup_cgroup_v1(void) {
    cg_ver = 1;
    char suffix[16];
    snprintf(suffix, sizeof suffix, "%d-%04x", (int)getpid(), (unsigned)rand() & 0xffff);
    cg_name = xmalloc(64);
    snprintf(cg_name, 64, "calbox-%s", suffix);

    /* memory */
    char base[256];
    snprintf(base, sizeof base, "/sys/fs/cgroup/memory/%s", cg_name);
    if (mkdir(base, 0755) != 0) return -1;
    char path[512], buf[128];
    snprintf(path, sizeof path, "%s/memory.limit_in_bytes", base);
    snprintf(buf, sizeof buf, "%s", opt.mem_max);
    if (write_file(path, buf) != 0) return -1;
    snprintf(path, sizeof path, "%s/cgroup.procs", base);
    char pidbuf[64];
    snprintf(pidbuf, sizeof pidbuf, "%d", (int)getpid());
    if (write_file(path, pidbuf) != 0) return -1;

    /* cpu */
    snprintf(base, sizeof base, "/sys/fs/cgroup/cpu/%s", cg_name);
    mkdir(base, 0755);
    /* parse quota period */
    int quota, period;
    if (sscanf(opt.cpu_max, "%d %d", &quota, &period) != 2) return -1;
    snprintf(path, sizeof path, "%s/cpu.cfs_quota_us", base);
    snprintf(buf, sizeof buf, "%d", quota);
    if (write_file(path, buf) != 0) return -1;
    snprintf(path, sizeof path, "%s/cpu.cfs_period_us", base);
    snprintf(buf, sizeof buf, "%d", period);
    if (write_file(path, buf) != 0) return -1;
    snprintf(path, sizeof path, "%s/cgroup.procs", base);
    if (write_file(path, pidbuf) != 0) return -1;

    /* pids */
    snprintf(base, sizeof base, "/sys/fs/cgroup/pids/%s", cg_name);
    mkdir(base, 0755);
    snprintf(path, sizeof path, "%s/pids.max", base);
    snprintf(buf, sizeof buf, "%d", opt.pids_max);
    if (write_file(path, buf) != 0) return -1;
    snprintf(path, sizeof path, "%s/cgroup.procs", base);
    if (write_file(path, pidbuf) != 0) return -1;

    info("cgroup v1 active (mem=%s, cpu='%s', pids=%d)", opt.mem_max, opt.cpu_max, opt.pids_max);
    return 0;
}

void setup_cgroups(void) {
    if (getuid() == 0 && !opt.userns) {
        if (access("/sys/fs/cgroup/cgroup.controllers", F_OK) == 0) {
            if (setup_cgroup_v2() == 0) return;
            die("cgroup v2 setup failed — resource limits will NOT be enforced");
        } else if (access("/sys/fs/cgroup/memory", F_OK) == 0 && access("/sys/fs/cgroup/cpu", F_OK) == 0) {
            if (setup_cgroup_v1() == 0) return;
            die("cgroup v1 setup failed — resource limits will NOT be enforced");
        } else {
            warn("no cgroup v1 or v2 found; resource limits NOT enforced");
        }
    } else {
        warn("cgroup limits NOT enforced (requires root without --userns)");
    }
}

void cleanup_cgroups(void) {
    if (cg_ver == 2 && cg_path) {
        char buf[64];
        snprintf(buf, sizeof buf, "%d", (int)getpid());
        write_file("/sys/fs/cgroup/cgroup.procs", buf);
        for (int i = 0; i < 10; i++) {
            if (rmdir(cg_path) == 0) break;
            usleep(50000);
        }
    } else if (cg_ver == 1 && cg_name) {
        const char *ctls[3] = { "memory", "cpu", "pids" };
        for (int c = 0; c < 3; c++) {
            char base[256], root[256], buf[64];
            snprintf(base, sizeof base, "/sys/fs/cgroup/%s/%s", ctls[c], cg_name);
            snprintf(root, sizeof root, "/sys/fs/cgroup/%s/cgroup.procs", ctls[c]);
            snprintf(buf, sizeof buf, "%d", (int)getpid());
            write_file(root, buf);
            rmdir(base);
        }
    }
}
