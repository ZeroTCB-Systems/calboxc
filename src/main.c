#define _GNU_SOURCE
#include "calbox.h"
#include <stdio.h>
#include <stdarg.h>
#include <stdlib.h>
#include <sys/mount.h>
#include <string.h>
#include <unistd.h>
#include <sys/stat.h>
#include <ftw.h>
#include <ctype.h>
#include <time.h>
#include <sys/wait.h>
#include <dirent.h>
static void rm_rf(const char *path);

static void usage(void) {
    fprintf(stderr, "calboxc %s\n", CALBOX_VERSION);
    fprintf(stderr,
"Usage: calboxc [OPTIONS] ROOTFS [--] [COMMAND [ARGS...]]\n"
"  -m, --mem SIZE        Memory limit (default: 100M)\n"
"  -c, --cpu \"Q P\"       CPU quota/period (default: \"50000 100000\")\n"
"  -p, --pids N          Max PIDs (default: 20)\n"
"  -H, --hostname NAME   Box hostname (default: calbox)\n"
"  -n, --net             Share host network (default: isolated)\n"
"  -w, --writable        Mount rootfs read-write (default: read-only)\n"
"  -u, --user UID        Drop to UID:GID inside box\n"
"      --userns          Run inside user namespace\n"
"      --keep-caps       Do not drop capabilities\n"
"      --allow-new-privs Do not set NO_NEW_PRIVS\n"
"      --no-seccomp      Disable seccomp syscall filter\n"
"  -i, --interactive     Force interactive shell\n");
}

static int xsnprintf(char *buf, size_t size, const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    int n = vsnprintf(buf, size, fmt, ap);
    va_end(ap);
    if (n < 0 || (size_t)n >= size) { fprintf(stderr, "path too long\n"); exit(1); }
    return n;
}

static int is_number(const char *s) {
    if (!s || !*s) return 0;
    for (; *s; s++) if (!isdigit((unsigned char)*s)) return 0;
    return 1;
}

static char *calboxc_home(void) {
    const char *h = getenv("CALBOXC_HOME");
    if (h && h[0]) return strdup(h);
    const char *home = getenv("HOME");
    if (!home || !home[0]) home = "/tmp";
    char buf[4096];
    xsnprintf(buf, sizeof buf, "%s/.calboxc", home);
    return strdup(buf);
}

static void ensure_dir(const char *p) {
    char tmp[4096];
    xsnprintf(tmp, sizeof tmp, "%s", p);
    for (char *q = tmp + 1; *q; q++) {
        if (*q == '/') {
            *q = '\0';
            mkdir(tmp, 0700);
            *q = '/';
        }
    }
    mkdir(tmp, 0700);
}

static int cmd_images(void) {
    char *home = calboxc_home();
    char idx[4096];
    xsnprintf(idx, sizeof idx, "%s/images/index", home);
    FILE *f = fopen(idx, "r");
    if (!f) { printf("no images\n"); free(home); return 0; }
    char line[1024];
    while (fgets(line, sizeof line, f)) {
        printf("%s", line);
    }
    fclose(f);
    free(home);
    return 0;
}

static int cmd_import(int argc, char **argv) {
    if (argc < 4) { fprintf(stderr, "usage: calboxc import ROOTFS NAME\n"); return 1; }
    const char *rootfs = argv[2];
    const char *name = argv[3];
    struct stat st;
    if (stat(rootfs, &st) != 0 || !S_ISDIR(st.st_mode)) {
        fprintf(stderr, "calboxc: ROOTFS not a directory\n");
        return 1;
    }
    char *home = calboxc_home();
    char imgdir[4096];
    xsnprintf(imgdir, sizeof imgdir, "%s/images", home);
    ensure_dir(imgdir);
    char id[64];
    xsnprintf(id, sizeof id, "img-%ld", (long)time(NULL));
    char dest[4096];
    xsnprintf(dest, sizeof dest, "%s/%s", imgdir, id);
    ensure_dir(dest);
    char rootfsdest[4096];
    xsnprintf(rootfsdest, sizeof rootfsdest, "%s/rootfs", dest);
    ensure_dir(rootfsdest);
    char src[8192];
    xsnprintf(src, sizeof src, "%s/.", rootfs);
    pid_t cpid = fork();
    if (cpid == 0) {
        execlp("cp", "cp", "-a", src, rootfsdest, (char*)NULL);
        _exit(127);
    }
    int cst = 0;
    if (cpid < 0 || waitpid(cpid, &cst, 0) < 0 || !WIFEXITED(cst) || WEXITSTATUS(cst) != 0) {
        fprintf(stderr, "calboxc: copy failed\n"); free(home); return 1;
    }
    char idx[4096];
    xsnprintf(idx, sizeof idx, "%s/index", imgdir);
    FILE *f = fopen(idx, "a");
    if (f) { fprintf(f, "%s %s\n", id, name); fclose(f); }
    printf("imported %s as %s\n", name, id);
    free(home);
    return 0;
}

static int cmd_rmi(int argc, char **argv) {
    if (argc < 3) { fprintf(stderr, "usage: calboxc rmi NAME\n"); return 1; }
    const char *name = argv[2];
    char *home = calboxc_home();
    char imgdir[4096];
    xsnprintf(imgdir, sizeof imgdir, "%s/images", home);
    char idx[4096];
    xsnprintf(idx, sizeof idx, "%s/index", imgdir);
    FILE *f = fopen(idx, "r");
    if (!f) { fprintf(stderr, "calboxc: no images\n"); free(home); return 1; }
    char lines[1024][256];
    int n = 0;
    char line[1024];
    char target_id[256] = "";
    while (fgets(line, sizeof line, f) && n < 1024) {
        char id[256], nm[256];
        if (sscanf(line, "%255s %255s", id, nm) == 2) {
            if (strcmp(nm, name) == 0) { xsnprintf(target_id, sizeof target_id, "%s", id); }
            else { xsnprintf(lines[n], sizeof lines[n], "%s %s\n", id, nm); n++; }
        }
    }
    fclose(f);
    if (target_id[0] == '\0') { fprintf(stderr, "calboxc: image not found\n"); free(home); return 1; }
    char rmcmd[8192];
    xsnprintf(rmcmd, sizeof rmcmd, "%s/%s", imgdir, target_id);
    /* remove directory */
    rm_rf(rmcmd);
    f = fopen(idx, "w");
    if (f) {
        for (int i = 0; i < n; i++) fputs(lines[i], f);
        fclose(f);
    }
    printf("removed %s\n", name);
    free(home);
    return 0;
}

static int rm_cb(const char *path, const struct stat *st, int typeflag, struct FTW *ftw) {
    (void)st; (void)ftw;
    /* never descend into newroot; it may be a live mount */
    if (typeflag == FTW_D && strstr(path, "/newroot") != NULL) {
        umount2(path, MNT_DETACH);
        return FTW_SKIP_SUBTREE;
    }
    if (typeflag == FTW_DP) rmdir(path);
    else unlink(path);
    return 0;
}

static void rm_rf(const char *path) {
    nftw(path, rm_cb, 64, FTW_DEPTH | FTW_PHYS);
}

static int cmd_start(int argc, char **argv) {
    const char *id = NULL;
    int detach = 0;
    char *pid_file = NULL;
    char *bridge = NULL;
    char *bridge_ip = NULL;
    char *container_ip = NULL;
    char **publish = NULL;
    int publish_count = 0;
    for (int i = 2; i < argc; i++) {
        if (strcmp(argv[i], "--detach") == 0 || strcmp(argv[i], "-d") == 0) { detach = 1; }
        else if (strcmp(argv[i], "--pid-file") == 0 && i + 1 < argc) { pid_file = strdup(argv[++i]); }
        else if (strcmp(argv[i], "--bridge") == 0 && i + 1 < argc) { bridge = strdup(argv[++i]); }
        else if (strcmp(argv[i], "--bridge-ip") == 0 && i + 1 < argc) { bridge_ip = strdup(argv[++i]); }
        else if (strcmp(argv[i], "--ip") == 0 && i + 1 < argc) { container_ip = strdup(argv[++i]); }
        else if ((strcmp(argv[i], "-p") == 0 || strcmp(argv[i], "--publish") == 0) && i + 1 < argc) {
            publish_count++;
            publish = realloc(publish, (size_t)publish_count * sizeof(char*));
            publish[publish_count - 1] = strdup(argv[++i]);
        }
        else if (!id) { id = argv[i]; }
    }
    if (!id) {
        free(pid_file); free(bridge); free(bridge_ip); free(container_ip);
        for (int i = 0; i < publish_count; i++) free(publish[i]);
        free(publish);
        fprintf(stderr, "usage: calboxc start CONTAINER_ID [--detach]\n"); return 1;
    }
    char *home = calboxc_home();
    char cfg[4096];
    xsnprintf(cfg, sizeof cfg, "%s/containers/%s/config", home, id);
    FILE *f = fopen(cfg, "r");
    if (!f) {
        free(pid_file); free(bridge); free(bridge_ip); free(container_ip);
        for (int i = 0; i < publish_count; i++) free(publish[i]);
        free(publish);
        fprintf(stderr, "calboxc: container not found: %s\n", id); free(home); return 1;
    }
    /* defaults */
    opt.mem_max = strdup("100M");
    opt.cpu_max = strdup("50000 100000");
    opt.pids_max = 20;
    opt.hostname = strdup("calbox");
    opt.no_net = 1;
    opt.readonly = 1;
    opt.drop_uid = NULL;
    opt.userns = 0;
    opt.keep_caps = 0;
    opt.allow_new_privs = 0;
    opt.seccomp = 1;
    opt.interactive = 0;
    opt.rootfs = NULL;
    opt.image = NULL;
    opt.log_file = NULL;
    opt.detach = 0;
    opt.json = 0;
    opt.pid_file = NULL;
    opt.bridge = NULL;
    opt.bridge_ip = strdup("10.88.0.1/24");
    opt.container_ip = strdup("10.88.0.2/24");
    opt.publish = NULL;
    opt.publish_count = 0;
    opt.dns_servers = NULL;
    if (detach) opt.detach = 1;
    if (pid_file) opt.pid_file = pid_file;
    if (bridge) { opt.bridge = bridge; opt.no_net = 1; }
    if (bridge_ip) { free(opt.bridge_ip); opt.bridge_ip = bridge_ip; }
    if (container_ip) { free(opt.container_ip); opt.container_ip = container_ip; }
    if (publish_count > 0) { opt.publish = publish; opt.publish_count = publish_count; }
    opt.dns_count = 0;
    opt.volumes = NULL;
    opt.volume_count = 0;
    opt.cmd = NULL;
    opt.cmd_count = 0;
    char line[1024];
    (void)0;
    while (fgets(line, sizeof line, f)) {
        char key[256], val[8192];
        if (sscanf(line, "%255[^=]=%8191[^\n]", key, val) == 2) {
            if (strcmp(key, "rootfs") == 0) { free(opt.rootfs); opt.rootfs = strdup(val); }
            else if (strcmp(key, "image") == 0) { free(opt.image); opt.image = strdup(val); }
            else if (strcmp(key, "hostname") == 0) { free(opt.hostname); opt.hostname = strdup(val); }
            else if (strcmp(key, "mem") == 0) { free(opt.mem_max); opt.mem_max = strdup(val); }
            else if (strcmp(key, "cpu") == 0) { free(opt.cpu_max); opt.cpu_max = strdup(val); }
            else if (strcmp(key, "pids") == 0) opt.pids_max = atoi(val);
            else if (strcmp(key, "userns") == 0) opt.userns = atoi(val);
            else if (strcmp(key, "readonly") == 0) opt.readonly = atoi(val);
            else if (strcmp(key, "no_net") == 0) opt.no_net = atoi(val);
            else if (strcmp(key, "log_file") == 0) { free(opt.log_file); opt.log_file = strdup(val); }
            else if (strcmp(key, "cmd_count") == 0) {
                opt.cmd_count = atoi(val);
                if (opt.cmd_count > 0) {
                    opt.cmd = calloc((size_t)opt.cmd_count + 1, sizeof(char*));
                }
            } else if (strncmp(key, "cmd_", 4) == 0) {
                int idx = atoi(key + 4);
                if (opt.cmd && idx >= 0 && idx < opt.cmd_count) {
                    free(opt.cmd[idx]);
                    opt.cmd[idx] = strdup(val);
                }
            }
        }
    }
    fclose(f);
    if (opt.cmd_count > 0 && opt.cmd) opt.cmd[opt.cmd_count] = NULL;
    /* resolve image if needed */
    if (opt.image && !opt.rootfs) {
        char idxp[4096];
        xsnprintf(idxp, sizeof idxp, "%s/images/index", home);
        FILE *fi = fopen(idxp, "r");
        char target_id[256] = "";
        if (fi) {
            char line2[1024];
            while (fgets(line2, sizeof line2, fi)) {
                char idd[256], nm[256];
                if (sscanf(line2, "%255s %255s", idd, nm) == 2 && strcmp(nm, opt.image) == 0) {
                    snprintf(target_id, sizeof target_id, "%s", idd);
                }
            }
            fclose(fi);
        }
        if (target_id[0]) {
            char rpath[8192];
            xsnprintf(rpath, sizeof rpath, "%s/images/%s/rootfs", home, target_id);
            free(opt.rootfs);
            opt.rootfs = strdup(rpath);
        }
    }
    if (!opt.rootfs) { fprintf(stderr, "calboxc: no rootfs in container\n"); free(home); return 1; }
    if (opt.bridge) {
        for (const char *p = opt.bridge; *p; p++) if (!(isalnum((unsigned char)*p) || *p == '_' || *p == '-')) { fprintf(stderr, "invalid bridge name\n"); free(home); return 1; }
    }
    if (opt.detach && !opt.pid_file) {
        char ppath[4096];
        xsnprintf(ppath, sizeof ppath, "%s/containers/%s/pid", home, id);
        opt.pid_file = strdup(ppath);
    }

    umask(077);
    char tmpl[] = "/tmp/calbox.XXXXXX";
    workdir = mkdtemp(tmpl);
    if (!workdir) { free(pid_file); free(bridge); free(bridge_ip); free(container_ip); for (int i = 0; i < publish_count; i++) free(publish[i]); free(publish); free(home); die("mkdtemp failed"); }
    workdir = strdup(tmpl);

    int rc = run_sandbox();
    if (!opt.detach) {
        rm_rf(workdir);
    }
    free(pid_file); free(bridge); free(bridge_ip); free(container_ip);
    for (int i = 0; i < publish_count; i++) free(publish[i]);
    free(publish);
    free(home);
    return rc;
}

static int cmd_ps(void) {
    char *home = calboxc_home();
    char cdir[4096];
    xsnprintf(cdir, sizeof cdir, "%s/containers", home);
    DIR *d = opendir(cdir);
    if (!d) {
        if (opt.json) printf("[]\n"); else printf("no containers\n");
        free(home); return 0;
    }
    if (opt.json) printf("[");
    int first = 1;
    struct dirent *e;
    while ((e = readdir(d)) != NULL) {
        if (e->d_name[0] == '.') continue;
        if (opt.json) {
            if (!first) printf(",");
            printf("\"%s\"", e->d_name);
            first = 0;
        } else {
            printf("%s\n", e->d_name);
        }
    }
    if (opt.json) printf("]\n");
    closedir(d);
    free(home);
    return 0;
}

static int cmd_rm(int argc, char **argv) {
    if (argc < 3) { fprintf(stderr, "usage: calboxc rm CONTAINER_ID\n"); return 1; }
    char *home = calboxc_home();
    char dir[4096];
    xsnprintf(dir, sizeof dir, "%s/containers/%s", home, argv[2]);
    rm_rf(dir);
    printf("removed %s\n", argv[2]);
    free(home);
    return 0;
}

static int cmd_inspect(int argc, char **argv) {
    if (argc < 3) { fprintf(stderr, "usage: calboxc inspect CONTAINER_ID\n"); return 1; }
    char *home = calboxc_home();
    char cfg[4096];
    xsnprintf(cfg, sizeof cfg, "%s/containers/%s/config", home, argv[2]);
    FILE *f = fopen(cfg, "r");
    if (!f) { fprintf(stderr, "calboxc: container not found: %s\n", argv[2]); free(home); return 1; }
    if (opt.json) printf("{");
    char line[1024];
    int first = 1;
    while (fgets(line, sizeof line, f)) {
        char key[256], val[8192];
        if (sscanf(line, "%255[^=]=%8191[^\n]", key, val) == 2) {
            if (opt.json) {
                if (!first) printf(",");
                printf("\"%s\":\"%s\"", key, val);
                first = 0;
            } else {
                fputs(line, stdout);
            }
        }
    }
    if (opt.json) printf("}\n");
    fclose(f);
    free(home);
    return 0;
}

static int cmd_volume_create(int argc, char **argv) {
    if (argc < 4) { fprintf(stderr, "usage: calboxc volume create NAME\n"); return 1; }
    char *home = calboxc_home();
    char dir[4096];
    xsnprintf(dir, sizeof dir, "%s/volumes/%s", home, argv[3]);
    ensure_dir(dir);
    printf("created volume %s\n", argv[3]);
    free(home);
    return 0;
}

static int cmd_logs(int argc, char **argv) {
    if (argc < 3) { fprintf(stderr, "usage: calboxc logs CONTAINER_ID\n"); return 1; }
    char *home = calboxc_home();
    char cfg[4096];
    xsnprintf(cfg, sizeof cfg, "%s/containers/%s/config", home, argv[2]);
    FILE *f = fopen(cfg, "r");
    char logpath[8192] = "";
    if (f) {
        char line[1024];
        while (fgets(line, sizeof line, f)) {
            char key[256], val[8192];
            if (sscanf(line, "%255[^=]=%8191[^\n]", key, val) == 2 && strcmp(key, "log_file") == 0) {
                xsnprintf(logpath, sizeof logpath, "%s", val);
            }
        }
        fclose(f);
    }
    if (logpath[0] == '\0') {
        xsnprintf(logpath, sizeof logpath, "%s/containers/%s/log", home, argv[2]);
    }
    FILE *lf = fopen(logpath, "r");
    if (!lf) { fprintf(stderr, "calboxc: no logs for %s\n", argv[2]); free(home); return 1; }
    char buf[4096];
    size_t n;
    while ((n = fread(buf, 1, sizeof buf, lf)) > 0) fwrite(buf, 1, n, stdout);
    fclose(lf);
    free(home);
    return 0;
}

static int cmd_exec(int argc, char **argv) {
    const char *id = argv[2];
    int i = 3;
    if (i < argc && strcmp(argv[i], "--") == 0) i++;
    if (i >= argc) { fprintf(stderr, "usage: calboxc exec ID -- COMMAND\n"); return 1; }
    char *home = calboxc_home();
    char pidpath[4096];
    xsnprintf(pidpath, sizeof pidpath, "%s/containers/%s/pid", home, id);
    FILE *pf = fopen(pidpath, "r");
    char pidstr[64] = "";
    if (pf) { if (fgets(pidstr, sizeof pidstr, pf)) { /* trim */ } fclose(pf); }
    /* trim newline */
    for (char *p = pidstr; *p; p++) if (*p == '\n') *p = '\0';
    if (pidstr[0] == '\0') {
        /* try direct pid file? */
        fprintf(stderr, "calboxc: no running pid for %s\n", id);
        free(home);
        return 1;
    }
    /* build nsenter argv */
    int n = argc - i + 6;
    char **av = calloc((size_t)n + 1, sizeof(char*));
    if (!av) die("out of memory");
    int k = 0;
    av[k++] = strdup("nsenter");
    av[k++] = strdup("-t");
    av[k++] = strdup(pidstr);
    av[k++] = strdup("-m");
    av[k++] = strdup("-u");
    av[k++] = strdup("-i");
    av[k++] = strdup("-n");
    av[k++] = strdup("-p");
    av[k++] = strdup("--");
    for (int j = i; j < argc; j++) if (argv[j]) av[k++] = strdup(argv[j]);
    av[k] = NULL;
    execvp("nsenter", av);
    perror("execvp nsenter");
    for (int j = 0; j < k; j++) free(av[j]);
    free(av);
    free(home);
    return 1;
}

static int cmd_stats(int argc, char **argv) {
    if (argc < 3) { fprintf(stderr, "usage: calboxc stats CONTAINER_ID\n"); return 1; }
    char *home = calboxc_home();
    char pidpath[4096];
    xsnprintf(pidpath, sizeof pidpath, "%s/containers/%s/pid", home, argv[2]);
    FILE *pf = fopen(pidpath, "r");
    if (!pf) { fprintf(stderr, "calboxc: no running pid for %s\n", argv[2]); free(home); return 1; }
    char pidstr[64];
    if (!fgets(pidstr, sizeof pidstr, pf)) { fclose(pf); free(home); return 1; }
    fclose(pf);
    for (char *p = pidstr; *p; p++) if (*p == '\n') *p = '\0';
    char cgpath[8192] = "";
    char procpath[4096];
    xsnprintf(procpath, sizeof procpath, "/proc/%s/cgroup", pidstr);
    FILE *cf = fopen(procpath, "r");
    if (cf) {
        char line[1024];
        while (fgets(line, sizeof line, cf)) {
            /* format: 0::/path */
            char *colon = strchr(line, ':');
            if (colon) {
                char *path = strchr(colon + 1, ':');
                if (path) {
                    path++;
                    /* trim newline */
                    for (char *p = path; *p; p++) if (*p == '\n') *p = '\0';
                    if (path[0]) { snprintf(cgpath, sizeof cgpath, "/sys/fs/cgroup%s", path); }
                }
            }
        }
        fclose(cf);
    }
    if (cgpath[0] == '\0') {
        snprintf(cgpath, sizeof cgpath, "/sys/fs/cgroup");
    }
    printf("container=%s pid=%s cgroup=%s\n", argv[2], pidstr, cgpath);
    /* memory */
    char fpath[8192];
    xsnprintf(fpath, sizeof fpath, "%s/memory.current", cgpath);
    FILE *mf = fopen(fpath, "r");
    if (mf) { char buf[128]; if (fgets(buf, sizeof buf, mf)) printf("memory.current=%s", buf); fclose(mf); }
    xsnprintf(fpath, sizeof fpath, "%s/memory.max", cgpath);
    mf = fopen(fpath, "r");
    if (mf) { char buf[128]; if (fgets(buf, sizeof buf, mf)) printf("memory.max=%s", buf); fclose(mf); }
    xsnprintf(fpath, sizeof fpath, "%s/pids.current", cgpath);
    mf = fopen(fpath, "r");
    if (mf) { char buf[128]; if (fgets(buf, sizeof buf, mf)) printf("pids.current=%s", buf); fclose(mf); }
    free(home);
    return 0;
}

static int cmd_attach(int argc, char **argv) {
    /* reuse exec logic with default shell */
    if (argc < 3) { fprintf(stderr, "usage: calboxc attach CONTAINER_ID\n"); return 1; }
    /* build a new argv: exec ID -- /bin/sh */
    int n = argc + 3;
    char **av = calloc((size_t)n, sizeof(char*));
    if (!av) die("out of memory");
    av[0] = argv[0];
    av[1] = (char*)"exec";
    av[2] = argv[2];
    av[3] = (char*)"--";
    av[4] = (char*)"/bin/sh";
    av[5] = NULL;
    int r = cmd_exec(6, av);
    free(av);
    return r;
}

static int create_mode = 0;

static void cleanup_workdir(void) {
    if (workdir) {
        char nr[8192];
        snprintf(nr, sizeof nr, "%s/newroot", workdir);
        umount2(nr, MNT_DETACH);
        rm_rf(workdir);
    }
}

int main(int argc, char **argv) {
    atexit(cleanup_workdir);
    if (argc >= 2 && strcmp(argv[1], "create") == 0) { create_mode = 1; argc--; argv++; }
    if (argc >= 2 && strcmp(argv[1], "start") == 0) return cmd_start(argc, argv);
    if (argc >= 2 && strcmp(argv[1], "ps") == 0) return cmd_ps();
    if (argc >= 2 && strcmp(argv[1], "rm") == 0) return cmd_rm(argc, argv);
    if (argc >= 2 && strcmp(argv[1], "inspect") == 0) return cmd_inspect(argc, argv);
    if (argc >= 2 && strcmp(argv[1], "logs") == 0) return cmd_logs(argc, argv);
    if (argc >= 3 && strcmp(argv[1], "exec") == 0) return cmd_exec(argc, argv);
    if (argc >= 3 && strcmp(argv[1], "stats") == 0) return cmd_stats(argc, argv);
    if (argc >= 2 && strcmp(argv[1], "attach") == 0) return cmd_attach(argc, argv);
    if (argc >= 3 && strcmp(argv[1], "volume") == 0 && strcmp(argv[2], "create") == 0) return cmd_volume_create(argc, argv);
    if (argc >= 2 && strcmp(argv[1], "version") == 0) { printf("calboxc %s\n", CALBOX_VERSION); return 0; }
    if (argc >= 2 && strcmp(argv[1], "images") == 0) return cmd_images();
    if (argc >= 2 && strcmp(argv[1], "import") == 0) return cmd_import(argc, argv);
    if (argc >= 2 && strcmp(argv[1], "rmi") == 0) return cmd_rmi(argc, argv);

    umask(077);
    opt.mem_max = strdup("100M");
    opt.cpu_max = strdup("50000 100000");
    opt.pids_max = 20;
    opt.hostname = strdup("calbox");
    opt.no_net = 1;
    opt.readonly = 1;
    opt.drop_uid = NULL;
    opt.userns = 0;
    opt.keep_caps = 0;
    opt.allow_new_privs = 0;
    opt.seccomp = 1;
    opt.interactive = 0;
    opt.rootfs = NULL;
    opt.image = NULL;
    opt.log_file = NULL;
    opt.detach = 0;
    opt.json = 0;
    opt.pid_file = NULL;
    opt.bridge = NULL;
    opt.bridge_ip = strdup("10.88.0.1/24");
    opt.container_ip = strdup("10.88.0.2/24");
    opt.publish = NULL;
    opt.publish_count = 0;
    opt.dns_servers = NULL;
    opt.dns_count = 0;
    opt.volumes = NULL;
    opt.volume_count = 0;
    opt.cmd = NULL;
    opt.cmd_count = 0;

    int i = 1;
    int seen_dashdash = 0;
    for (; i < argc; i++) {
        if (strcmp(argv[i], "-m") == 0 || strcmp(argv[i], "--mem") == 0) {
            if (i+1 >= argc) { usage(); return 1; }
            free(opt.mem_max); opt.mem_max = strdup(argv[++i]);
        } else if (strcmp(argv[i], "-c") == 0 || strcmp(argv[i], "--cpu") == 0) {
            if (i+1 >= argc) { usage(); return 1; }
            free(opt.cpu_max); opt.cpu_max = strdup(argv[++i]);
        } else if (strcmp(argv[i], "-p") == 0 || strcmp(argv[i], "--pids") == 0) {
            if (i+1 >= argc) { usage(); return 1; }
            opt.pids_max = atoi(argv[++i]);
        } else if (strcmp(argv[i], "-H") == 0 || strcmp(argv[i], "--hostname") == 0) {
            if (i+1 >= argc) { usage(); return 1; }
            free(opt.hostname); opt.hostname = strdup(argv[++i]);
        } else if (strcmp(argv[i], "-n") == 0 || strcmp(argv[i], "--net") == 0) {
            opt.no_net = 0;
        } else if (strcmp(argv[i], "-w") == 0 || strcmp(argv[i], "--writable") == 0) {
            opt.readonly = 0;
        } else if (strcmp(argv[i], "-u") == 0 || strcmp(argv[i], "--user") == 0) {
            if (i+1 >= argc) { usage(); return 1; }
            opt.drop_uid = strdup(argv[++i]);
        } else if (strcmp(argv[i], "--userns") == 0) {
            opt.userns = 1;
        } else if (strcmp(argv[i], "--keep-caps") == 0) {
            opt.keep_caps = 1;
        } else if (strcmp(argv[i], "--allow-new-privs") == 0) {
            opt.allow_new_privs = 1;
        } else if (strcmp(argv[i], "--no-seccomp") == 0) {
            opt.seccomp = 0;
        } else if (strcmp(argv[i], "--dns") == 0) {
            if (i+1 >= argc) { usage(); return 1; }
            opt.dns_count++;
            opt.dns_servers = realloc(opt.dns_servers, (size_t)opt.dns_count * sizeof(char*));
            opt.dns_servers[opt.dns_count - 1] = strdup(argv[++i]);
        } else if (strcmp(argv[i], "--json") == 0) {
            opt.json = 1;
        } else if (strcmp(argv[i], "-d") == 0 || strcmp(argv[i], "--detach") == 0) {
            opt.detach = 1;
        } else if (strcmp(argv[i], "--bridge") == 0) {
            if (i+1 >= argc) { usage(); return 1; }
            opt.bridge = strdup(argv[++i]);
            opt.no_net = 1;
        } else if (strcmp(argv[i], "--bridge-ip") == 0) {
            if (i+1 >= argc) { usage(); return 1; }
            free(opt.bridge_ip); opt.bridge_ip = strdup(argv[++i]);
        } else if (strcmp(argv[i], "--ip") == 0) {
            if (i+1 >= argc) { usage(); return 1; }
            free(opt.container_ip); opt.container_ip = strdup(argv[++i]);
        } else if (strcmp(argv[i], "-p") == 0 || strcmp(argv[i], "--publish") == 0) {
            if (i+1 >= argc) { usage(); return 1; }
            opt.publish_count++;
            opt.publish = realloc(opt.publish, (size_t)opt.publish_count * sizeof(char*));
            opt.publish[opt.publish_count - 1] = strdup(argv[++i]);
        } else if (strcmp(argv[i], "--pid-file") == 0) {
            if (i+1 >= argc) { usage(); return 1; }
            opt.pid_file = strdup(argv[++i]);
        } else if (strcmp(argv[i], "--log-file") == 0) {
            if (i+1 >= argc) { usage(); return 1; }
            opt.log_file = strdup(argv[++i]);
        } else if (strcmp(argv[i], "--image") == 0) {
            if (i+1 >= argc) { usage(); return 1; }
            opt.image = strdup(argv[++i]);
        } else if (strcmp(argv[i], "-v") == 0 || strcmp(argv[i], "--volume") == 0) {
            if (i+1 >= argc) { usage(); return 1; }
            opt.volume_count++;
            opt.volumes = realloc(opt.volumes, (size_t)opt.volume_count * sizeof(char*));
            opt.volumes[opt.volume_count - 1] = strdup(argv[++i]);
        } else if (strcmp(argv[i], "-i") == 0 || strcmp(argv[i], "--interactive") == 0) {
            opt.interactive = 1;
        } else if (strcmp(argv[i], "-h") == 0 || strcmp(argv[i], "--help") == 0) {
            usage(); return 0;
        } else if (strcmp(argv[i], "--version") == 0) {
            printf("calboxc %s\n", CALBOX_VERSION); return 0;
        } else if (strcmp(argv[i], "--") == 0) {
            seen_dashdash = 1;
            i++;
            break;
        } else if (argv[i][0] == '-') {
            usage(); return 1;
        } else {
            break;
        }
    }

    if (!seen_dashdash && i < argc && argv[i][0] != '-') {
        opt.rootfs = strdup(argv[i++]);
    }
    /* remaining are command */
    int n = argc - i;
    if (n > 0) {
        if (strcmp(argv[i], "--") == 0) { i++; n--; }
        opt.cmd_count = n;
        opt.cmd = calloc((size_t)n + 1, sizeof(char*));
        for (int j = 0; j < n; j++) opt.cmd[j] = strdup(argv[i + j]);
        opt.cmd[n] = NULL;
    }

    /* resolve --image to a rootfs path */
    if (opt.image) {
        char *home = calboxc_home();
        char idx[4096];
        xsnprintf(idx, sizeof idx, "%s/images/index", home);
        FILE *f = fopen(idx, "r");
        char target_id[256] = "";
        if (f) {
            char line[1024];
            while (fgets(line, sizeof line, f)) {
                char id[256], nm[256];
                if (sscanf(line, "%255s %255s", id, nm) == 2 && strcmp(nm, opt.image) == 0) {
                    snprintf(target_id, sizeof target_id, "%s", id);
                }
            }
            fclose(f);
        }
        if (target_id[0] == '\0') { fprintf(stderr, "calboxc: image not found: %s\n", opt.image); free(home); return 1; }
        char rpath[8192];
        xsnprintf(rpath, sizeof rpath, "%s/images/%s/rootfs", home, target_id);
        free(opt.rootfs);
        opt.rootfs = strdup(rpath);
        free(home);
    }

    if (!opt.rootfs) { usage(); return 1; }

    /* validation */
    struct stat st;
    if (stat(opt.rootfs, &st) != 0 || !S_ISDIR(st.st_mode)) {
        die("ROOTFS '%s' is not a directory", opt.rootfs);
    }
    char shpath[4096];
    xsnprintf(shpath, sizeof shpath, "%s/bin/sh", opt.rootfs);
    if (access(shpath, X_OK) != 0) die("missing executable %s", shpath);

    char *rp = realpath(opt.rootfs, NULL);
    if (!rp) die("cannot resolve ROOTFS");
    if (strcmp(rp, "/") == 0) die("refusing '/' as ROOTFS");
    free(opt.rootfs); opt.rootfs = rp;

    if (opt.userns == 0 && getuid() != 0) die("must be root (or pass --userns)");
    if (opt.pids_max <= 0 || opt.pids_max > 100000) die("pids must be a positive integer");
    if (opt.drop_uid && !is_number(opt.drop_uid)) die("user must be a numeric UID");
    if (opt.mem_max && strchr(opt.mem_max, '\n')) die("invalid mem value");
    if (opt.cpu_max && strchr(opt.cpu_max, '\n')) die("invalid cpu value");
    if (opt.bridge) {
        for (const char *p = opt.bridge; *p; p++) {
            if (!(isalnum((unsigned char)*p) || *p == '_' || *p == '-')) die("invalid bridge name");
        }
    }
    if (opt.bridge_ip) {
        for (const char *p = opt.bridge_ip; *p; p++) {
            if (!(isdigit((unsigned char)*p) || *p == '.' || *p == '/')) die("invalid bridge ip");
        }
    }
    if (opt.container_ip) {
        for (const char *p = opt.container_ip; *p; p++) {
            if (!(isdigit((unsigned char)*p) || *p == '.' || *p == '/')) die("invalid container ip");
        }
    }
    for (int i = 0; i < opt.dns_count; i++) {
        for (const char *p = opt.dns_servers[i]; *p; p++) {
            if (!(isdigit((unsigned char)*p) || *p == '.')) die("invalid dns ip");
        }
    }
    for (int i = 0; i < opt.publish_count; i++) {
        char h[64], c[64];
        if (sscanf(opt.publish[i], "%63[^:]:%63s", h, c) != 2) die("invalid publish spec");
        for (const char *p = h; *p; p++) if (!isdigit((unsigned char)*p)) die("invalid publish port");
        for (const char *p = c; *p; p++) if (!isdigit((unsigned char)*p)) die("invalid publish port");
    }
    if (opt.rootfs && (strchr(opt.rootfs, ',') || strchr(opt.rootfs, '\n'))) die("invalid rootfs path");
    for (int i = 0; i < opt.volume_count; i++) {
        if (strchr(opt.volumes[i], '\n')) die("invalid volume spec");
    }

    /* default command */
    if (opt.cmd_count == 0) {
        if (opt.interactive || isatty(0)) {
            opt.cmd_count = 2;
            opt.cmd = calloc(3, sizeof(char*));
            opt.cmd[0] = strdup("/bin/sh");
            opt.cmd[1] = strdup("-i");
            opt.cmd[2] = NULL;
        } else {
            opt.cmd_count = 1;
            opt.cmd = calloc(2, sizeof(char*));
            opt.cmd[0] = strdup("/bin/sh");
            opt.cmd[1] = NULL;
        }
    }

    if (create_mode) {
        char *home = calboxc_home();
        char cdir[4096];
        xsnprintf(cdir, sizeof cdir, "%s/containers", home);
        ensure_dir(cdir);
        char id[64];
        xsnprintf(id, sizeof id, "ctr-%ld", (long)time(NULL));
        char dir[4096];
        xsnprintf(dir, sizeof dir, "%s/%s", cdir, id);
        ensure_dir(dir);
        if (!opt.log_file) {
            char lpath[4096];
            xsnprintf(lpath, sizeof lpath, "%s/log", dir);
            opt.log_file = strdup(lpath);
        }
        char cfg[4096];
        xsnprintf(cfg, sizeof cfg, "%s/config", dir);
        FILE *f = fopen(cfg, "w");
        if (f) {
            fprintf(f, "id=%s\n", id);
            fprintf(f, "rootfs=%s\n", opt.rootfs ? opt.rootfs : "");
            if (opt.image) fprintf(f, "image=%s\n", opt.image);
            fprintf(f, "hostname=%s\n", opt.hostname);
            fprintf(f, "mem=%s\n", opt.mem_max);
            fprintf(f, "cpu=%s\n", opt.cpu_max);
            fprintf(f, "pids=%d\n", opt.pids_max);
            fprintf(f, "userns=%d\n", opt.userns);
            fprintf(f, "readonly=%d\n", opt.readonly);
            fprintf(f, "no_net=%d\n", opt.no_net);
            if (opt.log_file) fprintf(f, "log_file=%s\n", opt.log_file);
            fprintf(f, "cmd_count=%d\n", opt.cmd_count);
            for (int j = 0; j < opt.cmd_count; j++) {
                fprintf(f, "cmd_%d=%s\n", j, opt.cmd[j]);
            }
            fclose(f);
        }
        printf("%s\n", id);
        free(home);
        return 0;
    }

    char tmpl[] = "/tmp/calbox.XXXXXX";
    workdir = mkdtemp(tmpl);
    if (!workdir) die("mkdtemp failed");
    workdir = strdup(tmpl);

    int rc = run_sandbox();

    if (!opt.detach) {
        /* cleanup workdir */
        rm_rf(workdir);
    }

    return rc;
}
