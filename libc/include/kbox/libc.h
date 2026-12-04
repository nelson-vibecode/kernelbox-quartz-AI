/*
 * KBox libc: small, freestanding user-space runtime for kernelbox apps.
 *
 * This is a syscall-backed libc subset, not a POSIX or hosted C library.
 * Syscall results are returned raw (Linux negative errno values on failure).
 */
#ifndef KBOX_LIBC_H
#define KBOX_LIBC_H

#include <stddef.h>
#include <stdarg.h>

#if defined(__aarch64__)
  #define KBOX_SYS_read  63
  #define KBOX_SYS_write 64
  #define KBOX_SYS_exit  93
  static inline long kbox_syscall3(long n, long a, long b, long c) {
      register long x8 __asm__("x8") = n;
      register long x0 __asm__("x0") = a;
      register long x1 __asm__("x1") = b;
      register long x2 __asm__("x2") = c;
      __asm__ volatile("svc 0" : "+r"(x0) : "r"(x8), "r"(x1), "r"(x2) : "memory");
      return x0;
  }
  __asm__(".global _start\n"
          "_start:\n"
          "  mov x0, sp\n"
          "  and sp, x0, #-16\n"
          "  bl _kb_start\n");
#elif defined(__arm__)
  #define KBOX_SYS_read  3
  #define KBOX_SYS_write 4
  #define KBOX_SYS_exit  1
  static inline long kbox_syscall3(long n, long a, long b, long c) {
      register long r7 __asm__("r7") = n;
      register long r0 __asm__("r0") = a;
      register long r1 __asm__("r1") = b;
      register long r2 __asm__("r2") = c;
      __asm__ volatile("svc 0" : "+r"(r0) : "r"(r7), "r"(r1), "r"(r2) : "memory");
      return r0;
  }
  __asm__(".global _start\n"
          "_start:\n"
          "  mov r0, sp\n"
          "  bic sp, sp, #7\n"
          "  bl _kb_start\n");
#elif defined(__x86_64__)
  #define KBOX_SYS_read  0
  #define KBOX_SYS_write 1
  #define KBOX_SYS_exit  60
  static inline long kbox_syscall3(long n, long a, long b, long c) {
      long result;
      __asm__ volatile("syscall" : "=a"(result) : "0"(n), "D"(a), "S"(b), "d"(c)
                       : "rcx", "r11", "memory");
      return result;
  }
  __asm__(".global _start\n"
          "_start:\n"
          "  mov %rsp, %rdi\n"
          "  and $-16, %rsp\n"
          "  call _kb_start\n");
#else
  #error "KBox libc supports AArch64, ARM32, and x86_64"
#endif

/* Raw Linux-style syscall interface. Errors are negative; errno is not set. */
static inline long kbox_sys_read(int fd, void *buffer, size_t count) {
    return kbox_syscall3(KBOX_SYS_read, fd, (long)buffer, (long)count);
}
static inline long kbox_sys_write(int fd, const void *buffer, size_t count) {
    return kbox_syscall3(KBOX_SYS_write, fd, (long)buffer, (long)count);
}
__attribute__((noreturn)) static inline void exit(int status) {
    (void)kbox_syscall3(KBOX_SYS_exit, status, 0, 0);
    for (;;) { }
}

/* Memory and string primitives. */
static inline void *memset(void *dst, int value, size_t count) {
    unsigned char *p = (unsigned char *)dst;
    for (size_t i = 0; i < count; ++i) p[i] = (unsigned char)value;
    return dst;
}
static inline void *memcpy(void *dst, const void *src, size_t count) {
    unsigned char *d = (unsigned char *)dst;
    const unsigned char *s = (const unsigned char *)src;
    for (size_t i = 0; i < count; ++i) d[i] = s[i];
    return dst;
}
static inline void *memmove(void *dst, const void *src, size_t count) {
    unsigned char *d = (unsigned char *)dst;
    const unsigned char *s = (const unsigned char *)src;
    if (d < s) {
        for (size_t i = 0; i < count; ++i) d[i] = s[i];
    } else if (d > s) {
        while (count) { --count; d[count] = s[count]; }
    }
    return dst;
}
static inline int memcmp(const void *left, const void *right, size_t count) {
    const unsigned char *a = (const unsigned char *)left;
    const unsigned char *b = (const unsigned char *)right;
    for (size_t i = 0; i < count; ++i) {
        if (a[i] != b[i]) return a[i] < b[i] ? -1 : 1;
    }
    return 0;
}
static inline size_t strlen(const char *s) {
    size_t n = 0;
    while (s[n]) ++n;
    return n;
}
static inline int strcmp(const char *a, const char *b) {
    while (*a && *a == *b) { ++a; ++b; }
    return (unsigned char)*a < (unsigned char)*b ? -1 :
           (unsigned char)*a > (unsigned char)*b ? 1 : 0;
}
static inline int strncmp(const char *a, const char *b, size_t count) {
    for (size_t i = 0; i < count; ++i) {
        unsigned char ac = (unsigned char)a[i], bc = (unsigned char)b[i];
        if (ac != bc) return ac < bc ? -1 : 1;
        if (!ac) return 0;
    }
    return 0;
}
static inline char *strcpy(char *dst, const char *src) {
    char *result = dst;
    while ((*dst++ = *src++)) { }
    return result;
}
static inline char *strncpy(char *dst, const char *src, size_t count) {
    char *result = dst;
    size_t i = 0;
    while (i < count && src[i]) { dst[i] = src[i]; ++i; }
    while (i < count) dst[i++] = '\0';
    return result;
}
static inline char *strchr(const char *s, int character) {
    char c = (char)character;
    for (;;) {
        if (*s == c) return (char *)s;
        if (!*s) return NULL;
        ++s;
    }
}

/* Small, unbuffered stdio subset. */
static inline int putchar(int character) {
    char c = (char)character;
    return kbox_sys_write(1, &c, 1) == 1 ? (unsigned char)c : -1;
}
static inline int puts(const char *s) {
    long n = kbox_sys_write(1, s, strlen(s));
    if (n < 0) return (int)n;
    return putchar('\n') < 0 ? -1 : 0;
}
static inline int getchar(void) {
    unsigned char c;
    long n = kbox_sys_read(0, &c, 1);
    return n == 1 ? (int)c : (int)n;
}
static inline int kbox_vprintf(const char *format, va_list args) {
    int written = 0;
    while (*format) {
        if (*format != '%') {
            if (putchar((unsigned char)*format++) < 0) return -1;
            ++written;
            continue;
        }
        ++format;
        if (*format == '%') {
            if (putchar('%') < 0) return -1;
            ++written; ++format;
            continue;
        }
        int is_long = 0;
        if (*format == 'l') { is_long = 1; ++format; if (*format == 'l') { is_long = 2; ++format; } }
        else if (*format == 'z') { is_long = 1; ++format; }
        char spec = *format ? *format++ : '\0';
        if (spec == 's') {
            const char *s = va_arg(args, const char *);
            if (!s) s = "(null)";
            while (*s) { if (putchar((unsigned char)*s++) < 0) return -1; ++written; }
        } else if (spec == 'c') {
            if (putchar(va_arg(args, int)) < 0) return -1;
            ++written;
        } else if (spec == 'd' || spec == 'i') {
            long long value = is_long == 2 ? va_arg(args, long long) :
                              is_long == 1 ? va_arg(args, long) : va_arg(args, int);
            unsigned long long magnitude;
            if (value < 0) {
                if (putchar('-') < 0) return -1;
                ++written;
                magnitude = 0ULL - (unsigned long long)value;
            } else magnitude = (unsigned long long)value;
            char digits[24]; int used = 0;
            do { digits[used++] = (char)('0' + magnitude % 10); magnitude /= 10; } while (magnitude);
            while (used) { if (putchar(digits[--used]) < 0) return -1; ++written; }
        } else if (spec == 'u' || spec == 'x' || spec == 'X' || spec == 'p') {
            unsigned long long value;
            unsigned base = (spec == 'x' || spec == 'X' || spec == 'p') ? 16u : 10u;
            if (spec == 'p') value = (unsigned long long)(size_t)va_arg(args, void *);
            else if (is_long == 2) value = va_arg(args, unsigned long long);
            else if (is_long == 1) value = va_arg(args, unsigned long);
            else value = va_arg(args, unsigned int);
            char digits[2 + sizeof(value) * 2]; int used = 0;
            do {
                unsigned digit = (unsigned)(value % base);
                digits[used++] = (char)(digit < 10 ? '0' + digit :
                                    (spec == 'X' ? 'A' : 'a') + digit - 10);
                value /= base;
            } while (value);
            if (spec == 'p') { if (putchar('0') < 0 || putchar('x') < 0) return -1; written += 2; }
            while (used) { if (putchar(digits[--used]) < 0) return -1; ++written; }
        } else {
            /* Unknown conversions are rendered literally instead of consuming arguments. */
            if (putchar('%') < 0) return -1;
            ++written;
            if (spec && putchar(spec) < 0) return -1;
            if (spec) ++written;
        }
    }
    return written;
}
static inline int printf(const char *format, ...) {
    va_list args;
    va_start(args, format);
    int result = kbox_vprintf(format, args);
    va_end(args);
    return result;
}

static inline int atoi(const char *s) {
    int sign = 1, value = 0;
    while (*s == ' ' || *s == '\t' || *s == '\n' || *s == '\r') ++s;
    if (*s == '-' || *s == '+') { if (*s++ == '-') sign = -1; }
    while (*s >= '0' && *s <= '9') value = value * 10 + (*s++ - '0');
    return sign * value;
}

/* Program entry: the kernel/loader supplies the Linux initial stack. */
int main(int argc, char **argv);
__attribute__((used, noreturn)) void _kb_start(long *initial_stack) {
    int argc = (int)initial_stack[0];
    char **argv = (char **)(initial_stack + 1);
    exit(main(argc, argv));
}

#endif /* KBOX_LIBC_H */
