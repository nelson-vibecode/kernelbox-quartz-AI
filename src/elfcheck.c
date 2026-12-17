// elfcheck.c — diagnostico de ELF32/ELF64 antes do execve. Sem libc.
// Quem carrega PT_LOAD, zera o .bss, monta a pilha (argc/argv/envp/auxv) e trata
// o bit Thumb e o KERNEL (execve). Aqui so conferimos o que faria isso dar errado.
#include <stdint.h>
#include "elfcheck.h"

#if defined(__aarch64__)
  enum { N_openat = 56, N_close = 57, N_lseek = 62, N_pread = 67, N_faccessat = 48,
         N_wait4 = 260, N_exit = 93, N_personality = 92, HOST_EM = 183 };
  static long sc(long n, long a, long b, long c, long d) {
      register long x8 __asm__("x8") = n;
      register long x0 __asm__("x0") = a;
      register long x1 __asm__("x1") = b;
      register long x2 __asm__("x2") = c;
      register long x3 __asm__("x3") = d;
      register long x4 __asm__("x4") = 0;
      __asm__ volatile("svc 0" : "+r"(x0) : "r"(x8), "r"(x1), "r"(x2), "r"(x3), "r"(x4) : "memory");
      return x0;
  }
  static long do_fork(void) { return sc(220, 17 /*SIGCHLD*/, 0, 0, 0); }
#elif defined(__x86_64__)
  enum { N_openat = 257, N_close = 3, N_lseek = 8, N_pread = 17, N_faccessat = 269,
         N_wait4 = 61, N_exit = 60, N_personality = 135, HOST_EM = 62 };
  static long sc(long n, long a, long b, long c, long d) {
      long r;
      register long r10 __asm__("r10") = d;
      __asm__ volatile("syscall" : "=a"(r) : "0"(n), "D"(a), "S"(b), "d"(c), "r"(r10) : "rcx", "r11", "memory");
      return r;
  }
  static long do_fork(void) { return sc(57, 0, 0, 0, 0); }
#else
  #error "arquitetura nao suportada"
#endif

long g_pagesz = 4096;

// ---- relatorio ----
static char* R; static int RCAP, RLEN;
static void s(const char* t) { while (*t && RLEN < RCAP - 1) R[RLEN++] = *t++; R[RLEN] = 0; }
static void num(uint64_t v, unsigned base) {
    char b[24]; int i = 23; b[i] = 0;
    do { b[--i] = "0123456789abcdef"[v % base]; v /= base; } while (v);
    s(&b[i]);
}
static void hex(uint64_t v) { s("0x"); num(v, 16); }

static int g_fd;
static int rd_at(uint64_t off, void* buf, long n) {
    return sc(N_pread, g_fd, (long)buf, n, (long)off) == n;
}
static uint64_t le(const uint8_t* p, int w) {
    uint64_t v = 0; while (w--) v = (v << 8) | p[w]; return v;
}
static void rd_str(uint64_t off, char* d, int cap) {
    long n = sc(N_pread, g_fd, (long)d, cap - 1, (long)off);
    d[n > 0 ? n : 0] = 0;
}

typedef struct { uint32_t type, flags; uint64_t off, vaddr, filesz, memsz, align; } Ph;
static int rd_ph(uint64_t at, int is64, Ph* p) {
    uint8_t b[56];
    if (!rd_at(at, b, is64 ? 56 : 32)) return 0;
    p->type = (uint32_t)le(b, 4);
    if (is64) { p->flags = (uint32_t)le(b+4,4); p->off = le(b+8,8); p->vaddr = le(b+16,8);
                p->filesz = le(b+32,8); p->memsz = le(b+40,8); p->align = le(b+48,8); }
    else      { p->off = le(b+4,4); p->vaddr = le(b+8,4); p->filesz = le(b+16,4);
                p->memsz = le(b+20,4); p->flags = (uint32_t)le(b+24,4); p->align = le(b+28,4); }
    return 1;
}

// O kernel arm64 recusa PER_LINUX32 se a CPU nao roda 32 bits. Testa num filho,
// para nao mexer no nosso processo (nem morrer se o seccomp bloquear).
static int cpu_runs_arm32(void) {
    long pid = do_fork();
    if (pid < 0) return 1;                      // sem como saber: deixa o execve decidir
    if (pid == 0) { sc(N_exit, sc(N_personality, 8 /*PER_LINUX32*/, 0, 0, 0) < 0, 0, 0, 0); }
    int st = 0; sc(N_wait4, pid, (long)&st, 0, 0);
    return st == 0;
}

static int check(void) {
    uint8_t h[64] = {0};
    long n = sc(N_pread, g_fd, (long)h, sizeof h, 0);
    long size = sc(N_lseek, g_fd, 0, 2, 0);
    if (n < 4 || h[0] != 0x7f || h[1] != 'E' || h[2] != 'L' || h[3] != 'F') {
        if (n >= 2 && h[0] == '#' && h[1] == '!') s("nao e ELF: e um script (#!)\n");
        else { s("nao e ELF: magic invalido, primeiros bytes =");
               for (int i = 0; i < 4 && i < n; i++) { s(" "); num(h[i], 16); }
               s(" (arquivo de "); num((uint64_t)(size < 0 ? 0 : size), 10); s(" bytes)\n"); }
        return 1;
    }
    if (n < 52) { s("RECUSADO: cabecalho ELF truncado\n"); return -1; }
    if (h[4] != 1 && h[4] != 2) { s("RECUSADO: classe ELF invalida\n"); return -1; }
    if (h[5] != 1) { s("RECUSADO: ELF big-endian\n"); return -1; }
    int is64 = h[4] == 2;
    if (is64 && n < 64) { s("RECUSADO: cabecalho ELF truncado\n"); return -1; }

    unsigned type = (unsigned)le(h+16, 2), mach = (unsigned)le(h+18, 2);
    uint64_t entry = le(h+24, is64 ? 8 : 4);
    uint64_t phoff = le(h + (is64 ? 32 : 28), is64 ? 8 : 4);
    unsigned phsz = (unsigned)le(h + (is64 ? 54 : 42), 2), phnum = (unsigned)le(h + (is64 ? 56 : 44), 2);

    s("e_machine: ");
    s(mach == 183 ? "ARM64" : mach == 40 ? "ARM32" : mach == 62 ? "x86_64" : mach == 3 ? "x86" : "outra (");
    if (mach != 183 && mach != 40 && mach != 62 && mach != 3) { num(mach, 10); s(")"); }
    s(is64 ? " (ELF64)" : " (ELF32)");
    s("\ne_type: "); s(type == 2 ? "ET_EXEC" : type == 3 ? "ET_DYN (PIE ou .so)" : type == 1 ? "ET_REL" : "outro");
    s("\ne_entry: "); hex(entry);
    if (mach == 40) s((entry & 1) ? " (Thumb)" : " (ARM)");
    s("\n");

    if (type == 1) { s("RECUSADO: e um objeto .o, falta linkar\n"); return -1; }
    if (type != 2 && type != 3) { s("RECUSADO: e_type nao executavel\n"); return -1; }
    if (mach == 40 && HOST_EM == 183 && !is64) {
        if (!cpu_runs_arm32()) { s("RECUSADO: binario ARM32 e esta CPU/kernel so executa ARM64. Recompile para aarch64.\n"); return -1; }
        s("aviso: ARM32, o kernel deste aparelho aceita 32 bits\n");
    } else if (mach != HOST_EM || !is64) {
        s("RECUSADO: arquitetura diferente da deste aparelho\n"); return -1;
    }

    unsigned minsz = is64 ? 56 : 32;
    if (!phnum || phsz < minsz || phoff > (uint64_t)size || (uint64_t)phnum * phsz > (uint64_t)size - phoff) {
        s("RECUSADO: program headers ausentes ou truncados\n"); return -1;
    }

    Ph p; int nload = 0, entry_ok = 0, has_interp = 0;
    uint64_t dyn_off = 0, dyn_sz = 0, pc = mach == 40 ? entry & ~1ull : entry;
    for (unsigned i = 0; i < phnum; i++) {
        if (!rd_ph(phoff + (uint64_t)i * phsz, is64, &p)) { s("RECUSADO: falha ao ler program header\n"); return -1; }
        if (p.type == 1) {
            nload++;
            if (p.off > (uint64_t)size || p.filesz > (uint64_t)size - p.off) { s("RECUSADO: PT_LOAD passa do fim do arquivo (copia/download incompleto)\n"); return -1; }
            if (p.filesz > p.memsz) { s("RECUSADO: PT_LOAD com p_filesz > p_memsz\n"); return -1; }
            if (((p.vaddr - p.off) & (uint64_t)(g_pagesz - 1)) != 0) { s("aviso: PT_LOAD nao alinhado a pagina de "); num((uint64_t)g_pagesz, 10); s(" bytes (o execve pode falhar)\n"); }
            if ((p.flags & 1) && pc >= p.vaddr && pc - p.vaddr < p.filesz) entry_ok = 1;
        } else if (p.type == 2) { dyn_off = p.off; dyn_sz = p.filesz; }
        else if (p.type == 3) {
            char interp[160]; rd_str(p.off, interp, sizeof interp);
            has_interp = 1;
            s("PT_INTERP: "); s(interp); s("\n");
            if (sc(N_faccessat, -100, (long)interp, 0, 0) != 0) { s("RECUSADO: interpretador ausente neste aparelho (binario de glibc/outro sistema?)\n"); return -1; }
        }
    }
    if (!has_interp) s("PT_INTERP: (nenhum, estatico)\n");
    if (!nload) { s("RECUSADO: nenhum PT_LOAD\n"); return -1; }

    // NEEDED
    unsigned dsz = is64 ? 16 : 8; int w = is64 ? 8 : 4;
    uint64_t need[24], strtab = 0, stroff = 0; int nneed = 0;
    for (uint64_t o = 0; o + dsz <= dyn_sz && o < 4096 * dsz; o += dsz) {
        uint8_t d[16];
        if (!rd_at(dyn_off + o, d, dsz)) break;
        uint64_t tag = le(d, w), val = le(d + w, w);
        if (tag == 0) break;
        if (tag == 1 && nneed < 24) need[nneed++] = val;
        if (tag == 5) strtab = val;
    }
    for (unsigned i = 0; strtab && i < phnum; i++)
        if (rd_ph(phoff + (uint64_t)i * phsz, is64, &p) && p.type == 1 && strtab >= p.vaddr && strtab - p.vaddr < p.filesz)
            stroff = p.off + (strtab - p.vaddr);
    s("NEEDED:");
    if (!nneed) s(" (nenhuma)");
    for (int i = 0; stroff && i < nneed; i++) { char nm[128]; rd_str(stroff + need[i], nm, sizeof nm); s(" "); s(nm); }
    s("\n");

    if (!entry) { s("RECUSADO: e_entry=0, isto e uma biblioteca .so e nao um programa (use soinfo/soload)\n"); return -1; }
    if (!entry_ok) { s("RECUSADO: e_entry fora de um PT_LOAD executavel (saltaria para lixo)\n"); return -1; }
    return 0;
}

int elf_check(const char* path, char* rep, int cap) {
    R = rep; RCAP = cap; RLEN = 0; rep[0] = 0;
    long fd = sc(N_openat, -100, (long)path, 0, 0);
    if (fd < 0) {
        s("nao consegui abrir "); s(path);
        s(fd == -2 ? ": nao existe\n" : fd == -13 ? ": sem permissao\n" : ": erro\n");
        return 1;
    }
    g_fd = (int)fd;
    int r = check();
    sc(N_close, fd, 0, 0, 0);
    return r;
}
