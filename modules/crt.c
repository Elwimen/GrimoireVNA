/* Modified for GrimoireVNA: moved from DipStick modules/crt.c (ae8c9b8); include paths flattened; for GrimoireVNA modules (T100). See CREDITS.md. */
/*
 * The little a module needs from a C library: the compiler may call these for struct copies and
 * zeroing. Nothing else of libc is linked; libgcc supplies 64-bit division.
 * GPL v3 or later, same as NanoVNA-D.
 */
#include <stddef.h>
#define USED __attribute__((used))           // the compiler calls them only after -flto has looked for who does

USED void *memset(void *d, int c, size_t n) {
  unsigned char *p = d;
  while (n--) *p++ = (unsigned char)c;
  return d;
}

USED void *memcpy(void *d, const void *s, size_t n) {
  unsigned char *p = d;
  const unsigned char *q = s;
  while (n--) *p++ = *q++;
  return d;
}

USED size_t strlen(const char *s) {
  size_t n = 0;
  while (s[n]) n++;
  return n;
}
