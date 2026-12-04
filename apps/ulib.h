// Compatibility header for existing KBox applications.
// New applications can include <kbox/libc.h> and use standard subset names.
#ifndef ULIB_H
#define ULIB_H
#include "../libc/include/kbox/libc.h"

static inline long u_strlen(const char *s) { return (long)strlen(s); }
static inline void u_print(const char *s) { (void)kbox_sys_write(1, s, strlen(s)); }
static inline void u_putc(char c) { (void)kbox_sys_write(1, &c, 1); }
static inline void u_print_int(long value) { (void)printf("%ld", value); }
static inline int u_streq(const char *a, const char *b) { return strcmp(a, b) == 0; }

#endif /* ULIB_H */
