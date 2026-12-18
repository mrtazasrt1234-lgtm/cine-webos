#include "core/sbrand.h"
#include <string.h>
#if defined(__APPLE__)
#include <stdlib.h>
int sb_random(void *buf, size_t n) { arc4random_buf(buf, n); return 1; } /* (never fails; the kernel's source) */
#elif defined(_WIN32)
#include <windows.h>
#include <bcrypt.h>
int sb_random(void *buf, size_t n) { if (BCryptGenRandom(NULL, (PUCHAR)buf, (ULONG)n, BCRYPT_USE_SYSTEM_PREFERRED_RNG) == 0) return 1; memset(buf, 0, n); return 0; }
#else
#include <errno.h>
#include <fcntl.h>
#include <unistd.h>
#include <sys/syscall.h>
int sb_random(void *buf, size_t n) {
  unsigned char *p = buf; size_t got = 0;
#ifdef SYS_getrandom
  while (got < n) { long r = syscall(SYS_getrandom, p + got, n - got, 0); if (r > 0) { got += (size_t)r; continue; } if (r < 0 && errno == EINTR) continue; break; } /* (an old kernel: ENOSYS, then the device) */
#endif
  if (got < n) { int fd = open("/dev/urandom", O_RDONLY | O_CLOEXEC); if (fd >= 0) { while (got < n) { ssize_t r = read(fd, p + got, n - got); if (r > 0) { got += (size_t)r; continue; } if (r < 0 && errno == EINTR) continue; break; } close(fd); } }
  if (got == n) return 1;
  memset(buf, 0, n); return 0; }
#endif
