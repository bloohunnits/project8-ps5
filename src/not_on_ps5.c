/* System calls the console does not give to apps: the import would be address 0. Each fails cleanly instead. */
#include <errno.h>
#include <sys/types.h>
int no_isatty(int fd) { (void)fd; errno = ENOTTY; return 0; }
int no_mkstemp(char *name) { (void)name; errno = ENOSYS; return -1; }
ssize_t no_readlink(const char *path, char *out, size_t size) { (void)path; (void)out; (void)size; errno = ENOSYS; return -1; }
pid_t no_setsid(void) { errno = ENOSYS; return -1; }
pid_t no_vfork(void) { errno = ENOSYS; return -1; }
pid_t no_fork(void) { errno = ENOSYS; return -1; }
int no_link(const char *a, const char *b) { (void)a; (void)b; errno = ENOSYS; return -1; }
long no_pathconf(const char *path, int name) { (void)path; (void)name; errno = 0; return -1; } /* -1 with errno 0: no limit known */
