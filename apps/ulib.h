// ulib.h — mini runtime para programas do kbox (sem libc).
// Cada apps/<nome>.c tem o seu proprio main(int argc, char** argv) e vira
// kbox_fs/bin/<nome>. Suporta aarch64, arm (32-bit) e x86_64 (so p/ teste).
#ifndef ULIB_H
#define ULIB_H

typedef unsigned long size_t_;

#if defined(__aarch64__)
  #define SYS_write 64
  #define SYS_exit  93
  #define SYS_read  63
  #define SYS_openat 56
  #define SYS_close  57
  static inline long sys4(long n, long a, long b, long c, long d) {
      register long x8 __asm__("x8") = n;
      register long x0 __asm__("x0") = a;
      register long x1 __asm__("x1") = b;
      register long x2 __asm__("x2") = c;
      register long x3 __asm__("x3") = d;
      __asm__ volatile("svc 0" : "+r"(x0) : "r"(x8), "r"(x1), "r"(x2), "r"(x3) : "memory");
      return x0;
  }
  static inline long sys3(long n, long a, long b, long c) {
      register long x8 __asm__("x8") = n;
      register long x0 __asm__("x0") = a;
      register long x1 __asm__("x1") = b;
      register long x2 __asm__("x2") = c;
      __asm__ volatile("svc 0" : "+r"(x0) : "r"(x8), "r"(x1), "r"(x2) : "memory");
      return x0;
  }
  __asm__(".global _start\n_start:\n  mov x0, sp\n  and sp, x0, #-16\n  bl _kb_start\n");
#elif defined(__arm__)
  #define SYS_write 4
  #define SYS_exit  1
  #define SYS_read  3
  #define SYS_openat 322
  #define SYS_close  6
  static inline long sys4(long n, long a, long b, long c, long d) {
      register long r7 __asm__("r7") = n;
      register long r0 __asm__("r0") = a;
      register long r1 __asm__("r1") = b;
      register long r2 __asm__("r2") = c;
      register long r3 __asm__("r3") = d;
      __asm__ volatile("svc 0" : "+r"(r0) : "r"(r7), "r"(r1), "r"(r2), "r"(r3) : "memory");
      return r0;
  }
  static inline long sys3(long n, long a, long b, long c) {
      register long r7 __asm__("r7") = n;
      register long r0 __asm__("r0") = a;
      register long r1 __asm__("r1") = b;
      register long r2 __asm__("r2") = c;
      __asm__ volatile("svc 0" : "+r"(r0) : "r"(r7), "r"(r1), "r"(r2) : "memory");
      return r0;
  }
  __asm__(".text\n.arm\n.global _start\n.type _start, %function\n_start:\n  mov r0, sp\n  bic sp, sp, #7\n  bl _kb_start\n");
#elif defined(__x86_64__)
  #define SYS_write 1
  #define SYS_exit  60
  #define SYS_read  0
  #define SYS_openat 257
  #define SYS_close  3
  static inline long sys4(long n, long a, long b, long c, long d) {
      long r;
      register long r10 __asm__("r10") = d;
      __asm__ volatile("syscall" : "=a"(r) : "0"(n), "D"(a), "S"(b), "d"(c), "r"(r10)
                       : "rcx", "r11", "memory");
      return r;
  }
  static inline long sys3(long n, long a, long b, long c) {
      long r;
      __asm__ volatile("syscall" : "=a"(r) : "0"(n), "D"(a), "S"(b), "d"(c)
                       : "rcx", "r11", "memory");
      return r;
  }
  __asm__(".global _start\n_start:\n  mov %rsp, %rdi\n  and $-16, %rsp\n  call _kb_start\n");
#else
  #error "arquitetura nao suportada"
#endif

static inline long sys_write(int fd, const void* p, long n) { return sys3(SYS_write, fd, (long)p, n); }
static inline long sys_read (int fd, void* p, long n)       { return sys3(SYS_read,  fd, (long)p, n); }
// abre so para leitura; retorna fd (>=0) ou negativo em erro
static inline long u_open(const char* path) { return sys4(SYS_openat, -100 /*AT_FDCWD*/, (long)path, 0, 0); }
static inline void u_close(long fd)         { sys3(SYS_close, fd, 0, 0); }
__attribute__((noreturn)) static inline void sys_exit (int code) { for (;;) sys3(SYS_exit, code, 0, 0); }

static inline long u_strlen(const char* s) { long n = 0; while (s[n]) n++; return n; }
static inline void u_print(const char* s)  { sys_write(1, s, u_strlen(s)); }
static inline void u_putc(char c)          { sys_write(1, &c, 1); }

static inline void u_print_int(long v) {
    char b[24]; int i = 23; b[i] = 0;
    int neg = v < 0; unsigned long u = neg ? -(unsigned long)v : (unsigned long)v;
    do { b[--i] = (char)('0' + u % 10); u /= 10; } while (u);
    if (neg) b[--i] = '-';
    u_print(&b[i]);
}

static inline void u_print_hex(unsigned long long v, int digits) {
    char b[20]; int n = digits > 16 ? 16 : digits;
    for (int i = 0; i < n; i++) { int nib = (int)((v >> ((n - 1 - i) * 4)) & 0xF); b[i] = (char)(nib < 10 ? '0' + nib : 'a' + nib - 10); }
    b[n] = 0; u_print("0x"); u_print(b);
}

static inline int u_streq(const char* a, const char* b) {
    while (*a && *a == *b) { a++; b++; }
    return *a == *b;
}

// Seu programa define: int main(int argc, char** argv)
int main(int argc, char** argv);

// Entrada em C: o stub em asm acima passa o ponteiro da stack (argc, argv...).
__attribute__((used, noreturn)) void _kb_start(long* sp) {
    int argc = (int)sp[0];
    char** argv = (char**)(sp + 1);
    sys_exit(main(argc, argv));
}

#endif
