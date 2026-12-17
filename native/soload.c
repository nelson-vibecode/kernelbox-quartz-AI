// soload - carrega uma biblioteca .so (arm64) com dlopen e, se quiser, chama uma funcao.
// Diferente dos outros apps do Quartz (sem libc), este e um programa Android NORMAL
// (compilado com o clang do NDK), porque precisa do dlopen/linker do Android.
//
// Uso: soload <lib.so>                          so carrega e confirma
//      soload <lib.so> <funcao> [args...]        carrega e chama a funcao
//   args: numeros (decimal ou 0x..) ou s:texto (passa um ponteiro para o texto)
//   A funcao e chamada como long f(long,long,long,long,long,long); mostra o retorno.
//
// O Android nao deixa mapear codigo de /sdcard (noexec), entao a lib e as .so
// que estao ao lado dela sao copiadas para $HOME/kbox_fs/.run/ e apagadas em seguida.
#include <dlfcn.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <dirent.h>
#include <errno.h>
#include <sys/stat.h>

#if defined(__aarch64__)
  #define HOST_EM 183
  #define HOST_NAME "arm64"
#elif defined(__x86_64__)
  #define HOST_EM 62
  #define HOST_NAME "x86_64 (teste no PC)"
#else
  #define HOST_EM 0
  #define HOST_NAME "?"
#endif

#define MAXLIB 64
static char g_dir[600];
static char g_names[MAXLIB][128];
static int  g_n;

static int copy_file(const char* src, const char* dst) {
    int in = open(src, O_RDONLY);
    if (in < 0) return -1;
    int out = open(dst, O_WRONLY | O_CREAT | O_TRUNC, 0700);
    if (out < 0) { close(in); return -1; }
    char buf[65536]; ssize_t n; int rc = 0;
    while ((n = read(in, buf, sizeof buf)) > 0) {
        ssize_t off = 0;
        while (off < n) { ssize_t w = write(out, buf + off, (size_t)(n - off)); if (w <= 0) { rc = -1; goto done; } off += w; }
    }
    if (n < 0) rc = -1;
done:
    fchmod(out, 0700); close(in); close(out);
    return rc;
}

static int is_so_name(const char* n) {
    size_t l = strlen(n);
    if (l >= 3 && !strcmp(n + l - 3, ".so")) return 1;
    return strstr(n, ".so.") != NULL;
}

static void cleanup(void) {
    char p[900];
    for (int i = 0; i < g_n; i++) { snprintf(p, sizeof p, "%s/%s", g_dir, g_names[i]); unlink(p); }
    rmdir(g_dir);
    g_n = 0;
}

static int pick_tmp_base(char* out, size_t cap) {
    const char* t = getenv("SOLOAD_TMP");
    if (t && *t) { snprintf(out, cap, "%s", t); return 0; }
    const char* h = getenv("HOME");
    if (h && *h) { snprintf(out, cap, "%s/kbox_fs/.run", h); return 0; }
    t = getenv("TMPDIR");
    if (t && *t) { snprintf(out, cap, "%s", t); return 0; }
    return -1;
}

int main(int argc, char** argv) {
    if (argc < 2 || !strcmp(argv[1], "-h") || !strcmp(argv[1], "--help")) {
        puts("soload - carrega uma .so " HOST_NAME " e chama funcoes dela");
        puts("uso: soload <lib.so>                      so carrega e confirma");
        puts("     soload <lib.so> <funcao> [args...]   carrega e chama a funcao");
        puts("args: numeros (10 ou 0x1f) ou s:texto (ponteiro para o texto)");
        return argc < 2 ? 1 : 0;
    }
    const char* path = argv[1];

    // confere o arquivo antes de tentar carregar
    unsigned char eh[20];
    int fd = open(path, O_RDONLY);
    if (fd < 0) { printf("soload: nao consegui abrir %s (%s)\n", path, strerror(errno)); return 1; }
    ssize_t rn = read(fd, eh, sizeof eh); close(fd);
    if (rn < 20 || memcmp(eh, "\x7f""ELF", 4) != 0) { printf("soload: nao e um arquivo ELF: %s\n", path); return 1; }
    unsigned em = eh[18] | (eh[19] << 8);
    if (eh[4] == 1) {
        puts("soload: esta lib e de 32 bits (ARM). Este carregador e " HOST_NAME " e nao consegue carregar.");
        puts("        (use o soinfo para ver o conteudo dela sem carregar)");
        return 2;
    }
    if (em != HOST_EM) { printf("soload: arquitetura da lib (%u) diferente do carregador (" HOST_NAME ")\n", em); return 2; }

    // separa pasta e nome
    char srcdir[600]; const char* name = strrchr(path, '/');
    if (name) { size_t dl = (size_t)(name - path); if (!dl) dl = 1; snprintf(srcdir, sizeof srcdir, "%.*s", (int)dl, path); name++; }
    else { snprintf(srcdir, sizeof srcdir, "."); name = path; }

    // pasta temporaria interna (onde o Android deixa mapear codigo)
    char base[500];
    if (pick_tmp_base(base, sizeof base) != 0) { puts("soload: sem pasta interna (defina HOME ou SOLOAD_TMP)"); return 1; }
    mkdir(base, 0700);
    snprintf(g_dir, sizeof g_dir, "%s/soload.%d", base, (int)getpid());
    if (mkdir(g_dir, 0700) != 0 && errno != EEXIST) { printf("soload: nao consegui criar %s (%s)\n", g_dir, strerror(errno)); return 1; }

    char s[900], d[900];
    snprintf(s, sizeof s, "%s", path); snprintf(d, sizeof d, "%s/%s", g_dir, name);
    if (copy_file(s, d) != 0) { printf("soload: nao consegui copiar %s\n", path); rmdir(g_dir); return 1; }
    snprintf(g_names[g_n++], 128, "%s", name);

    // bibliotecas .so ao lado (dependencias): copia tambem
    DIR* dir = opendir(srcdir);
    if (dir) {
        struct dirent* e;
        while ((e = readdir(dir)) && g_n < MAXLIB) {
            if (e->d_name[0] == '.' || strlen(e->d_name) >= 120 || !is_so_name(e->d_name) || !strcmp(e->d_name, name)) continue;
            snprintf(s, sizeof s, "%s/%s", srcdir, e->d_name); snprintf(d, sizeof d, "%s/%s", g_dir, e->d_name);
            struct stat st; if (stat(s, &st) != 0 || !S_ISREG(st.st_mode)) continue;
            if (copy_file(s, d) == 0) snprintf(g_names[g_n++], 128, "%s", e->d_name); else unlink(d);
        }
        closedir(dir);
    }

    // pre-carrega as irmas (em 2 passadas) para o linker achar as dependencias pelo nome
    int loaded[MAXLIB] = {0};
    for (int pass = 0; pass < 2; pass++)
        for (int i = 1; i < g_n; i++) {
            if (loaded[i]) continue;
            snprintf(d, sizeof d, "%s/%s", g_dir, g_names[i]);
            if (dlopen(d, RTLD_NOW | RTLD_GLOBAL)) { loaded[i] = 1; printf("dependencia carregada: %s\n", g_names[i]); }
        }

    snprintf(d, sizeof d, "%s/%s", g_dir, g_names[0]);
    void* h = dlopen(d, RTLD_NOW);
    if (!h) { const char* er = dlerror(); printf("soload: FALHOU ao carregar %s\n  %s\n", name, er ? er : "(sem detalhe)"); cleanup(); return 1; }
    cleanup();   // ja mapeada: pode apagar a copia antes de chamar qualquer coisa
    printf("carregada: %s  (handle=%p)\n", name, h);

    if (argc < 3) return 0;
    const char* fn = argv[2];
    void* sym = dlsym(h, fn);
    if (!sym) { const char* er = dlerror(); printf("soload: funcao '%s' nao encontrada (%s)\n", fn, er ? er : "?"); return 1; }
    printf("funcao %s em %p\n", fn, sym);

    long a[6] = {0, 0, 0, 0, 0, 0}; const char* txt[6] = {0, 0, 0, 0, 0, 0}; int na = 0;
    for (int i = 3; i < argc && na < 6; i++) {
        if (argv[i][0] == 's' && argv[i][1] == ':') { txt[na] = argv[i] + 2; a[na++] = (long)(argv[i] + 2); }
        else a[na++] = (long)strtoll(argv[i], NULL, 0);
    }
    printf("chamando %s(", fn);
    for (int i = 0; i < na; i++) { if (i) printf(", "); if (txt[i]) printf("\"%s\"", txt[i]); else printf("%ld", a[i]); }
    printf(")...\n"); fflush(stdout);
    long (*f)(long, long, long, long, long, long) = (long (*)(long, long, long, long, long, long))sym;
    long r = f(a[0], a[1], a[2], a[3], a[4], a[5]);
    printf("retorno: %ld (0x%lx)\n", r, (unsigned long)r);
    return 0;
}
