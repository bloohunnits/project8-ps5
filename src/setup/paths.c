/* The console refuses realpath and getcwd to apps. A path here has no links in it, so tidying its text is enough. GPL-3.0-or-later. */
#include <errno.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
char *no_getcwd(char *out, size_t size) {
    if (!out) { size = size ? size : 1024; out = malloc(size); if (!out) return NULL; }
    if (size < 6) { errno = ERANGE; return NULL; }
    memcpy(out, "/app0", 6); return out;
}
char *no_realpath(const char *path, char *out) {
    char full[2048], made[2048]; size_t n = 0; struct stat s;
    if (!path || !*path) { errno = ENOENT; return NULL; }
    if (strlen(path) > 1000) { errno = ENAMETOOLONG; return NULL; }
    if (*path == '/') strcpy(full, path); else { strcpy(full, "/app0/"); strcat(full, path); }
    if (stat(full, &s)) return NULL;
    for (char *save, *p = strtok_r(full, "/", &save); p; p = strtok_r(NULL, "/", &save)) {
        if (!strcmp(p, ".")) continue;
        if (!strcmp(p, "..")) { while (n && made[--n] != '/') {} continue; }
        made[n++] = '/'; memcpy(made + n, p, strlen(p)); n += strlen(p);
    }
    if (!n) made[n++] = '/';
    made[n++] = 0;
    if (!out && !(out = malloc(1024))) return NULL;
    if (n > 1024) { errno = ENAMETOOLONG; return NULL; }
    memcpy(out, made, n); return out;
}
