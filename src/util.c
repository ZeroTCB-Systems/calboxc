#include "calbox.h"
#include <stdio.h>
#include <stdlib.h>
#include <stdarg.h>

options_t opt;
char *workdir = NULL;
int cg_ver = 0;
char *cg_path = NULL;
char *cg_name = NULL;

_Noreturn void die(const char *fmt, ...) {
    va_list ap;
    fprintf(stderr, "calbox: error: ");
    va_start(ap, fmt);
    vfprintf(stderr, fmt, ap);
    va_end(ap);
    fprintf(stderr, "\n");
    exit(1);
}

void info(const char *fmt, ...) {
    va_list ap;
    fprintf(stderr, "calbox: ");
    va_start(ap, fmt);
    vfprintf(stderr, fmt, ap);
    va_end(ap);
    fprintf(stderr, "\n");
}

void warn(const char *fmt, ...) {
    va_list ap;
    fprintf(stderr, "calbox: warn: ");
    va_start(ap, fmt);
    vfprintf(stderr, fmt, ap);
    va_end(ap);
    fprintf(stderr, "\n");
}

void *xmalloc(size_t n) {
    void *p = malloc(n);
    if (!p) die("out of memory");
    return p;
}
