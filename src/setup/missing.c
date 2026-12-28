/* Functions that LLVM names and neither the PS5 nor ps5-kit gives an app. None of them matters to compiling.
   dread-ps5 (GPL-3.0) found which ones. SPDX-License-Identifier: GPL-3.0-or-later */
#include <errno.h>
#include <stdint.h>
#include <unistd.h>

int scePthreadGetaffinity(void *thread, uint64_t *mask);
void *scePthreadSelf(void);

void *sbrk(intptr_t more) { /* only counts memory for statistics */
    (void)more;
    errno = ENOMEM;
    return (void *)-1;
}

/* Not ps5-kit's ps5_sysconf: that one asks the system's sysconf for all but the number of cores, and an app doesn't get it. With
   both under this name it called itself without end, which stopped Python as it started (it asks for _SC_CLK_TCK). */
long sysconf(int name) {
    uint64_t cores = 0;
    switch (name) {
    case _SC_PAGESIZE: return 0x4000;
    case _SC_CLK_TCK: return 128;
    case _SC_OPEN_MAX: return 256;
    case _SC_NPROCESSORS_CONF:
    case _SC_NPROCESSORS_ONLN: return scePthreadGetaffinity(scePthreadSelf(), &cores) || !cores ? 1 : __builtin_popcountll(cores);
    }
    errno = EINVAL;
    return -1;
}
/* Added for Project 8's test: LLVM names these and our SDK has none. */
char *no_strsignal(int number) { (void)number; return (char *)"signal"; }
int no_getpwnam_r(const char *name, void *entry, char *buffer, unsigned long size, void **result) { (void)name; (void)entry; (void)buffer; (void)size; *result = 0; return 0; }
int no_statfs(const char *path, void *out) { (void)path; (void)out; errno = ENOSYS; return -1; }
int no_symlink(const char *a, const char *b) { (void)a; (void)b; errno = ENOSYS; return -1; }
int no_wait4(int id, int *status, int options, void *usage) { (void)id; (void)status; (void)options; (void)usage; errno = ECHILD; return -1; }
