// appimage.c — executor de AppImage (tipo 2) para o Quartz. Sem libc, sem FUSE.
// Arquivo independente: para remover, apague este arquivo e ~/kbox_fs/bin/appimage.
//
//   appimage <arquivo.AppImage> [argumentos]    executa
//   appimage --limpar                           apaga sobras de execucoes interrompidas
//
// Como funciona: copia para ~/kbox_fs/.appimage/<pid> (o /sdcard e noexec), pede ao
// proprio AppImage para se extrair (--appimage-extract), roda o AppRun e apaga tudo.
#include "ulib.h"

#if defined(__aarch64__)
  enum { N_execve = 221, N_wait4 = 260, N_chdir = 49, N_mkdirat = 34, N_dup3 = 24,
         N_getpid = 172, N_getcwd = 17, N_faccessat = 48, HOST_EM = 183 };
  static long do_fork(void) { return sys4(220 /*clone*/, 17 /*SIGCHLD*/, 0, 0, 0); }
#elif defined(__x86_64__)
  enum { N_execve = 59, N_wait4 = 61, N_chdir = 80, N_mkdirat = 258, N_dup3 = 292,
         N_getpid = 39, N_getcwd = 79, N_faccessat = 269, HOST_EM = 62 };
  static long do_fork(void) { return sys3(57, 0, 0, 0); }
#else
  #error "o executor de AppImage e so para 64 bits"
#endif

// o compilador pode gerar chamadas a estas mesmo sem libc
void* memset(void* d, int c, unsigned long n) { char* p = d; while (n--) { *p++ = (char)c; __asm__ volatile("" ::: "memory"); } return d; }
void* memcpy(void* d, const void* s, unsigned long n) { char* p = d; const char* q = s; while (n--) { *p++ = *q++; __asm__ volatile("" ::: "memory"); } return d; }

static char** envp;
static char work[512], appdir[560], app[560], apprun[600], orig[600], iobuf[65536];

static void say(const char* a, const char* b) { u_print("[appimage] "); u_print(a); u_print(b); u_putc('\n'); }
static void cat(char* d, int cap, const char* s) {
    int n = (int)u_strlen(d);
    while (*s && n < cap - 1) d[n++] = *s++;
    d[n] = 0;
    if (*s) { say("caminho longo demais", ""); sys_exit(1); }
}
static const char* env_get(const char* name) {
    for (char** e = envp; *e; e++) {
        const char* a = *e; const char* b = name;
        while (*b && *a == *b) { a++; b++; }
        if (!*b && *a == '=') return a + 1;
    }
    return 0;
}
static int exists(const char* p) { return sys4(N_faccessat, -100, (long)p, 0, 0) == 0; }

// roda e espera; devolve o codigo de saida (128+sinal se morreu por sinal)
static int run(const char* prog, char** argv, char** env, const char* dir, int quiet) {
    long pid = do_fork();
    if (pid < 0) { say("fork falhou", ""); return 126; }
    if (pid == 0) {
        if (dir && sys3(N_chdir, (long)dir, 0, 0) < 0) sys_exit(126);
        if (quiet) {                                  // o --appimage-extract lista cada arquivo
            long nul = sys4(SYS_openat, -100, (long)"/dev/null", 1, 0);
            if (nul >= 0) sys3(N_dup3, nul, 1, 0);
        }
        sys3(N_execve, (long)prog, (long)argv, (long)env);
        sys_exit(127);
    }
    int st = 0;
    if (sys4(N_wait4, pid, (long)&st, 0, 0) < 0) return 126;
    return (st & 0x7f) ? 128 + (st & 0x7f) : (st >> 8) & 0xff;
}
static void rm_rf(char* path) {
    const char* rm = exists("/system/bin/rm") ? "/system/bin/rm" : "/bin/rm";
    char* av[] = { (char*)rm, "-rf", path, 0 };
    run(rm, av, envp, 0, 0);
}
static void report(const char* what, int rc) {
    u_print("[appimage] "); u_print(what); u_print(": codigo "); u_print_int(rc);
    if (rc == 132) u_print(" (SIGILL)");
    if (rc == 139) u_print(" (SIGSEGV)");
    if (rc == 159) u_print(" (SIGSYS: o Android bloqueou uma syscall)");
    u_putc('\n');
}

// confere se e um AppImage tipo 2 desta arquitetura e copia para `app`
static int copy_checked(const char* src) {
    long in = u_open(src);
    if (in < 0) { say("nao consegui abrir ", src); return 0; }
    long n = sys_read((int)in, iobuf, sizeof iobuf);
    const unsigned char* h = (const unsigned char*)iobuf;
    const char* why = 0;
    if (n < 64 || h[0] != 0x7f || h[1] != 'E' || h[2] != 'L' || h[3] != 'F') why = "nao e um ELF";
    else if (h[8] != 'A' || h[9] != 'I' || h[10] != 2) why = "nao e um AppImage tipo 2";
    else if (h[4] != 2 || (h[18] | h[19] << 8) != HOST_EM) why = "AppImage de outra arquitetura (preciso de aarch64)";
    if (why) { say(why, ""); u_close(in); return 0; }
    long out = sys4(SYS_openat, -100, (long)app, 1 | 64 | 512, 0755);
    if (out < 0) { say("nao consegui criar a copia", ""); u_close(in); return 0; }
    int ok = 1;
    while (n > 0 && ok) {
        for (long off = 0; off < n; ) {
            long w = sys_write((int)out, iobuf + off, n - off);
            if (w <= 0) { ok = 0; break; }
            off += w;
        }
        if (ok) n = sys_read((int)in, iobuf, sizeof iobuf);
    }
    u_close(in); u_close(out);
    if (!ok || n < 0) { say("falha na copia (sem espaco?)", ""); return 0; }
    return 1;
}

// AppRun costuma ser "#! /bin/sh", que nem todo Android tem: chama o sh direto
static int is_sh_script(const char* p) {
    char b[64]; long fd = u_open(p);
    if (fd < 0) return 0;
    long n = sys_read((int)fd, b, sizeof b); u_close(fd);
    if (n < 4 || b[0] != '#' || b[1] != '!') return 0;
    for (long i = 2; i + 1 < n && b[i] != '\n'; i++)
        if (b[i] == 's' && b[i+1] == 'h' && (i + 2 >= n || b[i+2] == '\n' || b[i+2] == ' ') && (b[i-1] == '/' || b[i-1] == ' ')) return 1;
    return 0;
}

int main(int argc, char** argv) {
    envp = argv + argc + 1;
    const char* home = env_get("HOME");
    if (argc < 2) { u_print("uso: appimage <arquivo.AppImage> [argumentos]\n     appimage --limpar\n"); return 2; }
    if (!home || !*home) { say("HOME nao definido", ""); return 1; }

    cat(work, sizeof work, home); cat(work, sizeof work, "/kbox_fs");
    sys3(N_mkdirat, -100, (long)work, 0755);
    cat(work, sizeof work, "/.appimage");
    if (u_streq(argv[1], "--limpar")) { rm_rf(work); say("sobras apagadas", ""); return 0; }
    sys3(N_mkdirat, -100, (long)work, 0700);
    {
        char num[16]; int i = 15; long pid = sys3(N_getpid, 0, 0, 0);
        num[i] = 0; do { num[--i] = (char)('0' + pid % 10); pid /= 10; } while (pid);
        cat(work, sizeof work, "/"); cat(work, sizeof work, num + i);
    }
    rm_rf(work);                                        // sobra antiga com o mesmo pid
    if (sys3(N_mkdirat, -100, (long)work, 0700) < 0) { say("nao consegui criar ", work); return 1; }
    cat(app, sizeof app, work); cat(app, sizeof app, "/app");
    cat(appdir, sizeof appdir, work); cat(appdir, sizeof appdir, "/squashfs-root");
    cat(apprun, sizeof apprun, appdir); cat(apprun, sizeof apprun, "/AppRun");

    int rc = 1;
    if (copy_checked(argv[1])) {
        say("extraindo...", "");
        char* ex[] = { app, "--appimage-extract", 0 };
        rc = run(app, ex, envp, work, 1);
        if (rc != 0 || !exists(apprun)) {
            report("a extracao falhou", rc);
            if (!rc) rc = 1;
        } else {
            // ambiente: o atual, mais as variaveis que um AppImage espera
            static char e1[600] = "APPDIR=", e2[620] = "APPIMAGE=";
            static char* env[300];
            if (argv[1][0] != '/') { sys3(N_getcwd, (long)orig, sizeof orig, 0); cat(orig, sizeof orig, "/"); }
            cat(orig, sizeof orig, argv[1]);
            cat(e1, sizeof e1, appdir); cat(e2, sizeof e2, orig);
            int ne = 0; env[ne++] = e1; env[ne++] = e2;
            for (char** e = envp; *e && ne < 299; e++) {
                const char* v = *e;
                int skip = v[0]=='A' && v[1]=='P' && v[2]=='P' && (v[3]=='D' || v[3]=='I');
                if (!skip) env[ne++] = *e;
            }
            env[ne] = 0;

            static char* av[132]; int na = 0;
            const char* prog = apprun;
            if (is_sh_script(apprun)) {
                prog = exists("/system/bin/sh") ? "/system/bin/sh" : "/bin/sh";
                av[na++] = (char*)prog;
            }
            av[na++] = apprun;
            for (int i = 2; i < argc && na < 131; i++) av[na++] = argv[i];
            av[na] = 0;
            rc = run(prog, av, env, 0, 0);              // mantem a pasta atual do usuario
            if (rc) report("o programa terminou", rc);
        }
    }
    rm_rf(work);
    return rc;
}
