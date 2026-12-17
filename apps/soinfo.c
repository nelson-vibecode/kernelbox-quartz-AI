// soinfo — "abre" uma biblioteca .so / executavel ELF (32 ou 64 bits) e mostra
// o que tem dentro: arquitetura, dependencias, funcoes exportadas e importadas.
// NAO executa nada do arquivo, so le.
//
// Uso: soinfo <arquivo.so>             cabecalho, dependencias e funcoes exportadas
//      soinfo <arquivo.so> -i          funcoes que a lib IMPORTA (usa de outras libs)
//      soinfo <arquivo.so> <texto>     so simbolos que contem <texto>  (ex.: TEEC)
#include "ulib.h"

typedef unsigned long long u64;
typedef unsigned int u32;
typedef unsigned short u16;

#define BUFMAX (16u * 1024u * 1024u)
static unsigned char g_buf[BUFMAX];
static u64 g_len;
static int g_is64;

static int inb(u64 off, u64 n) { return off <= g_len && n <= g_len - off; }
static u64 rd(u64 off, int w) {
    u64 v = 0;
    if (!inb(off, (u64)w)) return 0;
    for (int i = w - 1; i >= 0; i--) v = (v << 8) | g_buf[off + (u64)i];
    return v;
}
static const char* cstr(u64 off) {
    if (off >= g_len) return "?";
    return (const char*)&g_buf[off];     // buffer termina em zeros (bss)
}
static int contains(const char* s, const char* sub) {
    if (!*sub) return 1;
    for (; *s; s++) {
        const char *a = s, *b = sub;
        while (*a && *b && *a == *b) { a++; b++; }
        if (!*b) return 1;
    }
    return 0;
}
static void pnum(u64 v) { u_print_int((long)v); }

static const char* machine_name(u32 m) {
    switch (m) {
        case 3:   return "x86 (32 bits)";
        case 8:   return "MIPS";
        case 20:  return "PowerPC";
        case 40:  return "ARM 32 bits (armeabi-v7a)";
        case 62:  return "x86_64";
        case 183: return "AArch64 (arm64-v8a)";
        case 243: return "RISC-V";
        default:  return "desconhecida";
    }
}

// ---- layout ELF32 / ELF64 ----
static u64 e_type, e_machine, e_entry, e_phoff, e_shoff, e_phentsize, e_phnum, e_shentsize, e_shnum;

// vaddr -> offset no arquivo, usando os PT_LOAD
static u64 vaddr2off(u64 v) {
    for (u64 i = 0; i < e_phnum; i++) {
        u64 ph = e_phoff + i * e_phentsize;
        if (!inb(ph, e_phentsize)) break;
        u32 t = (u32)rd(ph, 4);
        if (t != 1) continue;
        u64 off   = g_is64 ? rd(ph + 8, 8)  : rd(ph + 4, 4);
        u64 vaddr = g_is64 ? rd(ph + 16, 8) : rd(ph + 8, 4);
        u64 fsz   = g_is64 ? rd(ph + 32, 8) : rd(ph + 16, 4);
        if (v >= vaddr && v < vaddr + fsz) return off + (v - vaddr);
    }
    return 0;
}

static u64 sym_tab, sym_str, sym_count;

// acha a tabela de simbolos dinamicos (.dynsym): primeiro pelas secoes, senao pelo PT_DYNAMIC
static void find_symbols(u64 dyn_symtab, u64 dyn_strtab, u64 dyn_hash, u64 dyn_gnuhash) {
    sym_tab = sym_str = sym_count = 0;
    int shsz = g_is64 ? 64 : 40;
    if (e_shoff && e_shentsize >= (u64)shsz) {
        for (u64 i = 0; i < e_shnum; i++) {
            u64 sh = e_shoff + i * e_shentsize;
            if (!inb(sh, (u64)shsz)) break;
            if ((u32)rd(sh + 4, 4) != 11) continue;               // SHT_DYNSYM
            u64 off  = g_is64 ? rd(sh + 24, 8) : rd(sh + 16, 4);
            u64 size = g_is64 ? rd(sh + 32, 8) : rd(sh + 20, 4);
            u32 link = (u32)rd(sh + (g_is64 ? 40 : 24), 4);
            u64 esz  = g_is64 ? 24 : 16;
            u64 lsh = e_shoff + (u64)link * e_shentsize;
            if (!inb(lsh, (u64)shsz) || !inb(off, size)) continue;
            sym_tab = off; sym_count = size / esz;
            sym_str = g_is64 ? rd(lsh + 24, 8) : rd(lsh + 16, 4);
            return;
        }
    }
    // sem secoes (strip pesado): usa as tags do PT_DYNAMIC
    if (!dyn_symtab || !dyn_strtab) return;
    sym_tab = vaddr2off(dyn_symtab); sym_str = vaddr2off(dyn_strtab);
    if (dyn_hash) {                                              // DT_HASH: nchain = n. de simbolos
        u64 h = vaddr2off(dyn_hash); sym_count = rd(h + 4, 4);
    } else if (dyn_gnuhash) {                                    // DT_GNU_HASH
        u64 h = vaddr2off(dyn_gnuhash);
        u32 nb = (u32)rd(h, 4), symoff = (u32)rd(h + 4, 4), bloom = (u32)rd(h + 8, 4);
        u64 buckets = h + 16 + (u64)bloom * (g_is64 ? 8 : 4);
        u64 chain = buckets + (u64)nb * 4;
        u32 maxb = 0;
        for (u32 i = 0; i < nb; i++) { u32 b = (u32)rd(buckets + (u64)i * 4, 4); if (b > maxb) maxb = b; }
        if (maxb < symoff) sym_count = symoff;
        else {
            u32 idx = maxb;
            while (inb(chain + (u64)(idx - symoff) * 4, 4) && !(rd(chain + (u64)(idx - symoff) * 4, 4) & 1)) idx++;
            sym_count = (u64)idx + 1;
        }
    }
}

int main(int argc, char** argv) {
    if (argc < 2 || u_streq(argv[1], "-h") || u_streq(argv[1], "--help")) {
        u_print("soinfo - mostra o que ha dentro de uma .so / ELF (nao executa nada)\n");
        u_print("uso: soinfo <arquivo.so>          cabecalho, dependencias e funcoes exportadas\n");
        u_print("     soinfo <arquivo.so> -i       funcoes importadas (que ela usa de outras libs)\n");
        u_print("     soinfo <arquivo.so> <texto>  so simbolos que contem <texto> (ex.: TEEC)\n");
        return argc < 2 ? 1 : 0;
    }
    const char* path = argv[1];
    int want_imports = 0; const char* filter = "";
    for (int i = 2; i < argc; i++) { if (u_streq(argv[i], "-i")) want_imports = 1; else filter = argv[i]; }

    long fd = u_open(path);
    if (fd < 0) { u_print("soinfo: nao consegui abrir: "); u_print(path); u_print("\n"); return 1; }
    g_len = 0;
    for (;;) {
        long n = sys_read((int)fd, g_buf + g_len, (long)(BUFMAX - 1 - g_len));
        if (n <= 0) break;
        g_len += (u64)n;
        if (g_len >= BUFMAX - 1) break;
    }
    u_close(fd);

    if (g_len < 52 || g_buf[0] != 0x7f || g_buf[1] != 'E' || g_buf[2] != 'L' || g_buf[3] != 'F') {
        u_print("soinfo: nao e um arquivo ELF: "); u_print(path); u_print("\n"); return 1;
    }
    g_is64 = g_buf[4] == 2;
    if (g_buf[5] != 1) { u_print("soinfo: ELF big-endian nao suportado\n"); return 1; }

    e_type = rd(16, 2); e_machine = rd(18, 2);
    if (g_is64) { e_entry = rd(24, 8); e_phoff = rd(32, 8); e_shoff = rd(40, 8);
                  e_phentsize = rd(54, 2); e_phnum = rd(56, 2); e_shentsize = rd(58, 2); e_shnum = rd(60, 2); }
    else        { e_entry = rd(24, 4); e_phoff = rd(28, 4); e_shoff = rd(32, 4);
                  e_phentsize = rd(42, 2); e_phnum = rd(44, 2); e_shentsize = rd(46, 2); e_shnum = rd(48, 2); }

    u_print("arquivo:   "); u_print(path); u_print("  ("); pnum(g_len); u_print(" bytes)\n");
    u_print("classe:    "); u_print(g_is64 ? "ELF64 (64 bits)" : "ELF32 (32 bits)"); u_print("\n");
    u_print("arquitetura: "); u_print(machine_name((u32)e_machine)); u_print("\n");
    u_print("tipo:      ");
    u_print(e_type == 3 ? "biblioteca/PIE (ET_DYN)" : e_type == 2 ? "executavel (ET_EXEC)" : e_type == 1 ? "objeto (.o)" : "outro");
    u_print("\nentrada:   "); u_print_hex(e_entry, g_is64 ? 16 : 8);
    u_print(e_entry == 0 ? "  (sem ponto de partida: e uma biblioteca, nao um programa)\n" : "\n");

    // ---- programa headers: INTERP e DYNAMIC ----
    u64 dyn_off = 0, dyn_sz = 0;
    for (u64 i = 0; i < e_phnum; i++) {
        u64 ph = e_phoff + i * e_phentsize;
        if (!inb(ph, e_phentsize)) break;
        u32 t = (u32)rd(ph, 4);
        u64 off = g_is64 ? rd(ph + 8, 8)  : rd(ph + 4, 4);
        u64 fsz = g_is64 ? rd(ph + 32, 8) : rd(ph + 16, 4);
        if (t == 3) { u_print("interpretador: "); u_print(cstr(off)); u_print("\n"); }
        if (t == 2) { dyn_off = off; dyn_sz = fsz; }
    }

    u64 strtab = 0, symtab = 0, hash = 0, gnuhash = 0;
    u64 dynent = g_is64 ? 16 : 8, vw = g_is64 ? 8 : 4;
    for (u64 o = 0; o + dynent <= dyn_sz && inb(dyn_off + o, dynent); o += dynent) {
        u64 tag = rd(dyn_off + o, (int)vw), val = rd(dyn_off + o + vw, (int)vw);
        if (tag == 0) break;
        if (tag == 5) strtab = vaddr2off(val);
        else if (tag == 6) symtab = val;
        else if (tag == 4) hash = val;
        else if (tag == 0x6ffffef5ULL) gnuhash = val;
    }
    u_print("\ndependencias (NEEDED):\n");
    int nneeded = 0;
    for (u64 o = 0; o + dynent <= dyn_sz && inb(dyn_off + o, dynent); o += dynent) {
        u64 tag = rd(dyn_off + o, (int)vw), val = rd(dyn_off + o + vw, (int)vw);
        if (tag == 0) break;
        if (tag == 1)  { u_print("  - "); u_print(cstr(strtab + val)); u_print("\n"); nneeded++; }
        if (tag == 14) { /* SONAME mostrado depois */ }
    }
    if (!nneeded) u_print("  (nenhuma)\n");
    for (u64 o = 0; o + dynent <= dyn_sz && inb(dyn_off + o, dynent); o += dynent) {
        u64 tag = rd(dyn_off + o, (int)vw), val = rd(dyn_off + o + vw, (int)vw);
        if (tag == 0) break;
        if (tag == 14) { u_print("nome interno (SONAME): "); u_print(cstr(strtab + val)); u_print("\n"); }
        if (tag == 29 || tag == 15) { u_print("caminho de busca (RUNPATH): "); u_print(cstr(strtab + val)); u_print("\n"); }
    }

    find_symbols(symtab, strtab, hash, gnuhash);
    if (!sym_tab || !sym_str || !sym_count) {
        u_print("\n(nao achei a tabela de simbolos: o arquivo pode estar muito 'stripado')\n");
        return 0;
    }
    u64 esz = g_is64 ? 24 : 16;
    u64 shown = 0, nexp = 0, nimp = 0;
    u_print(want_imports ? "\nfuncoes IMPORTADAS (a lib usa de outras libs):\n" : "\nfuncoes/dados EXPORTADOS (o que da pra chamar):\n");
    for (u64 i = 1; i < sym_count; i++) {
        u64 sp = sym_tab + i * esz;
        if (!inb(sp, esz)) break;
        u32 name = (u32)rd(sp, 4);
        u32 info = g_is64 ? (u32)rd(sp + 4, 1) : (u32)rd(sp + 12, 1);
        u32 shndx = g_is64 ? (u32)rd(sp + 6, 2) : (u32)rd(sp + 14, 2);
        u64 value = g_is64 ? rd(sp + 8, 8) : rd(sp + 4, 4);
        u64 size  = g_is64 ? rd(sp + 16, 8) : rd(sp + 8, 4);
        const char* nm = cstr(sym_str + name);
        if (!*nm) continue;
        int defined = shndx != 0;
        if (defined) nexp++; else nimp++;
        if (defined == want_imports) continue;
        if (!contains(nm, filter)) continue;
        u32 type = info & 15;
        if (want_imports) { u_print("  "); u_print(nm); u_print("\n"); }
        else {
            u_print("  "); u_print(type == 2 ? "FUNC  " : type == 1 ? "DADO  " : "OUTRO ");
            u_print_hex(value, g_is64 ? 16 : 8);
            if (size) { u_print(" ["); pnum(size); u_print(" B]"); }
            u_print("  "); u_print(nm); u_print("\n");
        }
        shown++;
    }
    u_print("\nmostrados: "); pnum(shown);
    u_print(" | total exportados: "); pnum(nexp);
    u_print(" | total importados: "); pnum(nimp); u_print("\n");
    return 0;
}
