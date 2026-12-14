// Minimal newlib stubs. There is no console or file system; logging goes through log.c.
// Defining these keeps the linker from pulling in libnosys's warning stubs.

#include <errno.h>
#include <sys/stat.h>

int _close(int fd)                       { (void) fd; errno = EBADF; return -1; }
int _lseek(int fd, int off, int whence)  { (void) fd; (void) off; (void) whence; errno = ESPIPE; return -1; }
int _read(int fd, char* buf, int len)    { (void) fd; (void) buf; (void) len; errno = EBADF; return -1; }
int _write(int fd, const char* buf, int len) { (void) fd; (void) buf; (void) len; errno = EBADF; return -1; }
