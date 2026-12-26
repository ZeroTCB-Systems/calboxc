#ifndef CALBOX_H
#define CALBOX_H

#define CALBOX_VERSION "1.0.0"

#include <stddef.h>

typedef struct {
    char *mem_max;
    char *cpu_max;
    int pids_max;
    char *hostname;
    int no_net;
    int readonly;
    char *drop_uid;
    int userns;
    int keep_caps;
    int allow_new_privs;
    int seccomp;
    int interactive;
    char *rootfs;
    char *image;
    char *log_file;
    int detach;
    int json;
    char *pid_file;
    char *bridge;
    char *bridge_ip;
    char *container_ip;
    char **publish;
    int publish_count;
    char **dns_servers;
    int dns_count;
    char **volumes;
    int volume_count;
    char **cmd;
    int cmd_count;
} options_t;

extern options_t opt;
extern char *workdir;
extern int cg_ver;
extern char *cg_path;
extern char *cg_name;

_Noreturn void die(const char *fmt, ...);
void *xmalloc(size_t n);
void info(const char *fmt, ...);
void warn(const char *fmt, ...);

int run_sandbox(void);
void apply_shim_and_exec(void);

#endif
