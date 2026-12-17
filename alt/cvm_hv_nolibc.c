// cvm_hv.c — hipervisor do kbox SEM libc (so syscalls Linux diretas).
// Compila com: clang -ffreestanding -nostdlib -static, sem sysroot.
// Arquiteturas: aarch64 (alvo) e x86_64 (so para teste no PC).
#include <stdint.h>
#include <stddef.h>
#include "bus.h"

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
  #define NR_mount       40
  #define NR_symlinkat   36
  #define NR_readlinkat  78
  #define NR_umount2     39
  #define NR_getuid      174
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
  #define NR_mount       165
  #define NR_symlinkat   266
  #define NR_readlinkat  267
  #define NR_umount2     166
  #define NR_getuid      102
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
#define AT_REMOVEDIR_ 0x200
#define AT_SYMLINK_NOFOLLOW_ 0x100
#define MS_BIND_ 4096
#define MS_RDONLY_ 1
#define MS_REMOUNT_ 32
#define MS_REC_ 16384
#define MNT_DETACH_ 2

#define EPERM_   1
#define ENOENT_  2
#define EINTR_   4
#define EIO_     5
#define EAGAIN_  11
#define ENOMEM_  12
#define EEXIST_  17
#define EINVAL_  22

#define S_IFMT_  0170000
#define S_IFREG_ 0100000
#define S_IFDIR_ 0040000
#define S_IFLNK_ 0120000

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

static int build_full(const char* path, char* full, size_t cap) {
    if (!path || path[0] != '/' || path_has_dotdot(path)) return -1;
    if (h_streq(path, "/")) return h_cat(full, cap, FAKE_ROOT, NULL);
    return h_cat(full, cap, FAKE_ROOT, path);
}

// ===================== arquivos =====================
static long h_open(const char* path, int flags, int mode) {
    return sc6(NR_openat, AT_FDCWD, (long)path, flags, mode, 0, 0);
}
// Retorna 0 e preenche mode/size; negativo em erro.
static long h_stat_f(const char* path, int flags, uint32_t* mode, uint64_t* size) {
    uint8_t st[256];
    long r = sc6(NR_newfstatat, AT_FDCWD, (long)path, (long)st, flags, 0, 0);
    if (r < 0) return r;
    uint32_t m = 0; uint64_t s = 0;
    memcpy(&m, st + ST_MODE_OFF, 4);
    memcpy(&s, st + ST_SIZE_OFF, 8);
    *mode = m; *size = s;
    return 0;
}
static long h_stat(const char* path, uint32_t* mode, uint64_t* size) {
    return h_stat_f(path, 0, mode, size);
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

// ===================== FHS / montagem =====================
struct mnt_ent { char target[64]; char source[128]; char fstype[16]; const char* how; int real; };
static int g_root_mode;   // 1 = root (mount(2) real), 0 = rootless (symlinks)
static struct mnt_ent g_mnts[32];
static int g_nmnt;

static void copy_trunc(char* d, size_t cap, const char* s) {
    size_t i = 0;
    if (s) while (s[i] && i + 1 < cap) { d[i] = s[i]; i++; }
    d[i] = 0;
}

static void mnt_record(const hvc_mount_req* r, const char* how, int real) {
    if (g_nmnt >= 32) return;
    struct mnt_ent* e = &g_mnts[g_nmnt++];
    copy_trunc(e->target, sizeof(e->target), r->target);
    copy_trunc(e->source, sizeof(e->source), r->source);
    copy_trunc(e->fstype, sizeof(e->fstype), r->fstype);
    e->how = how;
    e->real = real;
}

static long h_dev(const char* path, uint64_t* dev) {
    uint8_t st[256];
    long r = sc6(NR_newfstatat, AT_FDCWD, (long)path, (long)st, 0, 0, 0);
    if (r < 0) return r;
    memcpy(dev, st, 8);   // st_dev fica no offset 0 (aarch64 e x86_64)
    return 0;
}

// Cria o diretorio se faltar e "monta":
//   modo root    -> mount(2) real (bind; ro em /system e /apex). Se o SELinux/kernel
//                   negar, cai para symlink.
//   modo rootless-> symlink para o caminho real do host.
static long do_mount(const hvc_mount_req* r) {
    char full[512];
    const char* how = "failed";
    int real = 0, denied = 0, is_link = 0;
    uint32_t m; uint64_t sz, dt, dr;
    if (!r || !r->target || build_full(r->target, full, sizeof(full)) != 0) return -1;

    sc3(NR_mkdirat, AT_FDCWD, (long)full, 0755);          // cria se faltar
    int has_src = r->source && r->source[0];
    if (!has_src) { how = "dir"; goto done; }

    is_link = (h_stat_f(full, AT_SYMLINK_NOFOLLOW_, &m, &sz) == 0 && (m & S_IFMT_) == S_IFLNK_);
    if (is_link) {
        if (!g_root_mode) {                                // boot anterior rootless
            char cur[256];
            long n = sc6(NR_readlinkat, AT_FDCWD, (long)full, (long)cur, sizeof(cur) - 1, 0, 0);
            if (n >= 0) { cur[n] = 0; how = h_streq(cur, r->source) ? "link" : "kept (other link)"; }
            goto done;
        }
        // agora temos root: troca o symlink antigo por um diretorio para montar de verdade
        sc3(NR_unlinkat, AT_FDCWD, (long)full, 0);
        sc3(NR_mkdirat, AT_FDCWD, (long)full, 0755);
    }

    if (g_root_mode) {
        if (h_dev(full, &dt) == 0 && h_dev(FAKE_ROOT, &dr) == 0 && dt != dr) {
            how = "mounted (already)"; goto done;          // ja e um ponto de montagem
        }
        long mr = sc6(NR_mount, (long)r->source, (long)full, (long)r->fstype,
                      (long)(r->flags & ~(uint64_t)MS_RDONLY_), 0, 0);
        if (mr == 0) {
            real = 1;
            how = "mount(2)";
            if (r->flags & MS_RDONLY_) {
                if (sc6(NR_mount, 0, (long)full, 0, MS_BIND_ | MS_REMOUNT_ | MS_RDONLY_, 0, 0) == 0)
                    how = "mount(2) ro";
                else
                    how = "mount(2) (rw: remount ro failed)";
            }
            goto done;
        }
        denied = 1;                                        // negado: tenta o symlink
    }

    if (h_stat_f(r->source, 0, &m, &sz) != 0) { how = "skipped (no host path)"; goto done; }
    if (sc3(NR_unlinkat, AT_FDCWD, (long)full, AT_REMOVEDIR_) < 0) { how = "kept (dir not empty)"; goto done; }
    if (sc3(NR_symlinkat, (long)r->source, AT_FDCWD, (long)full) < 0) {
        sc3(NR_mkdirat, AT_FDCWD, (long)full, 0755);
        how = "failed"; goto done;
    }
    how = denied ? "link (mount denied)" : "link";
done:
    mnt_record(r, how, real);
    out("[mount] "); out(r->target); out(" <- ");
    out(has_src ? r->source : "-"); out(" (");
    out(r->fstype && r->fstype[0] ? r->fstype : "-"); out("): "); out(how); out("\n");
    return 0;
}

// Desmonta (ordem inversa) tudo o que foi montado de verdade, para nao deixar
// /dev, /system etc. montados dentro do kbox_fs.
static long do_umount_all(void) {
    for (int i = g_nmnt - 1; i >= 0; i--) {
        if (!g_mnts[i].real) continue;
        char full[512];
        if (build_full(g_mnts[i].target, full, sizeof(full)) != 0) continue;
        long r = sc3(NR_umount2, (long)full, MNT_DETACH_, 0);
        out("[umount] "); out(g_mnts[i].target); out(r == 0 ? ": ok\n" : ": failed\n");
        if (r == 0) { g_mnts[i].real = 0; g_mnts[i].how = "unmounted"; }
    }
    return 0;
}

static long do_mounts_list(void) {
    if (!g_nmnt) { out("(no mounts)\n"); return 0; }
    for (int i = 0; i < g_nmnt; i++) {
        out(g_mnts[i].target); out("  <-  ");
        out(g_mnts[i].source[0] ? g_mnts[i].source : "-"); out("  ");
        out(g_mnts[i].fstype[0] ? g_mnts[i].fstype : "-"); out("  ");
        out(g_mnts[i].how); out("\n");
    }
    return 0;
}

static long do_mkdir(const char* path) {
    char full[512];
    if (!path || build_full(path, full, sizeof(full)) != 0) return -1;
    int mode = (h_streq(path, "/tmp") || h_streq(path, "/var/tmp")) ? 0777 : 0755;
    long r = sc3(NR_mkdirat, AT_FDCWD, (long)full, mode);
    if (r == 0) return 1;
    if (r == -EEXIST_) return 0;
    return r;
}

static long do_newfile(const hvc_newfile_req* r) {
    char full[512];
    if (!r || !r->path || build_full(r->path, full, sizeof(full)) != 0) return -1;
    long fd = h_open(full, O_WRONLY_ | O_CREAT_ | O_EXCL_, (int)r->mode);
    if (fd == -EEXIST_) return 0;
    if (fd < 0) return fd;
    const char* p = r->data; uint64_t left = r->len;
    while (left) {
        long n = sc3(NR_write, fd, (long)p, (long)left);
        if (n == -EINTR_) continue;
        if (n <= 0) break;
        p += n; left -= (uint64_t)n;
    }
    sc3(NR_close, fd, 0, 0);
    return 1;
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
            case HVC_MOUNT:      return do_mount((const hvc_mount_req*)req);
            case HVC_UMOUNT:     return do_umount_all();
            case HVC_MOUNTS:     return do_mounts_list();
            case HVC_MKDIR:      return do_mkdir((const char*)req);
            case HVC_NEWFILE:    return do_newfile((const hvc_newfile_req*)req);
            case HVC_LIST_DIR:   return do_list_dir((const char*)req);
            case HVC_READ_FILE:  return do_read_file((const char*)req);
            case HVC_STAT_FILE: {
                hvc_stat_req* r = (hvc_stat_req*)req;
                if (!r || !r->path) return -1;
                return do_stat_file(r->path, &r->out);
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
            case EIPC_SYS_EXEC_CANCEL:
                return 0;
            case EIPC_SYS_EXIT:
                do_umount_all();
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
    out("[CVMpipe] KBox Mini Linux 1.5 Hypervisor (ELF Loader v1.0.0 Stage-1)\n");
    // Modo: auto (uid 0 => root). KBOX_MODE=root|rootless forca; KBOX_NO_MOUNT=1 => rootless.
    {
        const char* mode = h_getenv("KBOX_MODE");
        if (h_getenv("KBOX_NO_MOUNT"))            g_root_mode = 0;
        else if (mode && h_streq(mode, "root"))     g_root_mode = 1;
        else if (mode && h_streq(mode, "rootless")) g_root_mode = 0;
        else                                        g_root_mode = (sc3(NR_getuid, 0, 0, 0) == 0);
        out(g_root_mode ? "[CVMpipe] mode: root (real mount(2), symlink fallback)\n"
                        : "[CVMpipe] mode: rootless (mounts via symlinks to host paths)\n");
    }
    kbox_main();
    do_umount_all();
    sc3(NR_exit_group, 0, 0, 0);
    for (;;) {}
}
