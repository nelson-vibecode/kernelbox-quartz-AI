// cvm_hv.c — hipervisor do kbox SEM libc (so syscalls Linux diretas).
// Compila com: clang -ffreestanding -nostdlib -static, sem sysroot.
// Arquiteturas: aarch64 (alvo) e x86_64 (so para teste no PC).
#include <stdint.h>
#include <stddef.h>
#include "bus.h"
#include "elfcheck.h"

void kbox_main(void);

// ===================== syscalls =====================
#if defined(__aarch64__)
  #define NR_openat      56
  #define NR_close       57
  #define NR_getdents64  61
  #define NR_lseek       62
  #define NR_read        63
  #define NR_write       64
  #define NR_newfstatat  79
  #define NR_fchmod      52
  #define NR_mkdirat     34
  #define NR_unlinkat    35
  #define NR_faccessat   48
  #define NR_exit_group  94
  #define NR_execve      221
  #define NR_wait4       260
  #define NR_getpid      172
  #define NR_chdir       49
  #define O_DIRECTORY_   040000
  static inline long sc6(long n, long a, long b, long c, long d, long e, long f) {
      register long x8 __asm__("x8") = n;
      register long x0 __asm__("x0") = a;
      register long x1 __asm__("x1") = b;
      register long x2 __asm__("x2") = c;
      register long x3 __asm__("x3") = d;
      register long x4 __asm__("x4") = e;
      register long x5 __asm__("x5") = f;
      __asm__ volatile("svc 0" : "+r"(x0)
                       : "r"(x8), "r"(x1), "r"(x2), "r"(x3), "r"(x4), "r"(x5) : "memory");
      return x0;
  }
  static inline long sys_fork(void) { return sc6(220, 17 /*SIGCHLD*/, 0, 0, 0, 0, 0); }
  #define ST_MODE_OFF 16   /* struct stat (asm-generic): st_mode u32 */
  #define ST_SIZE_OFF 48   /* st_size s64 */
  __asm__(".global _start\n_start:\n  mov x0, sp\n  and sp, x0, #-16\n  bl _hv_start\n");
#elif defined(__x86_64__)
  #define NR_openat      257
  #define NR_close       3
  #define NR_getdents64  217
  #define NR_lseek       8
  #define NR_read        0
  #define NR_write       1
  #define NR_newfstatat  262
  #define NR_fchmod      91
  #define NR_mkdirat     258
  #define NR_unlinkat    263
  #define NR_faccessat   269
  #define NR_exit_group  231
  #define NR_execve      59
  #define NR_wait4       61
  #define NR_getpid      39
  #define NR_chdir       80
  #define O_DIRECTORY_   0200000
  static inline long sc6(long n, long a, long b, long c, long d, long e, long f) {
      long r;
      register long r10 __asm__("r10") = d;
      register long r8  __asm__("r8")  = e;
      register long r9  __asm__("r9")  = f;
      __asm__ volatile("syscall" : "=a"(r)
                       : "0"(n), "D"(a), "S"(b), "d"(c), "r"(r10), "r"(r8), "r"(r9)
                       : "rcx", "r11", "memory");
      return r;
  }
  static inline long sys_fork(void) { return sc6(57, 0, 0, 0, 0, 0, 0); }
  #define ST_MODE_OFF 24
  #define ST_SIZE_OFF 48
  __asm__(".global _start\n_start:\n  mov %rsp, %rdi\n  and $-16, %rsp\n  call _hv_start\n");
#else
  #error "arquitetura nao suportada (use aarch64)"
#endif

#define AT_FDCWD   (-100)
#define O_RDONLY_  0
#define O_WRONLY_  1
#define O_CREAT_   0100
#define O_EXCL_    0200
#define O_TRUNC_   01000
#define AT_REMOVEDIR_ 0x200

#define EPERM_   1
#define ENOENT_  2
#define EINTR_   4
#define EIO_     5
#define EAGAIN_  11
#define ENOMEM_  12
#define EEXIST_  17
#define EINVAL_  22
#define EACCES_  13

#define S_IFMT_  0170000
#define S_IFREG_ 0100000
#define S_IFDIR_ 0040000

static inline long sc3(long n, long a, long b, long c) { return sc6(n, a, b, c, 0, 0, 0); }

// ===================== libc minima =====================
void* memset(void* d, int c, size_t n) {
    unsigned char* p = d; while (n--) { *p++ = (unsigned char)c; __asm__ volatile("" ::: "memory"); } return d;
}
void* memcpy(void* d, const void* s, size_t n) {
    unsigned char* a = d; const unsigned char* b = s;
    while (n--) { *a++ = *b++; __asm__ volatile("" ::: "memory"); } return d;
}
void* memmove(void* d, const void* s, size_t n) {
    unsigned char* a = d; const unsigned char* b = s;
    if (a < b) { while (n--) { *a++ = *b++; __asm__ volatile("" ::: "memory"); } }
    else { a += n; b += n; while (n--) { *--a = *--b; __asm__ volatile("" ::: "memory"); } }
    return d;
}
int memcmp(const void* x, const void* y, size_t n) {
    const unsigned char* a = x; const unsigned char* b = y;
    while (n--) { if (*a != *b) return *a - *b; a++; b++; } return 0;
}

static size_t h_strlen(const char* s) { size_t n = 0; while (s[n]) n++; return n; }
static int h_streq(const char* a, const char* b) { while (*a && *a == *b) { a++; b++; } return *a == *b; }
static int h_strcmp(const char* a, const char* b) { while (*a && *a == *b) { a++; b++; } return (unsigned char)*a - (unsigned char)*b; }
static int h_startswith(const char* s, const char* p) { while (*p) { if (*s++ != *p++) return 0; } return 1; }

// Concatena strings em dst (cap bytes). Retorna 0 ok, -1 se truncar.
static int h_cat(char* dst, size_t cap, const char* a, const char* b) {
    size_t i = 0;
    while (*a) { if (i + 1 >= cap) return -1; dst[i++] = *a++; }
    while (b && *b) { if (i + 1 >= cap) return -1; dst[i++] = *b++; }
    dst[i] = 0; return 0;
}

// ===================== saida =====================
static void out_n(int fd, const char* s, size_t n) {
    while (n) {
        long r = sc3(NR_write, fd, (long)s, (long)n);
        if (r == -EINTR_) continue;
        if (r <= 0) return;
        s += r; n -= (size_t)r;
    }
}
static void out(const char* s) { out_n(1, s, h_strlen(s)); }
static void err(const char* s) { out_n(2, s, h_strlen(s)); }
static void out_int(long v) {
    char b[24]; int i = 23; b[i] = 0;
    int neg = v < 0; unsigned long u = neg ? -(unsigned long)v : (unsigned long)v;
    do { b[--i] = (char)('0' + u % 10); u /= 10; } while (u);
    if (neg) b[--i] = '-';
    out(&b[i]);
}

// ===================== ambiente =====================
static char** g_envp;

char** hv_environ(void) { return g_envp; }

static const char* h_getenv(const char* name) {
    size_t n = h_strlen(name);
    if (!g_envp) return NULL;
    for (char** e = g_envp; *e; e++) {
        if (h_startswith(*e, name) && (*e)[n] == '=') return *e + n + 1;
    }
    return NULL;
}

// ===================== fake root =====================
static char g_root[512];

static const char* fake_root(void) {
    static char dflt[512];
    if (g_root[0]) return g_root;
    if (!dflt[0]) {
        const char* h = h_getenv("HOME");
        h_cat(dflt, sizeof(dflt), h ? h : ".", "/kbox_fs");
    }
    return dflt;
}
#define FAKE_ROOT fake_root()

static const char* const k_mounts[] = {
    "/system", "/dev", "/lib", "/boot", "/apex", "/etc", "/proc", "/sys", NULL
};

static int is_mounted_path(const char* path) {
    for (int i = 0; k_mounts[i]; i++) {
        size_t n = h_strlen(k_mounts[i]);
        if (h_startswith(path, k_mounts[i]) && (path[n] == '/' || path[n] == 0)) return 1;
    }
    return 0;
}

static int path_has_dotdot(const char* p) {
    for (const char* s = p; *s; ) {
        while (*s == '/') s++;
        const char* e = s;
        while (*e && *e != '/') e++;
        if (e - s == 2 && s[0] == '.' && s[1] == '.') return 1;
        s = e;
    }
    return 0;
}

// Caminhos do armazenamento do Android (cartao/emulated/0) sao REAIS: nao ficam
// dentro do kbox_fs. O Android nao deixa executar la, entao o exec copia o
// arquivo para uma pasta interna (veja do_exec_path).
static int path_is_under(const char* p, const char* dir) {
    size_t n = h_strlen(dir);
    return h_startswith(p, dir) && (p[n] == '/' || p[n] == 0);
}
static int is_external_path(const char* p) {
    return path_is_under(p, "/sdcard") || path_is_under(p, "/storage") ||
           path_is_under(p, "/mnt/sdcard") || path_is_under(p, "/mnt/user");
}

static int build_full(const char* path, char* full, size_t cap) {
    if (!path || path[0] != '/' || path_has_dotdot(path)) return -1;
    if (is_external_path(path)) return h_cat(full, cap, path, NULL);
    if (h_streq(path, "/")) return h_cat(full, cap, FAKE_ROOT, NULL);
    if (h_cat(full, cap, FAKE_ROOT, path) != 0) return -1;
    if (is_mounted_path(path) && sc6(NR_faccessat, AT_FDCWD, (long)full, 0, 0, 0, 0) != 0)
        return h_cat(full, cap, path, NULL);
    return 0;
}

// ===================== arquivos =====================
static long h_open(const char* path, int flags, int mode) {
    return sc6(NR_openat, AT_FDCWD, (long)path, flags, mode, 0, 0);
}
// Retorna 0 e preenche mode/size; negativo em erro.
static long h_stat(const char* path, uint32_t* mode, uint64_t* size) {
    uint8_t st[256];
    long r = sc6(NR_newfstatat, AT_FDCWD, (long)path, (long)st, 0, 0, 0);
    if (r < 0) return r;
    uint32_t m = 0; uint64_t s = 0;
    memcpy(&m, st + ST_MODE_OFF, 4);
    memcpy(&s, st + ST_SIZE_OFF, 8);
    *mode = m; *size = s;
    return 0;
}

static long do_stat_file(const char* path, hvc_stat_reply* out_r) {
    char full[512];
    uint32_t m; uint64_t sz;
    if (build_full(path, full, sizeof(full)) != 0) return -1;
    if (h_stat(full, &m, &sz) != 0) {
        if (!is_mounted_path(path) || h_stat(path, &m, &sz) != 0) return -1;
    }
    out_r->size = sz;
    uint32_t t = m & S_IFMT_;
    out_r->mode = (t == S_IFREG_) ? 0 : (t == S_IFDIR_) ? 1 : 2;
    return 0;
}

static long do_read_bytes(const char* path, hvc_read_req* rr) {
    char full[512];
    if (h_streq(path, "/")) return -1;
    if (build_full(path, full, sizeof(full)) != 0) return -1;
    long fd = h_open(full, O_RDONLY_, 0);
    if (fd < 0) return -1;
    if (rr->off && sc3(NR_lseek, fd, (long)rr->off, 0) < 0) { sc3(NR_close, fd, 0, 0); return -1; }
    uint8_t* dst = (uint8_t*)rr->buf;
    uint64_t got = 0;
    while (got < rr->len) {
        long n = sc3(NR_read, fd, (long)(dst + got), (long)(rr->len - got));
        if (n == -EINTR_) continue;
        if (n < 0) { sc3(NR_close, fd, 0, 0); return -1; }
        if (n == 0) break;
        got += (uint64_t)n;
    }
    sc3(NR_close, fd, 0, 0);
    rr->nread = got;
    return 0;
}

// ls: ordenado, sem arquivos ocultos.
#define LS_MAX_ENT 1024
#define LS_NAME_BUF (64 * 1024)
static char  ls_names[LS_NAME_BUF];
static char* ls_ptrs[LS_MAX_ENT];
static uint8_t ls_dbuf[4096];

static long do_list_dir(const char* path) {
    char full[512];
    if (build_full(path, full, sizeof(full)) != 0) goto fail;
    long fd = h_open(full, O_RDONLY_ | O_DIRECTORY_, 0);
    if (fd < 0) goto fail;
    size_t cnt = 0, used = 0;
    for (;;) {
        long n = sc3(NR_getdents64, fd, (long)ls_dbuf, sizeof(ls_dbuf));
        if (n == -EINTR_) continue;
        if (n <= 0) break;
        for (long off = 0; off < n; ) {
            uint16_t reclen; memcpy(&reclen, ls_dbuf + off + 16, 2);
            const char* name = (const char*)(ls_dbuf + off + 19);
            size_t l = h_strlen(name);
            if (name[0] != '.' && cnt < LS_MAX_ENT && used + l + 1 <= LS_NAME_BUF) {
                memcpy(ls_names + used, name, l + 1);
                ls_ptrs[cnt++] = ls_names + used;
                used += l + 1;
            }
            if (reclen == 0) break;
            off += reclen;
        }
    }
    sc3(NR_close, fd, 0, 0);
    for (size_t i = 1; i < cnt; i++) {            // insertion sort
        char* k = ls_ptrs[i]; size_t j = i;
        while (j > 0 && h_strcmp(ls_ptrs[j - 1], k) > 0) { ls_ptrs[j] = ls_ptrs[j - 1]; j--; }
        ls_ptrs[j] = k;
    }
    for (size_t i = 0; i < cnt; i++) { out(ls_ptrs[i]); out("\n"); }
    return 0;
fail:
    out("ls: cannot access '"); out(path ? path : "(null)"); out("'\n");
    return -1;
}

static long do_read_file(const char* path) {
    char full[512];
    if (!path || h_streq(path, "/")) return -1;
    if (build_full(path, full, sizeof(full)) != 0) {
        out("cat: "); out(path); out(": Invalid path\n"); return -1;
    }
    long fd = h_open(full, O_RDONLY_, 0);
    if (fd < 0) { out("cat: "); out(path); out(": No such file\n"); return -1; }
    char buf[512];
    for (;;) {
        long n = sc3(NR_read, fd, (long)buf, sizeof(buf));
        if (n == -EINTR_) continue;
        if (n <= 0) break;
        out_n(1, buf, (size_t)n);
    }
    sc3(NR_close, fd, 0, 0);
    return 0;
}

// ===================== exec =====================
static volatile int process_lock;

static int tmp_dir(char* dst, size_t cap) {
    const char* t = h_getenv("TMPDIR");
    if (t && *t) return h_cat(dst, cap, t, NULL);
    const char* p = h_getenv("PREFIX");
    if (p && *p) {
        char cand[512];
        if (h_cat(cand, sizeof(cand), p, "/tmp") == 0 &&
            sc3(NR_faccessat, AT_FDCWD, (long)cand, 2 /*W_OK*/) == 0)
            return h_cat(dst, cap, cand, NULL);
    }
    const char* tm = "/data/data/com.termux/files/usr/tmp";
    if (sc3(NR_faccessat, AT_FDCWD, (long)tm, 2) == 0) return h_cat(dst, cap, tm, NULL);
    return h_cat(dst, cap, "/tmp", NULL);
}

// ---- executar a partir do armazenamento do Android (emulated/0) ----
// O /sdcard e montado "noexec": execve() falha la. Solucao: copiar o programa
// (e as .so que estao ao lado dele) para $HOME/kbox_fs/.run/<pid>, executar a
// copia com o diretorio atual no original, e apagar tudo quando terminar.
#define SIB_MAX 64
static char g_sib[SIB_MAX][128];
static int  g_nsib;
static char g_rundir[600], g_runbin[760], g_srcdir[512];
static char* g_envv[300];
static char g_ldenv[1500];

static long copy_file(const char* src, const char* dst) {
    static uint8_t cbuf[65536];
    long in = h_open(src, O_RDONLY_, 0);
    if (in < 0) return in;
    long o = h_open(dst, O_WRONLY_ | O_CREAT_ | O_TRUNC_, 0700);
    if (o < 0) { sc3(NR_close, in, 0, 0); return o; }
    long rc = 0;
    for (;;) {
        long n = sc3(NR_read, in, (long)cbuf, sizeof(cbuf));
        if (n == -EINTR_) continue;
        if (n < 0) { rc = n; break; }
        if (n == 0) break;
        long off = 0;
        while (off < n) {
            long w = sc3(NR_write, o, (long)(cbuf + off), (long)(n - off));
            if (w == -EINTR_) continue;
            if (w <= 0) { rc = w ? w : -EIO_; goto done; }
            off += w;
        }
    }
done:
    sc3(NR_fchmod, o, 0700, 0);
    sc3(NR_close, in, 0, 0);
    sc3(NR_close, o, 0, 0);
    return rc;
}

static int name_is_so(const char* n) {      // termina em ".so" ou contem ".so."
    size_t l = h_strlen(n);
    if (l >= 3 && n[l-3] == '.' && n[l-2] == 's' && n[l-1] == 'o') return 1;
    for (size_t i = 0; i + 4 <= l; i++)
        if (n[i] == '.' && n[i+1] == 's' && n[i+2] == 'o' && n[i+3] == '.') return 1;
    return 0;
}

static void ext_cleanup(void) {
    char p[760];
    for (int i = 0; i < g_nsib; i++)
        if (h_cat(p, sizeof(p), g_rundir, "/") == 0 && h_cat(p, sizeof(p), p, g_sib[i]) == 0)
            sc3(NR_unlinkat, AT_FDCWD, (long)p, 0);
    sc3(NR_unlinkat, AT_FDCWD, (long)g_runbin, 0);
    sc3(NR_unlinkat, AT_FDCWD, (long)g_rundir, AT_REMOVEDIR_);
    g_nsib = 0;
}

// Prepara a copia. Retorna 0 em sucesso (g_runbin/g_rundir/g_srcdir prontos).
static int ext_prepare(const char* src) {
    size_t L = h_strlen(src), k = L;
    while (k > 0 && src[k-1] != '/') k--;
    const char* name = src + k;
    if (!*name || h_strlen(name) >= 120) return -1;
    size_t dl = k > 1 ? k - 1 : 1;
    if (dl >= sizeof(g_srcdir)) return -1;
    memcpy(g_srcdir, src, dl); g_srcdir[dl] = 0;

    char runs[600];
    if (h_cat(runs, sizeof(runs), FAKE_ROOT, "/.run") != 0) return -1;
    sc3(NR_mkdirat, AT_FDCWD, (long)runs, 0700);
    char num[24]; int i = 23; num[i] = 0;
    unsigned long u = (unsigned long)sc3(NR_getpid, 0, 0, 0);
    do { num[--i] = (char)('0' + u % 10); u /= 10; } while (u);
    if (h_cat(g_rundir, sizeof(g_rundir), runs, "/") != 0 ||
        h_cat(g_rundir, sizeof(g_rundir), g_rundir, &num[i]) != 0) return -1;
    long r = sc3(NR_mkdirat, AT_FDCWD, (long)g_rundir, 0700);
    if (r < 0 && r != -EEXIST_) { out("[CVMpipe] cannot create "); out(g_rundir); out("\n"); return -1; }

    g_nsib = 0;
    if (h_cat(g_runbin, sizeof(g_runbin), g_rundir, "/") != 0 ||
        h_cat(g_runbin, sizeof(g_runbin), g_runbin, name) != 0) return -1;
    if (copy_file(src, g_runbin) < 0) {
        out("[CVMpipe] cannot copy "); out(src); out(" to the internal dir\n");
        sc3(NR_unlinkat, AT_FDCWD, (long)g_runbin, 0);
        sc3(NR_unlinkat, AT_FDCWD, (long)g_rundir, AT_REMOVEDIR_);
        return -1;
    }

    // bibliotecas .so ao lado do programa (o linker do Android tambem nao
    // consegue mapear .so de uma pasta noexec)
    long fd = h_open(g_srcdir, O_RDONLY_ | O_DIRECTORY_, 0);
    if (fd >= 0) {
        uint8_t db[4096];
        for (;;) {
            long n = sc3(NR_getdents64, fd, (long)db, sizeof(db));
            if (n == -EINTR_) continue;
            if (n <= 0) break;
            for (long off = 0; off < n; ) {
                uint16_t reclen; memcpy(&reclen, db + off + 16, 2);
                uint8_t dtype = db[off + 18];
                const char* nm = (const char*)(db + off + 19);
                if (reclen == 0) break;
                if ((dtype == 8 || dtype == 0) && name_is_so(nm) && !h_streq(nm, name) &&
                    h_strlen(nm) < 120 && g_nsib < SIB_MAX) {
                    char s2[640], d2[760];
                    if (h_cat(s2, sizeof(s2), g_srcdir, "/") == 0 && h_cat(s2, sizeof(s2), s2, nm) == 0 &&
                        h_cat(d2, sizeof(d2), g_rundir, "/") == 0 && h_cat(d2, sizeof(d2), d2, nm) == 0) {
                        if (copy_file(s2, d2) == 0) {
                            memcpy(g_sib[g_nsib], nm, h_strlen(nm) + 1); g_nsib++;
                        } else {
                            sc3(NR_unlinkat, AT_FDCWD, (long)d2, 0);
                        }
                    }
                }
                off += reclen;
            }
        }
        sc3(NR_close, fd, 0, 0);
    }
    return 0;
}

// Ambiente do filho: igual ao nosso, com LD_LIBRARY_PATH apontando para a copia.
static char** ext_env(void) {
    int n = 0;
    const char* old = NULL;
    if (g_envp) {
        for (char** e = g_envp; *e && n < 280; e++) {
            if (h_startswith(*e, "LD_LIBRARY_PATH=")) { old = *e + 16; continue; }
            g_envv[n++] = *e;
        }
    }
    h_cat(g_ldenv, sizeof(g_ldenv), "LD_LIBRARY_PATH=", g_rundir);
    if (old && *old) {
        h_cat(g_ldenv, sizeof(g_ldenv), g_ldenv, ":");
        h_cat(g_ldenv, sizeof(g_ldenv), g_ldenv, old);
    }
    g_envv[n++] = g_ldenv;
    g_envv[n] = NULL;
    return g_envv;
}

static void print_errno(long e) {
    char b[24]; int i = 23; b[i] = 0; unsigned long u = (unsigned long)(-e);
    do { b[--i] = (char)('0' + u % 10); u /= 10; } while (u);
    err("[CVMpipe] execve failed (errno "); err(&b[i]); err(")");
    if (-e == ENOENT_) err(": arquivo, interpretador (PT_INTERP) ou biblioteca .so ausente");
    else if (-e == EACCES_) err(": sem permissao de execucao");
    err("\n");
}

// Executa o arquivo, com argumentos separados por espaco. Arquivos do
// cartao (emulated/0) sao copiados, executados e apagados automaticamente.
static long do_exec_path(const char* path, const char* args) {
    if (process_lock) return -EAGAIN_;
    static char abuf[1024];
    static char* argv[66];
    char full[512];
    if (build_full(path, full, sizeof(full)) != 0) return -EINVAL_;
    int ext = is_external_path(path);
    int ac = 0;
    argv[ac++] = full;
    if (args) {
        if (h_cat(abuf, sizeof(abuf), args, NULL) != 0) { err("exec: argumentos longos demais\n"); return -EINVAL_; }
        char* r = abuf; char* w = abuf;         // tira as aspas no proprio buffer
        for (;;) {
            while (*r == ' ') r++;
            if (!*r) break;
            if (ac >= 65) { err("exec: mais de 64 argumentos\n"); return -EINVAL_; }
            argv[ac++] = w;
            char q = 0;
            while (*r && (q || *r != ' ')) {
                if (!q && (*r == '"' || *r == '\'')) q = *r++;
                else if (*r == q) { q = 0; r++; }
                else *w++ = *r++;
            }
            if (q) { err("exec: aspas sem fechar\n"); return -EINVAL_; }
            if (*r) r++;
            *w++ = 0;
        }
    }
    argv[ac] = NULL;

    const char* target = full;
    char** envp = g_envp;
    if (ext) {
        out("[CVMpipe] copiando para a pasta interna (o Android nao executa no cartao)...\n");
        if (ext_prepare(full) != 0) return -EIO_;
        target = g_runbin;
        argv[0] = g_runbin;
        envp = ext_env();
    } else {
        long fd = h_open(full, O_RDONLY_, 0);      // garante o bit de execucao
        if (fd >= 0) { sc3(NR_fchmod, fd, 0755, 0); sc3(NR_close, fd, 0, 0); }
    }

    process_lock = 1;
    long pid = sys_fork();
    if (pid < 0) { process_lock = 0; if (ext) ext_cleanup(); return pid; }
    if (pid == 0) {
        if (ext) sc3(NR_chdir, (long)g_srcdir, 0, 0);   // dados ao lado do original
        long e = sc3(NR_execve, (long)target, (long)argv, (long)envp);
        print_errno(e);
        sc3(NR_exit_group, 127, 0, 0);
        for (;;) {}
    }
    int status = 0; long w;
    while ((w = sc6(NR_wait4, pid, (long)&status, 0, 0, 0, 0)) == -EINTR_) {}
    process_lock = 0;
    if (ext) ext_cleanup();
    if (w < 0)                       out("[CVMpipe] wait failed\n");
    else if ((status & 0x7f) == 0) { out("[CVMpipe] exited with status "); out_int((status >> 8) & 0xff); out("\n"); }
    else {
        out("[CVMpipe] killed by signal "); out_int(status & 0x7f); out("\n");
        if ((status & 0x7f) == 4)
            out("[CVMpipe] SIGILL: os cabecalhos passaram, a instrucao invalida esta no CODIGO do programa\n"
                "          (CPU sem a extensao usada, _start sem exit, ou entrada ARM/Thumb errada)\n");
    }
    return 0;
}
static long do_exec_blob(const void* blob, uint64_t len) {
    if (process_lock) return -EAGAIN_;
    if (!blob || len == 0) return -EINVAL_;

    char dir[512], tmp[600];
    if (tmp_dir(dir, sizeof(dir)) != 0) return -EINVAL_;

    // nome unico: <dir>/kbox_exec_<pid>_<n>, criado com O_EXCL
    long fd = -1;
    long pid_self = sc3(NR_getpid, 0, 0, 0);
    for (int attempt = 0; attempt < 100; attempt++) {
        char num[24]; int i = 23; num[i] = 0;
        unsigned long u = (unsigned long)pid_self * 1000UL + (unsigned long)attempt;
        do { num[--i] = (char)('0' + u % 10); u /= 10; } while (u);
        char name[64];
        h_cat(name, sizeof(name), "/kbox_exec_", &num[i]);
        if (h_cat(tmp, sizeof(tmp), dir, name) != 0) return -EINVAL_;
        fd = h_open(tmp, O_WRONLY_ | O_CREAT_ | O_EXCL_, 0700);
        if (fd >= 0 || fd != -EEXIST_) break;
    }
    if (fd < 0) return fd;

    const uint8_t* p = (const uint8_t*)blob;
    uint64_t left = len;
    while (left) {
        long n = sc3(NR_write, fd, (long)p, (long)left);
        if (n == -EINTR_) continue;
        if (n < 0) { sc3(NR_close, fd, 0, 0); sc3(NR_unlinkat, AT_FDCWD, (long)tmp, 0); return n; }
        p += n; left -= (uint64_t)n;
    }
    long fr = sc3(NR_fchmod, fd, 0700, 0);
    sc3(NR_close, fd, 0, 0);   // fechar antes do execve (ETXTBSY)
    if (fr < 0) { sc3(NR_unlinkat, AT_FDCWD, (long)tmp, 0); return fr; }

    process_lock = 1;
    long pid = sys_fork();
    if (pid < 0) {
        sc3(NR_unlinkat, AT_FDCWD, (long)tmp, 0);
        process_lock = 0;
        return pid;
    }
    if (pid == 0) {
        char* argv[] = { tmp, NULL };
        long e = sc3(NR_execve, (long)tmp, (long)argv, (long)g_envp);
        err("[CVMpipe] execve failed (errno "); 
        { char b[24]; int i = 23; b[i] = 0; unsigned long u = (unsigned long)(-e);
          do { b[--i] = (char)('0' + u % 10); u /= 10; } while (u); err(&b[i]); }
        err(")\n");
        sc3(NR_exit_group, 127, 0, 0);
        for (;;) {}
    }

    int status = 0;
    long w;
    while ((w = sc6(NR_wait4, pid, (long)&status, 0, 0, 0, 0)) == -EINTR_) {}
    sc3(NR_unlinkat, AT_FDCWD, (long)tmp, 0);
    process_lock = 0;

    if (w < 0)                         out("[CVMpipe] wait failed\n");
    else if ((status & 0x7f) == 0)   { out("[CVMpipe] exited with status "); out_int((status >> 8) & 0xff); out("\n"); }
    else                             { out("[CVMpipe] killed by signal "); out_int(status & 0x7f); out("\n"); }
    return 0;
}

// ===================== barramento =====================
long cvm_trap_bus(int mode, uint64_t num, void* req) {
    if (mode == 0) { // SVCIN (Kernel -> Hypervisor)
        switch (num) {
            case EIPC_SYS_WRITE: {
                const eipc_write_req* r = (const eipc_write_req*)req;
                if (!r || !r->ptr) return -1;
                return sc3(NR_write, 1, (long)r->ptr, (long)r->len);
            }
            case HVC_CHROOT: {
                const char* path = (const char*)req;
                g_root[0] = 0;
                if (path && path[0] == '/' && !path_has_dotdot(path) &&
                    h_strlen(path) < sizeof(g_root)) {
                    long r = sc3(NR_mkdirat, AT_FDCWD, (long)path, 0755);
                    if (r == 0 || r == -EEXIST_) {
                        uint32_t m; uint64_t sz;
                        if (h_stat(path, &m, &sz) == 0 && (m & S_IFMT_) == S_IFDIR_)
                            h_cat(g_root, sizeof(g_root), path, NULL);
                    }
                }
                if (!g_root[0]) sc3(NR_mkdirat, AT_FDCWD, (long)FAKE_ROOT, 0755);
                out("[CVMpipe] Fake chroot initialized at "); out(FAKE_ROOT); out("\n");
                return 0;
            }
            case HVC_MOUNT: {
                const char* path = (const char*)req;
                out("[CVMpipe] Mounted "); out(path); out("\n");
                return 0;
            }
            case HVC_LIST_DIR:   return do_list_dir((const char*)req);
            case HVC_READ_FILE:  return do_read_file((const char*)req);
            case HVC_STAT_FILE: {
                hvc_stat_req* r = (hvc_stat_req*)req;
                if (!r || !r->path) return -1;
                return do_stat_file(r->path, &r->out);
            }
            case HVC_ELF_CHECK: {
                static char rep[1600];
                char full[512];
                if (!req || build_full((const char*)req, full, sizeof(full)) != 0) { out("ld: caminho invalido (\"..\" nao e aceito)\n"); return -1; }
                int r = elf_check(full, rep, sizeof(rep));
                out(rep);
                return r == 0 ? 0 : -1;
            }
            case HVC_STAT_REAL: {
                hvc_stat_req* r = (hvc_stat_req*)req;
                if (!r || !r->path || r->path[0] != '/') return -1;
                uint32_t m; uint64_t sz;
                if (h_stat(r->path, &m, &sz) != 0) return -1;
                r->out.size = sz;
                uint32_t t = m & S_IFMT_;
                r->out.mode = (t == S_IFREG_) ? 0 : (t == S_IFDIR_) ? 1 : 2;
                return 0;
            }
            case HVC_READ_BYTES: {
                hvc_read_bytes_req* r = (hvc_read_bytes_req*)req;
                if (!r || !r->path) return -1;
                return do_read_bytes(r->path, &r->rr);
            }
            case EIPC_SYS_EXEC_BLOB: {
                const eipc_write_req* r = (const eipc_write_req*)req;
                if (!r || !r->ptr) return -1;
                return do_exec_blob(r->ptr, r->len);
            }
            case EIPC_SYS_EXEC_PATH: {
                const eipc_exec_req* r = (const eipc_exec_req*)req;
                if (!r || !r->path) return -1;
                return do_exec_path(r->path, r->args);
            }
            case EIPC_SYS_EXEC_CANCEL:
                return 0;
            case EIPC_SYS_EXIT:
                sc3(NR_exit_group, 0, 0, 0);
                for (;;) {}
            default:
                return -1;
        }
    } else if (mode == 1) { // SVCOUT (Hypervisor -> Kernel)
        char* buf = (char*)req;
        long r;
        while ((r = sc3(NR_read, 0, (long)buf, 1)) == -EINTR_) {}
        return r;
    }
    return -1;
}

// ===================== entrada =====================
__attribute__((used, noreturn)) void _hv_start(long* sp) {
    long argc = sp[0];
    g_envp = (char**)(sp + 1 + argc + 1);
    long* aux = (long*)g_envp;
    while (*aux) aux++;
    for (aux++; aux[0]; aux += 2)
        if (aux[0] == 6 /*AT_PAGESZ*/) g_pagesz = aux[1];
    out("[CVMpipe] Quartz 1.4 Hypervisor (ELF Loader v1.0.0 Stage-1)\n");
    kbox_main();
    sc3(NR_exit_group, 0, 0, 0);
    for (;;) {}
}
