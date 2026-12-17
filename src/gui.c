// gui.c - Quartz Desktop (Quartz Interface 1.5)
//
// Interface grafica estilo "desktop" para o Quartz OS: area de trabalho com
// icones, barra de tarefas, Menu Quartz, janelas (mover, redimensionar,
// minimizar, maximizar, fechar) e aplicativos: Terminal, Arquivos, Bloco de
// Notas, Calculadora e Configuracoes (Quartz Interface).
//
// Fala o protocolo X11 direto por TCP, sem libc/libX11 (como a GUI anterior,
// preservada em legacy/gui_classic.c). Desenha tudo num pixmap e copia para a
// janela (sem flicker). Imediato: cada botao se registra ao ser desenhado.
//
// Atalhos: Super = Menu Quartz | Ctrl+Alt+T = terminal | Alt+F4 = fechar
//          Alt+Tab = alternar janela | Esc = fechar menus
#include "elfcheck.h"
#include "bus.h"

char** hv_environ(void);

typedef uint8_t u8; typedef uint16_t u16; typedef uint32_t u32; typedef uint64_t u64;

#define QZ_VERSION "1.5"

// ===================== syscalls =====================
#if defined(__aarch64__)
enum { N_READ=63, N_WRITE=64, N_CLOSE=57, N_SOCKET=198, N_CONNECT=203, N_PIPE2=59, N_DUP3=24,
       N_EXECVE=221, N_WAIT4=260, N_CHDIR=49, N_GETCWD=17, N_EXIT=94, N_OPENAT=56,
       N_GETDENTS=61, N_FSTATAT=79, N_MKDIRAT=34, N_UNLINKAT=35, N_CLOCK=113,
       N_UNAME=160, N_SYSINFO=179, N_POLL=73, N_RENAMEAT=38 };
#define O_DIR_ 040000
#define ST_MODE_OFF 16
static long sc6(long n, long a, long b, long c, long d, long e, long f) {
    register long x8 __asm__("x8") = n;
    register long x0 __asm__("x0") = a;
    register long x1 __asm__("x1") = b;
    register long x2 __asm__("x2") = c;
    register long x3 __asm__("x3") = d;
    register long x4 __asm__("x4") = e;
    register long x5 __asm__("x5") = f;
    __asm__ volatile("svc 0" : "+r"(x0) : "r"(x8), "r"(x1), "r"(x2), "r"(x3), "r"(x4), "r"(x5) : "memory");
    return x0;
}
static long do_fork(void) { return sc6(220, 17, 0, 0, 0, 0, 0); }
#else
enum { N_READ=0, N_WRITE=1, N_CLOSE=3, N_SOCKET=41, N_CONNECT=42, N_PIPE2=293, N_DUP3=292,
       N_EXECVE=59, N_WAIT4=61, N_CHDIR=80, N_GETCWD=79, N_EXIT=231, N_OPENAT=257,
       N_GETDENTS=217, N_FSTATAT=262, N_MKDIRAT=258, N_UNLINKAT=263, N_CLOCK=228,
       N_UNAME=63, N_SYSINFO=99, N_POLL=7, N_RENAMEAT=264 };
#define O_DIR_ 0200000
#define ST_MODE_OFF 24
static long sc6(long n, long a, long b, long c, long d, long e, long f) {
    long r;
    register long r10 __asm__("r10") = d;
    register long r8  __asm__("r8")  = e;
    register long r9  __asm__("r9")  = f;
    __asm__ volatile("syscall" : "=a"(r) : "0"(n), "D"(a), "S"(b), "d"(c), "r"(r10), "r"(r8), "r"(r9) : "rcx", "r11", "memory");
    return r;
}
static long do_fork(void) { return sc6(57, 0, 0, 0, 0, 0, 0); }
#endif
static long sc(long n, long a, long b, long c, long d) { return sc6(n, a, b, c, d, 0, 0); }

#define AT_FDCWD_ (-100)

// espera dados no fd: 1 = ha dados, 0 = timeout, -1 = erro/fechou
static long poll_fd(long fd, int ms) {
    struct { int fd; short ev, rev; } p = { (int)fd, 1, 0 };
    long r;
#if defined(__aarch64__)
    long ts[2] = { ms / 1000, (long)(ms % 1000) * 1000000L };
    r = sc6(N_POLL, (long)&p, 1, ms < 0 ? 0 : (long)ts, 0, 0, 0);
#else
    r = sc6(N_POLL, (long)&p, 1, ms, 0, 0, 0);
#endif
    if (r == -4) return 0;
    if (r <= 0) return r;
    return (p.rev & 1) ? 1 : -1;
}

// fonte 5x7 (ASCII 32..126), uma coluna por byte
static const u8 font[] =
"\x00\x00\x00\x00\x00\x00\x00\x5F\x00\x00\x00\x07\x00\x07\x00\x14\x7F\x14\x7F\x14\x24\x2A\x7F\x2A\x12\x23\x13\x08\x64\x62\x36\x49\x56\x20\x50\x00\x08\x07\x03\x00"
"\x00\x1C\x22\x41\x00\x00\x41\x22\x1C\x00\x2A\x1C\x7F\x1C\x2A\x08\x08\x3E\x08\x08\x00\x80\x70\x30\x00\x08\x08\x08\x08\x08\x00\x00\x60\x60\x00\x20\x10\x08\x04\x02"
"\x3E\x51\x49\x45\x3E\x00\x42\x7F\x40\x00\x72\x49\x49\x49\x46\x21\x41\x49\x4D\x33\x18\x14\x12\x7F\x10\x27\x45\x45\x45\x39\x3C\x4A\x49\x49\x31\x41\x21\x11\x09\x07"
"\x36\x49\x49\x49\x36\x46\x49\x49\x29\x1E\x00\x00\x14\x00\x00\x00\x40\x34\x00\x00\x00\x08\x14\x22\x41\x14\x14\x14\x14\x14\x00\x41\x22\x14\x08\x02\x01\x59\x09\x06"
"\x3E\x41\x5D\x59\x4E\x7C\x12\x11\x12\x7C\x7F\x49\x49\x49\x36\x3E\x41\x41\x41\x22\x7F\x41\x41\x41\x3E\x7F\x49\x49\x49\x41\x7F\x09\x09\x09\x01\x3E\x41\x41\x51\x73"
"\x7F\x08\x08\x08\x7F\x00\x41\x7F\x41\x00\x20\x40\x41\x3F\x01\x7F\x08\x14\x22\x41\x7F\x40\x40\x40\x40\x7F\x02\x1C\x02\x7F\x7F\x04\x08\x10\x7F\x3E\x41\x41\x41\x3E"
"\x7F\x09\x09\x09\x06\x3E\x41\x51\x21\x5E\x7F\x09\x19\x29\x46\x26\x49\x49\x49\x32\x03\x01\x7F\x01\x03\x3F\x40\x40\x40\x3F\x1F\x20\x40\x20\x1F\x3F\x40\x38\x40\x3F"
"\x63\x14\x08\x14\x63\x03\x04\x78\x04\x03\x61\x59\x49\x4D\x43\x00\x7F\x41\x41\x41\x02\x04\x08\x10\x20\x00\x41\x41\x41\x7F\x04\x02\x01\x02\x04\x40\x40\x40\x40\x40"
"\x00\x03\x07\x08\x00\x20\x54\x54\x78\x40\x7F\x28\x44\x44\x38\x38\x44\x44\x44\x28\x38\x44\x44\x28\x7F\x38\x54\x54\x54\x18\x00\x08\x7E\x09\x02\x18\xA4\xA4\x9C\x78"
"\x7F\x08\x04\x04\x78\x00\x44\x7D\x40\x00\x20\x40\x40\x3D\x00\x7F\x10\x28\x44\x00\x00\x41\x7F\x40\x00\x7C\x04\x78\x04\x78\x7C\x08\x04\x04\x78\x38\x44\x44\x44\x38"
"\xFC\x18\x24\x24\x18\x18\x24\x24\x18\xFC\x7C\x08\x04\x04\x08\x48\x54\x54\x54\x24\x04\x04\x3F\x44\x24\x3C\x40\x40\x20\x7C\x1C\x20\x40\x20\x1C\x3C\x40\x30\x40\x3C"
"\x44\x28\x10\x28\x44\x4C\x90\x90\x90\x7C\x44\x64\x54\x4C\x44\x00\x08\x36\x41\x00\x00\x00\x77\x00\x00\x00\x41\x36\x08\x00\x02\x01\x02\x04\x02";


// ===================== strings / utf-8 =====================
static int slen(const char* s) { int n = 0; while (s[n]) n++; return n; }
static int seq(const char* a, const char* b) { while (*a && *a == *b) { a++; b++; } return *a == *b; }
static void scpy(char* d, const char* s, int cap) { int i = 0; while (s[i] && i < cap - 1) { d[i] = s[i]; i++; } d[i] = 0; }
static void scat(char* d, const char* s, int cap) { int n = slen(d); if (n < cap - 1) scpy(d + n, s, cap - n); }
static void scati(char* d, long v, int cap) {
    char t[24]; int i = 23; t[i] = 0; int neg = v < 0; unsigned long u = neg ? -(unsigned long)v : (unsigned long)v;
    do { t[--i] = (char)('0' + u % 10); u /= 10; } while (u);
    if (neg) t[--i] = '-';
    scat(d, &t[i], cap);
}
static int ci_cmp(const char* a, const char* b) {
    for (;; a++, b++) {
        int x = (u8)*a, y = (u8)*b;
        if (x >= 'A' && x <= 'Z') x += 32;
        if (y >= 'A' && y <= 'Z') y += 32;
        if (x != y || !x) return x - y;
    }
}
static u32 utf8(const char** ps) {
    const u8* s = (const u8*)*ps; u32 c = *s++;
    if (c >= 0x80) {
        if ((c & 0xe0) == 0xc0 && (s[0] & 0xc0) == 0x80) { c = (c & 31) << 6 | (s[0] & 63); s++; }
        else if ((c & 0xf0) == 0xe0 && (s[0] & 0xc0) == 0x80 && (s[1] & 0xc0) == 0x80) { c = (c & 15) << 12 | (s[0] & 63) << 6 | (s[1] & 63); s += 2; }
        else c = '?';
    }
    *ps = (const char*)s; return c;
}
static int ulen(const char* s) { int n = 0; while (*s) { utf8(&s); n++; } return n; }
static int enc8(u32 cp, char* o) {
    if (cp < 0x80) { o[0] = (char)cp; return 1; }
    o[0] = (char)(0xC0 | cp >> 6); o[1] = (char)(0x80 | (cp & 63)); return 2;
}
// letras acentuadas do portugues: devolve o tipo de acento e a letra base
static int decomp(u32 cp, int* base) {
    static const struct { u16 cp; char b; char a; } t[] = {
        {0xC0,'A',1},{0xC1,'A',2},{0xC2,'A',3},{0xC3,'A',4},{0xC7,'C',5},{0xC9,'E',2},{0xCA,'E',3},
        {0xCD,'I',2},{0xD3,'O',2},{0xD4,'O',3},{0xD5,'O',4},{0xDA,'U',2},{0xDC,'U',6},{0xC8,'E',1},{0xCC,'I',1} };
    for (unsigned i = 0; i < sizeof(t) / sizeof(t[0]); i++) {
        if (cp == t[i].cp) { *base = t[i].b; return t[i].a; }
        if (cp == (u32)t[i].cp + 32) { *base = t[i].b + 32; return t[i].a; }
    }
    return 0;
}

// ===================== tempo =====================
static long now_s(void) { long ts[2] = { 0, 0 }; sc(N_CLOCK, 0, (long)ts, 0, 0); return ts[0]; }
static void civil(long days, int* y, int* m, int* d) {
    days += 719468;
    long era = (days >= 0 ? days : days - 146096) / 146097;
    unsigned doe = (unsigned)(days - era * 146097);
    unsigned yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
    long yy = (long)yoe + era * 400;
    unsigned doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
    unsigned mp = (5 * doy + 2) / 153;
    *d = (int)(doy - (153 * mp + 2) / 5 + 1);
    *m = (int)(mp < 10 ? mp + 3 : mp - 9);
    *y = (int)(yy + (*m <= 2));
}

// ===================== configuracao (Quartz Interface) =====================
static struct { int accent, dark, wall, scale, clock24, utc, tb_top, one_click; } cfg = { 0, 1, 0, 0, 1, -3, 0, 1 };
static const u32 accents[8] = { 0x2f80ed, 0x8e5bd9, 0xd64545, 0xe88a2d, 0x27ae60, 0x00a3a3, 0xe84393, 0x7f8c8d };

typedef struct { u32 bg, fg, panel, panel2, line, tb, menu, field, dim, accent, hover; } Theme;
static Theme T;
static u32 mix(u32 a, u32 b, int p) {
    u32 r = 0;
    for (int s = 0; s <= 16; s += 8) {
        int x = a >> s & 255, y = b >> s & 255;
        r |= (u32)((x * (100 - p) + y * p) / 100) << s;
    }
    return r;
}
static void theme_apply(void) {
    T.accent = accents[cfg.accent & 7];
    if (cfg.dark) {
        T.bg = 0x1e232b; T.fg = 0xe6e9ee; T.panel = 0x2a303a; T.panel2 = 0x343b47; T.line = 0x434c5b;
        T.tb = 0x10141c; T.menu = 0x1b2028; T.field = 0x12161d; T.dim = 0x8e99a8;
    } else {
        T.bg = 0xf3f5f8; T.fg = 0x1d232b; T.panel = 0xe3e7ed; T.panel2 = 0xd3d9e2; T.line = 0xb0b9c6;
        T.tb = 0xdfe4ec; T.menu = 0xf7f8fa; T.field = 0xffffff; T.dim = 0x5d6877;
    }
    T.hover = mix(T.panel2, T.accent, 35);
}

// ===================== estado X11 =====================
static long xfd;
static u32 root, win, gc, xgc, pix, idbase, black, white;
static int depth = 24, minkc, maxkc, per;
static int W, H, z = 1, LW, LH;          // tela em pixels; z = pixels por unidade logica
static u32 keys[256 * 8];

static int rd(void* p, long n) {
    u8* b = p;
    while (n) { long r = sc(N_READ, xfd, (long)b, n, 0); if (r == -4) continue; if (r <= 0) return -1; b += r; n -= r; }
    return 0;
}
static void wr(const void* p, long n) {
    const u8* b = p;
    while (n) { long r = sc(N_WRITE, xfd, (long)b, n, 0); if (r == -4) continue; if (r <= 0) return; b += r; n -= r; }
}

// ===================== desenho =====================
static struct { u32 head, drawable, gc; u16 r[1000][4]; } batch;
static int nr;
static u32 dst, ggc, curcol; static int colvalid;
static int clx0, cly0, clx1, cly1;

static u32 px(u32 c) { return depth == 16 ? (c >> 8 & 0xf800) | (c >> 5 & 0x7e0) | (c >> 3 & 0x1f) : c; }
static void flush(void) {
    if (!nr) return;
    batch.head = 70 | (u32)(3 + 2 * nr) << 16; batch.drawable = dst; batch.gc = ggc;
    wr(&batch, 12 + 8 * nr); nr = 0;
}
static void setcol(u32 c) {
    c = px(c);
    if (colvalid && c == curcol) return;
    flush();
    u32 q[4] = { 56 | 4 << 16, gc, 4, c }; wr(q, 16);
    curcol = c; colvalid = 1;
}
static void rectp(int x, int y, int w, int h) {
    if (x < clx0) { w -= clx0 - x; x = clx0; }
    if (y < cly0) { h -= cly0 - y; y = cly0; }
    if (x + w > clx1) w = clx1 - x;
    if (y + h > cly1) h = cly1 - y;
    if (w <= 0 || h <= 0) return;
    u16* r = batch.r[nr++]; r[0] = (u16)x; r[1] = (u16)y; r[2] = (u16)w; r[3] = (u16)h;
    if (nr == 1000) flush();
}
static void fillp(u32 c, int x, int y, int w, int h) { setcol(c); rectp(x, y, w, h); }
static void fill(u32 c, int x, int y, int w, int h) { fillp(c, x * z, y * z, w * z, h * z); }
static void frame(u32 c, int x, int y, int w, int h) {
    fill(c, x, y, w, 1); fill(c, x, y + h - 1, w, 1); fill(c, x, y, 1, h); fill(c, x + w - 1, y, 1, h);
}
static int fcx0, fcy0, fcx1, fcy1, frozen, dpart, dx0, dy0, dx1, dy1;   // recorte do quadro / dano parcial
static void clip_all(void) { clx0 = fcx0; cly0 = fcy0; clx1 = fcx1; cly1 = fcy1; }
static void clip_lu(int x, int y, int w, int h) {
    clx0 = x * z; cly0 = y * z; clx1 = (x + w) * z; cly1 = (y + h) * z;
    if (clx0 < fcx0) clx0 = fcx0; if (cly0 < fcy0) cly0 = fcy0; if (clx1 > fcx1) clx1 = fcx1; if (cly1 > fcy1) cly1 = fcy1;
}
static int sv0, sv1, sv2, sv3;
static void clip_push(int x, int y, int w, int h) {
    sv0 = clx0; sv1 = cly0; sv2 = clx1; sv3 = cly1;
    int a = x * z, b = y * z, c = (x + w) * z, d = (y + h) * z;
    if (a > clx0) clx0 = a; if (b > cly0) cly0 = b; if (c < clx1) clx1 = c; if (d < cly1) cly1 = d;
}
static void clip_pop(void) { clx0 = sv0; cly0 = sv1; clx1 = sv2; cly1 = sv3; }

// ---- texto (fonte 5x7, acentos do portugues desenhados a parte) ----
static void glyphp(int x, int y, int k, int ch) {
    for (int i = 0; i < 5; i++) {
        u8 col = font[(ch - 32) * 5 + i];
        int j = 0;
        while (j < 8) {
            if (col >> j & 1) { int s = j; while (j < 8 && (col >> j & 1)) j++; rectp(x + i * k, y + s * k, k, (j - s) * k); }
            else j++;
        }
    }
}
static void accentp(int x, int y, int k, int a, int lower) {
    int t = lower ? 0 : -2;
    switch (a) {
    case 1: rectp(x + k, y + t * k, k, k); rectp(x + 2 * k, y + (t + 1) * k, k, k); break;
    case 2: rectp(x + 3 * k, y + t * k, k, k); rectp(x + 2 * k, y + (t + 1) * k, k, k); break;
    case 3: rectp(x + k, y + (t + 1) * k, k, k); rectp(x + 2 * k, y + t * k, k, k); rectp(x + 3 * k, y + (t + 1) * k, k, k); break;
    case 4: rectp(x, y + (t + 1) * k, k, k); rectp(x + k, y + t * k, k, k); rectp(x + 2 * k, y + (t + 1) * k, k, k); rectp(x + 3 * k, y + t * k, k, k); break;
    case 5: rectp(x + 2 * k, y + 7 * k, k, k); rectp(x + k, y + 8 * k, k, k); break;
    case 6: rectp(x + k, y + (t + 1) * k, k, k); rectp(x + 3 * k, y + (t + 1) * k, k, k); break;
    }
}
static void textp(int x, int y, int k, u32 c, const char* s) {
    setcol(c);
    while (*s) {
        if (x >= clx1) break;
        u32 cp = utf8(&s); int ch = (int)cp, ac = 0;
        if (cp >= 0x80) { int b = '?'; ac = decomp(cp, &b); ch = ac ? b : '?'; }
        if (ch < 32 || ch > 126) ch = '?';
        if (x + 6 * k > clx0) { glyphp(x, y, k, ch); if (ac) accentp(x, y, k, ac, ch >= 'a' && ch <= 'z'); }
        x += 6 * k;
    }
}
static void text(int x, int y, u32 c, const char* s) { textp(x * z, y * z, z, c, s); }
static int tw(const char* s) { return ulen(s) * 6; }
static void ctext(int x, int y, int w, u32 c, const char* s) { text(x + (w - tw(s)) / 2, y, c, s); }
static void rtext(int x, int y, int w, u32 c, const char* s) { text(x + w - tw(s), y, c, s); }

// ===================== registro de cliques =====================
enum {
    A_NONE = 0, A_DESK, A_ICON, A_START, A_TASK, A_SHOWDESK, A_MAPP, A_MEXIT, A_MOFF, A_CTX,
    A_WFOCUS, A_WTITLE, A_WMIN, A_WMAX, A_WCLOSE, A_WGRIP, A_DOK, A_DNO,
    A_TCMD, A_FUP, A_FHOME, A_FROOT, A_FSD, A_FNEW, A_FDEL, A_FREF, A_FREN, A_FCOPY, A_FCUT, A_FPASTE, A_FFILE, A_FPATH, A_FCTX, A_FROW, A_NNEW, A_NSAVE, A_NPOS, A_CKEY,
    A_SPAGE, A_STHEME, A_SACC, A_SWALL, A_STB, A_SCLICK, A_SSCALE, A_SCLK, A_SUTC
};
typedef struct { int x, y, w, h, act, arg, win; } Hit;
static Hit hits[1024];
static int nhits, modal0;
static int mx = -1, my = -1;

static void reg(int x, int y, int w, int h, int act, int arg, int wi) {
    if (frozen) return;                      // quadro parcial: as areas de clique continuam validas
    int x1 = x + w, y1 = y + h;
    if (x < clx0) x = clx0; if (y < cly0) y = cly0; if (x1 > clx1) x1 = clx1; if (y1 > cly1) y1 = cly1;
    if (x1 <= x || y1 <= y || nhits >= 1024) return;
    Hit* h_ = &hits[nhits++];
    h_->x = x; h_->y = y; h_->w = x1 - x; h_->h = y1 - y; h_->act = act; h_->arg = arg; h_->win = wi;
}
static int find_hit(int x, int y) {
    for (int i = nhits - 1; i >= modal0; i--) {
        Hit* h_ = &hits[i];
        if (x >= h_->x && x < h_->x + h_->w && y >= h_->y && y < h_->y + h_->h) return i;
    }
    return -1;
}
static int over(int x, int y, int w, int h) { return mx >= x * z && mx < (x + w) * z && my >= y * z && my < (y + h) * z; }
// botao: st bit1 = marcado (accent), bit2 = perigo
static void btn(int x, int y, int w, int h, const char* s, int act, int arg, int wi, int st) {
    int hv = over(x, y, w, h);
    u32 bg = (st & 2) ? T.accent : (st & 4) ? (hv ? 0xe05555 : 0xc0392b) : hv ? T.hover : T.panel2;
    u32 fg = (st & 6) ? 0xffffff : T.fg;
    fill((st & 2) ? mix(T.accent, 0, 25) : T.line, x, y, w, h); fill(bg, x + 1, y + 1, w - 2, h - 2);
    if (s) text(x + (w - tw(s)) / 2, y + (h - 7) / 2, fg, s);
    reg(x * z, y * z, w * z, h * z, act, arg, wi);
}

// ===================== icones (grade 16x16, em pixels) =====================
enum { IC_TERM = 0, IC_FILES, IC_NOTE, IC_CALC, IC_SET, IC_INFO, IC_POWER, IC_EXIT, IC_LOGO };
static void ir(u32 c, int x, int y, int s, int a, int b, int w, int h) {
    int X = x + a * s / 16, Y = y + b * s / 16, X2 = x + (a + w) * s / 16, Y2 = y + (b + h) * s / 16;
    if (X2 <= X) X2 = X + 1; if (Y2 <= Y) Y2 = Y + 1;
    fillp(c, X, Y, X2 - X, Y2 - Y);
}
static void icon(int id, int x, int y, int s) {
    switch (id) {
    case IC_TERM:
        ir(0x1b1f27, x, y, s, 0, 1, 16, 14); ir(0x3a4252, x, y, s, 0, 1, 16, 3);
        ir(0x7fe7ff, x, y, s, 3, 6, 2, 2); ir(0x7fe7ff, x, y, s, 5, 8, 2, 2); ir(0x7fe7ff, x, y, s, 3, 10, 2, 2);
        ir(0xffffff, x, y, s, 8, 11, 5, 2); break;
    case IC_FILES:
        ir(0xd9a21b, x, y, s, 1, 2, 6, 3); ir(0xe9b33a, x, y, s, 1, 4, 14, 10); ir(0xf7d56e, x, y, s, 1, 6, 14, 8); break;
    case IC_NOTE:
        ir(0xf5f7fa, x, y, s, 3, 1, 10, 14); ir(0x2f80ed, x, y, s, 3, 1, 10, 3);
        ir(0x9aa5b4, x, y, s, 5, 6, 6, 1); ir(0x9aa5b4, x, y, s, 5, 8, 6, 1); ir(0x9aa5b4, x, y, s, 5, 10, 4, 1); break;
    case IC_CALC:
        ir(0x2d3440, x, y, s, 2, 1, 12, 14); ir(0x9fe7c3, x, y, s, 4, 3, 8, 3);
        for (int r = 0; r < 3; r++) for (int c = 0; c < 3; c++) ir(r == 2 && c == 2 ? 0xe88a2d : 0xe6e9ee, x, y, s, 4 + c * 3, 7 + r * 3, 2, 2);
        break;
    case IC_SET:
        ir(0x2d3440, x, y, s, 0, 0, 16, 16);
        ir(0xc9d1dc, x, y, s, 4, 2, 8, 12); ir(0xc9d1dc, x, y, s, 2, 4, 12, 8); ir(0xc9d1dc, x, y, s, 3, 3, 10, 10);
        ir(0xc9d1dc, x, y, s, 6, 0, 4, 2); ir(0xc9d1dc, x, y, s, 6, 14, 4, 2);
        ir(0xc9d1dc, x, y, s, 0, 6, 2, 4); ir(0xc9d1dc, x, y, s, 14, 6, 2, 4);
        ir(0x2d3440, x, y, s, 6, 6, 4, 4); break;
    case IC_INFO:
        ir(0x8e5bd9, x, y, s, 1, 1, 14, 14); ir(0xffffff, x, y, s, 7, 3, 2, 2); ir(0xffffff, x, y, s, 7, 6, 2, 7); break;
    case IC_POWER:
        ir(0xd64545, x, y, s, 1, 1, 14, 14); ir(0xffffff, x, y, s, 4, 4, 8, 9); ir(0xd64545, x, y, s, 6, 6, 4, 5);
        ir(0xd64545, x, y, s, 6, 3, 4, 5); ir(0xffffff, x, y, s, 7, 2, 2, 6); break;
    case IC_EXIT:
        ir(0x4a5568, x, y, s, 1, 1, 14, 14); ir(0xffffff, x, y, s, 3, 7, 8, 2); ir(0xffffff, x, y, s, 9, 5, 2, 2);
        ir(0xffffff, x, y, s, 11, 7, 2, 2); ir(0xffffff, x, y, s, 9, 9, 2, 2); break;
    case IC_LOGO:
        for (int r = 0; r < 16; r++) {
            int half = r < 5 ? 3 + r : 8 - (r - 5) * 4 / 5;
            if (half < 1) half = 1;
            ir(0x7fe7ff, x, y, s, 8 - half, r, half, 1); ir(0x3a9fd8, x, y, s, 8, r, half, 1);
        }
        break;
    }
}

// ===================== janelas =====================
#define MAXW 12
#define TBH 22
#define TH 14
enum { AP_TERM = 0, AP_FILES, AP_NOTE, AP_CALC, AP_SET, NAPPS };
static const char* const app_name[NAPPS] = { "Terminal", "Arquivos", "Bloco de Notas", "Calculadora", "Configurações" };
static const int app_minw[NAPPS] = { 130, 160, 120, 134, 170 };
static const int app_minh[NAPPS] = { 70, 90, 70, 125, 110 };

typedef struct { int used, app, inst, x, y, w, h, rx, ry, rw, rh, min, max, seq; } Win;
static Win wins[MAXW];
static int zord[MAXW], nz, focus = -1, seqn;

static int ay0(void) { return cfg.tb_top ? TBH : 0; }
static int ay1(void) { return cfg.tb_top ? LH : LH - TBH; }

static void clamp_win(Win* w) {
    int a0 = ay0(), a1 = ay1();
    if (w->max) { w->x = 0; w->y = a0; w->w = LW; w->h = a1 - a0; return; }
    if (w->w > LW) w->w = LW;
    if (w->h > a1 - a0) w->h = a1 - a0;
    if (w->x + w->w > LW) w->x = LW - w->w;
    if (w->x < 0) w->x = 0;
    if (w->y + w->h > a1) w->y = a1 - w->h;
    if (w->y < a0) w->y = a0;
}
static void clamp_wins(void) { for (int i = 0; i < MAXW; i++) if (wins[i].used) clamp_win(&wins[i]); }
static void win_raise(int i) {
    int k = 0; for (; k < nz; k++) if (zord[k] == i) break;
    if (k == nz) { zord[nz++] = i; return; }
    for (; k < nz - 1; k++) zord[k] = zord[k + 1];
    zord[nz - 1] = i;
}
static void win_focus(int i) { wins[i].min = 0; win_raise(i); focus = i; }
static void focus_top(void) {
    focus = -1;
    for (int k = nz - 1; k >= 0; k--) if (wins[zord[k]].used && !wins[zord[k]].min) { focus = zord[k]; return; }
}
static int win_new(int app, int inst, int w, int h) {
    int i = 0; while (i < MAXW && wins[i].used) i++;
    if (i == MAXW) return -1;
    int n = 0; for (int k = 0; k < MAXW; k++) if (wins[k].used) n++;
    Win* p = &wins[i];
    p->used = 1; p->app = app; p->inst = inst; p->min = 0; p->max = 0; p->seq = ++seqn;
    p->w = w < app_minw[app] ? app_minw[app] : w; p->h = h < app_minh[app] ? app_minh[app] : h;
    p->x = 10 + (n * 14) % 70; p->y = ay0() + 8 + (n * 14) % 50;
    clamp_win(p);
    win_focus(i);
    return i;
}
static void win_toggle_max(int i) {
    Win* w = &wins[i];
    if (!w->max) { w->rx = w->x; w->ry = w->y; w->rw = w->w; w->rh = w->h; w->max = 1; }
    else { w->max = 0; w->x = w->rx; w->y = w->ry; w->w = w->rw; w->h = w->rh; }
    clamp_win(w);
}
static void win_cont(const Win* w, int* cx, int* cy, int* cw, int* ch) { *cx = w->x + 1; *cy = w->y + TH; *cw = w->w - 2; *ch = w->h - TH - 1; }

// ===================== estado global da interface =====================
static char fsroot[260], homedir[280], cfgpath[300], cwd[256];
static int dirty = 1, quit_gui = 0, menu = 0, ctx_x, ctx_y, ctx_kind, ctx_win = -1;
static int dlg = 0, dlg_arg = 0; static char dlg_name[48];
static int drag = 0, drag_win = -1, drag_dx, drag_dy;
static int sel_icon = -1;
static long last_min = -1;
static u32 last_t; static int last_act, last_arg;
static void request_close(int i);
static int open_note(const char* path);

// ===================== configuracao: salvar / carregar =====================
static char dispenv[48];
static void cfg_changed(void);

static void cfg_save(void) {
    char b[96] = "QZ1";
    int v[8] = { cfg.accent, cfg.dark, cfg.wall, cfg.scale, cfg.clock24, cfg.utc, cfg.tb_top, cfg.one_click };
    for (int i = 0; i < 8; i++) { scat(b, " ", sizeof b); scati(b, v[i], sizeof b); }
    scat(b, "\n", sizeof b);
    long fd = sc6(N_OPENAT, AT_FDCWD_, (long)cfgpath, 01101, 0644, 0, 0);
    if (fd < 0) return;
    sc(N_WRITE, fd, (long)b, slen(b), 0); sc(N_CLOSE, fd, 0, 0, 0);
}
static void cfg_load(void) {
    char b[128]; long fd = sc6(N_OPENAT, AT_FDCWD_, (long)cfgpath, 0, 0, 0, 0);
    if (fd < 0) return;
    long n = sc(N_READ, fd, (long)b, sizeof b - 1, 0); sc(N_CLOSE, fd, 0, 0, 0);
    if (n < 4) return;
    b[n] = 0;
    if (b[0] != 'Q' || b[1] != 'Z' || b[2] != '1') return;
    int v[8], k = 0; const char* s = b + 3;
    while (k < 8) {
        while (*s == ' ') s++;
        int neg = 0; if (*s == '-') { neg = 1; s++; }
        if (*s < '0' || *s > '9') break;
        int x = 0; while (*s >= '0' && *s <= '9') x = x * 10 + *s++ - '0';
        v[k++] = neg ? -x : x;
    }
    if (k < 8) return;
    cfg.accent = v[0] & 7; cfg.dark = v[1] != 0; cfg.wall = v[2] & 3;
    cfg.scale = v[3] < -1 ? -1 : v[3] > 3 ? 3 : v[3];
    cfg.clock24 = v[4] != 0; cfg.utc = v[5] < -12 ? -12 : v[5] > 14 ? 14 : v[5];
    cfg.tb_top = v[6] != 0; cfg.one_click = v[7] != 0;
}

static void clock_str(char* t, char* d) {
    long s = now_s() + cfg.utc * 3600L, days = s / 86400, rem = s % 86400;
    if (rem < 0) { rem += 86400; days--; }
    int h = (int)(rem / 3600), m = (int)(rem / 60 % 60), Y, M, D;
    civil(days, &Y, &M, &D);
    const char* ap = 0; int hh = h;
    t[0] = 0; d[0] = 0;
    if (!cfg.clock24) { ap = h >= 12 ? " PM" : " AM"; hh = h % 12; if (!hh) hh = 12; }
    else if (hh < 10) scat(t, "0", 16);
    scati(t, hh, 16); scat(t, ":", 16); if (m < 10) scat(t, "0", 16); scati(t, m, 16); if (ap) scat(t, ap, 16);
    if (D < 10) scat(d, "0", 16); scati(d, D, 16); scat(d, "/", 16);
    if (M < 10) scat(d, "0", 16); scati(d, M, 16); scat(d, "/", 16); scati(d, Y, 16);
}

void* memmove(void* d, const void* s, size_t n);
void* memcpy(void* d, const void* s, size_t n);

// ===================== Terminal =====================
#define TROWS 200
#define TCOLS 120
typedef struct { int used; char lines[TROWS][TCOLS]; char input[120], last[120]; int total, len, col, cols, scroll, closeme; } Term;
static Term terms[3];

static void t_newline(Term* t) {
    if (t->total == TROWS) { memmove(t->lines[0], t->lines[1], (TROWS - 1) * TCOLS); t->total--; }
    t->lines[t->total++][0] = 0;
}
static void t_put(Term* t, const char* s, long n) {
    if (n < 0) { t_newline(t); t->col = 0; return; }
    for (long i = 0; i < n; i++) {
        if (s[i] == '\r') continue;
        if (s[i] == '\n' || t->col >= t->cols || t->col >= TCOLS - 1) { t_newline(t); t->col = 0; if (s[i] == '\n') continue; }
        if (!t->total) t_newline(t);
        t->lines[t->total - 1][t->col++] = s[i] == '\t' ? ' ' : s[i]; t->lines[t->total - 1][t->col] = 0;
    }
}
static void t_say(Term* t, const char* s) { t_put(t, 0, -1); t_put(t, s, slen(s)); }
static void cwd_refresh(void) { if (sc(N_GETCWD, (long)cwd, sizeof(cwd), 0, 0) <= 0) scpy(cwd, "/", sizeof cwd); }

// --- programas do cartao (emulated/0): o Android nao executa la ---
// Se a 1a palavra do comando e um ELF dentro de /sdcard ou /storage, o comando
// vira: copiar para a pasta interna (+ .so ao lado), rodar a copia com o
// diretorio atual no original e apagar tudo no fim.
static int starts_dir(const char* s, const char* d) {
    int n = slen(d);
    for (int i = 0; i < n; i++) if (s[i] != d[i]) return 0;
    return s[n] == '/' || s[n] == 0;
}
static int path_is_ext(const char* p) {
    return starts_dir(p, "/sdcard") || starts_dir(p, "/storage") ||
           starts_dir(p, "/mnt/sdcard") || starts_dir(p, "/mnt/user");
}
static void shq(char* d, const char* s, int cap) {      // 'texto' seguro para o sh
    scat(d, "'", cap);
    for (; *s; s++) {
        if (*s == '\'') scat(d, "'\\''", cap);
        else { char c[2] = { *s, 0 }; scat(d, c, cap); }
    }
    scat(d, "'", cap);
}
static int wrap_ext_exec(Term* t, const char* cmd, char* out, int cap) {
    char w[256]; int n = 0, j = 0;
    while (cmd[n] == ' ') n++;
    // "exec programa" (como no shell kern) vale o mesmo que "programa"
    if (cmd[n] == 'e' && cmd[n+1] == 'x' && cmd[n+2] == 'e' && cmd[n+3] == 'c' && cmd[n+4] == ' ') {
        n += 4; while (cmd[n] == ' ') n++;
    }
    while (cmd[n] && cmd[n] != ' ' && j < (int)sizeof w - 1) w[j++] = cmd[n++];
    w[j] = 0;
    if (!j) return 0;
    const char* rest = cmd + n;                          // argumentos (com o espaco)
    char full[300];
    if (w[0] == '/') scpy(full, w, sizeof full);
    else {
        const char* q = w; while (q[0] == '.' && q[1] == '/') q += 2;
        scpy(full, cwd, sizeof full);
        if (slen(full) > 1) scat(full, "/", sizeof full);
        scat(full, q, sizeof full);
    }
    int is_path = 0; for (const char* c = w; *c; c++) if (*c == '/') is_path = 1;
    if (!is_path && !path_is_ext(full)) return 0;       // comando do PATH: e com o sh
    static char rep[1600];
    int r = elf_check(full, rep, sizeof rep);
    if (r == 1) return 0;                               // script ou inexistente: e com o sh
    if (t) t_say(t, rep);
    if (r < 0) return -1;                               // nao executa o que daria SIGILL
    if (!path_is_ext(full)) return 0;
    int k = slen(full); while (k > 0 && full[k - 1] != '/') k--;
    char dir[300]; int dl = k > 1 ? k - 1 : 1;
    for (int i = 0; i < dl; i++) dir[i] = full[i];
    dir[dl] = 0;
    const char* name = full + k;

    out[0] = 0;
    scat(out, "d=", cap); { char rd[330]; rd[0] = 0; scpy(rd, fsroot, sizeof rd); scat(rd, "/.run", sizeof rd);
        char q[360]; q[0] = 0; shq(q, rd, sizeof q); scat(out, q, cap); }
    scat(out, "/r$$; mkdir -p \"$d\" || exit 1; cp -f ", cap);  shq(out, full, cap);
    scat(out, " \"$d\"/", cap);                                  shq(out, name, cap);
    scat(out, " || { rm -rf \"$d\"; exit 1; }; cp -f ", cap);    shq(out, dir, cap);
    scat(out, "/*.so* \"$d\"/ 2>/dev/null; chmod 700 \"$d\"/", cap); shq(out, name, cap);
    scat(out, "; cd ", cap);                                      shq(out, dir, cap);
    scat(out, "; LD_LIBRARY_PATH=\"$d:$LD_LIBRARY_PATH\" \"$d\"/", cap); shq(out, name, cap);
    scat(out, rest, cap);
    scat(out, "; r=$?; [ $r = 132 ] && echo '[quartz] SIGILL dentro do programa'; rm -rf \"$d\"; exit $r", cap);
    return 1;
}

static void shell(Term* t, const char* cmd) {
    char wrapped[1500];
    int ext = wrap_ext_exec(t, cmd, wrapped, sizeof wrapped);
    if (ext < 0) return;
    if (ext) cmd = wrapped;
    int p[2];
    if (sc(N_PIPE2, (long)p, 02000000, 0, 0) < 0) { if (t) t_say(t, "erro no pipe"); return; }
    long pid = do_fork();
    if (pid == 0) {
        sc(N_DUP3, p[1], 1, 0, 0); sc(N_DUP3, p[1], 2, 0, 0); sc(N_CLOSE, 0, 0, 0, 0);
        const char* sh = "/system/bin/sh";
#if !defined(__aarch64__)
        sh = "/bin/sh";
#endif
        // programas de kbox_fs/bin (ex.: soinfo) rodam pelo nome
        char outer[520]; outer[0] = 0;
        scat(outer, "export PATH=\"$PATH\":", sizeof outer);
        { char bp[300]; scpy(bp, fsroot, sizeof bp); scat(bp, "/bin", sizeof bp); shq(outer, bp, sizeof outer); }
        scat(outer, ext ? "; exec timeout 60 sh -c \"$0\" </dev/null"
                        : "; exec timeout 10 sh -c \"$0\" </dev/null", sizeof outer);
        const char* av[] = { sh, "-c", outer, cmd, 0 };
        sc(N_EXECVE, (long)sh, (long)av, (long)hv_environ(), 0);
        sc(N_EXIT, 127, 0, 0, 0);
    }
    sc(N_CLOSE, p[1], 0, 0, 0);
    char b[512]; long n; if (t) t_put(t, 0, -1);
    while (pid > 0 && (n = sc(N_READ, p[0], (long)b, sizeof(b), 0)) > 0) if (t) t_put(t, b, n);
    sc(N_CLOSE, p[0], 0, 0, 0);
    if (t && t->total && !t->lines[t->total - 1][0]) { t->total--; t->col = 0; }
    if (pid > 0) sc(N_WAIT4, pid, 0, 0, 0); else if (t) t_say(t, "erro no fork");
}
static void term_exec(Term* t, const char* c) {
    char echo[130] = "# "; scat(echo, c, sizeof echo); t_say(t, echo);
    if (seq(c, "exit")) { t->closeme = 1; return; }
    if (seq(c, "clear")) { t->total = 0; t->col = 0; }
    else if (c[0] == 'c' && c[1] == 'd' && (c[2] == ' ' || !c[2])) {
        const char* d = c[2] ? c + 3 : homedir;
        if (sc(N_CHDIR, (long)d, 0, 0, 0) < 0) t_say(t, "cd: falhou"); else { cwd_refresh(); t_say(t, cwd); }
    } else if (seq(c, "whoami")) t_say(t, "root");
    else if (seq(c, "help")) { t_say(t, "Comandos internos: cd, clear, whoami, exit, help."); t_say(t, "Qualquer outro comando roda no sh (limite 10 s)."); t_say(t, "ELF em /sdcard: e copiado, executado e apagado (limite 60 s)."); }
    else if (c[0]) shell(t, c);
}
static const char* const tq[] = { "ls", "pwd", "cd ..", "uname -a", "clear" };
static const char* const tq_label[] = { "ls", "pwd", "cd ..", "uname", "clear" };

static void term_draw(int wi, int cx, int cy, int cw, int ch) {
    Term* t = &terms[wins[wi].inst];
    t->cols = (cw - 8) / 6; if (t->cols < 8) t->cols = 8; if (t->cols > TCOLS - 1) t->cols = TCOLS - 1;
    fill(0x0c0f14, cx, cy, cw, ch);
    fill(T.panel, cx, cy, cw, 15);
    int bx = cx + 2;
    for (int i = 0; i < 5; i++) { int bw = tw(tq_label[i]) + 8; btn(bx, cy + 2, bw, 11, tq_label[i], A_TCMD, i, wi, 0); bx += bw + 2; }
    int top = cy + 18, lh = 10, rows = (cy + ch - top - 2) / lh; if (rows < 1) rows = 1;
    int all = t->total + 1, maxs = all - rows; if (maxs < 0) maxs = 0;
    if (t->scroll > maxs) t->scroll = maxs; if (t->scroll < 0) t->scroll = 0;
    int first = all - rows - t->scroll; if (first < 0) first = 0;
    int y = top;
    for (int i = first; i < all && y + lh <= cy + ch; i++, y += lh) {
        if (i < t->total) text(cx + 3, y, 0xd6e2f0, t->lines[i]);
        else {
            char pr[40]; int n = slen(cwd); while (n > 1 && cwd[n - 1] == '/') n--;
            int s = n; while (s > 0 && cwd[s - 1] != '/') s--;
            pr[0] = 0; scat(pr, n > 1 ? cwd + s : "/", sizeof pr); scat(pr, "# ", sizeof pr);
            int pw = tw(pr);
            text(cx + 3, y, 0x7fe7ff, pr);
            char line[130]; scpy(line, t->input, sizeof line); scat(line, "_", sizeof line);
            text(cx + 3 + pw, y, 0xffffff, line);
        }
    }
    if (t->scroll > 0) text(cx + cw - 40, cy + 18, 0x7fe7ff, "(rolado)");
}
static void term_key(int wi, u32 k, int st) {
    Term* t = &terms[wins[wi].inst];
    (void)st;
    if (k == 0xff0d) {
        t->input[t->len] = 0;
        if (t->len) scpy(t->last, t->input, sizeof t->last);
        term_exec(t, t->input); t->len = 0; t->input[0] = 0; t->scroll = 0;
        if (t->closeme) request_close(wi);
    } else if (k == 0xff08) {
        if (t->len) { t->len--; while (t->len > 0 && ((u8)t->input[t->len] & 0xc0) == 0x80) t->len--; t->input[t->len] = 0; }
    } else if (k == 0xff52) { scpy(t->input, t->last, sizeof t->input); t->len = slen(t->input); }
    else if (k == 0xff54) { t->len = 0; t->input[0] = 0; }
    else if (k == 0xff55) t->scroll += 5;
    else if (k == 0xff56) t->scroll -= 5;
    else if ((k >= 32 && k < 127) || (k >= 0xa0 && k < 0x800)) {
        char e[4]; int n = enc8(k, e);
        if (t->len + n < (int)sizeof(t->input) - 1) { for (int i = 0; i < n; i++) t->input[t->len++] = e[i]; t->input[t->len] = 0; }
    }
}

// ===================== Arquivos =====================
typedef struct { char name[40]; u8 dir; u32 size; } Ent;
typedef struct { int used; char path[256]; Ent e[200]; int n, sel, scroll; char msg[48]; int edit; char eb[256]; } FM;
static FM fms[3];

static void path_join(char* o, int cap, const char* dir, const char* name) {
    scpy(o, dir, cap); int n = slen(o); if (n > 0 && o[n - 1] != '/') scat(o, "/", cap); scat(o, name, cap);
}
static void path_up(char* p) {
    int n = slen(p);
    while (n > 1 && p[n - 1] == '/') n--;
    while (n > 1 && p[n - 1] != '/') n--;
    if (n > 1) n--;
    p[n] = 0; if (n == 0) { p[0] = '/'; p[1] = 0; }
}
static void fmt_size(unsigned long v, char* o, int cap) {
    o[0] = 0;
    if (v < 1024) { scati(o, (long)v, cap); scat(o, " B", cap); }
    else if (v < 1048576) { scati(o, (long)(v / 1024), cap); scat(o, " KB", cap); }
    else { scati(o, (long)(v / 1048576), cap); scat(o, ".", cap); scati(o, (long)((v % 1048576) * 10 / 1048576), cap); scat(o, " MB", cap); }
}
static void fm_load(FM* f) {
    static char db[4096]; static u8 st[256];
    f->n = 0; f->sel = -1; f->scroll = 0; f->msg[0] = 0; f->edit = 0;
    if (!seq(f->path, "/")) { scpy(f->e[0].name, "..", 40); f->e[0].dir = 1; f->e[0].size = 0; f->n = 1; }
    int first = f->n;
    long fd = sc6(N_OPENAT, AT_FDCWD_, (long)f->path, O_DIR_, 0, 0, 0);
    if (fd < 0) { scpy(f->msg, "Sem acesso a esta pasta", sizeof f->msg); return; }
    long r;
    while ((r = sc(N_GETDENTS, fd, (long)db, sizeof db, 0)) > 0) {
        for (long o = 0; o < r;) {
            u8* d = (u8*)db + o; int reclen = *(u16*)(d + 16); const char* nm = (const char*)(d + 19);
            o += reclen > 0 ? reclen : r;
            if (seq(nm, ".") || seq(nm, "..") || f->n >= 200) continue;
            Ent* e = &f->e[f->n]; scpy(e->name, nm, sizeof e->name); e->dir = d[18] == 4; e->size = 0;
            char full[300]; path_join(full, sizeof full, f->path, nm);
            if (sc(N_FSTATAT, AT_FDCWD_, (long)full, (long)st, 0) == 0) {
                u32 mode = *(u32*)(st + ST_MODE_OFF); e->dir = (mode & 0170000) == 0040000; e->size = (u32)*(u64*)(st + 48);
            }
            f->n++;
        }
    }
    sc(N_CLOSE, fd, 0, 0, 0);
    for (int i = first + 1; i < f->n; i++) {              // dirs primeiro, depois ordem alfabetica
        Ent t = f->e[i]; int j = i - 1;
        while (j >= first && ((f->e[j].dir < t.dir) || (f->e[j].dir == t.dir && ci_cmp(f->e[j].name, t.name) > 0))) { f->e[j + 1] = f->e[j]; j--; }
        f->e[j + 1] = t;
    }
}
static void fm_open_sel(int wi) {
    FM* f = &fms[wins[wi].inst];
    if (f->sel < 0 || f->sel >= f->n) return;
    Ent* e = &f->e[f->sel]; char full[300];
    if (seq(e->name, "..")) { path_up(f->path); fm_load(f); return; }
    path_join(full, sizeof full, f->path, e->name);
    if (e->dir) { scpy(f->path, full, sizeof f->path); fm_load(f); }
    else if (open_note(full) < 0) scpy(f->msg, "Limite de janelas atingido", sizeof f->msg);
}
static void fm_newdir(FM* f) {
    char nm[40], full[300];
    for (int k = 0; k < 99; k++) {
        scpy(nm, "nova_pasta", sizeof nm); if (k) scati(nm, k + 1, sizeof nm);
        path_join(full, sizeof full, f->path, nm);
        long r = sc(N_MKDIRAT, AT_FDCWD_, (long)full, 0755, 0);
        if (r == 0) {
            fm_load(f);
            for (int i = 0; i < f->n; i++) if (seq(f->e[i].name, nm)) f->sel = i;
            scpy(f->msg, "Pasta criada", sizeof f->msg); return;
        }
        if (r != -17) { scpy(f->msg, "Falha ao criar pasta", sizeof f->msg); return; }
    }
}
static void fm_delete(FM* f) {
    if (f->sel < 0 || f->sel >= f->n || seq(f->e[f->sel].name, "..")) return;
    char full[300]; path_join(full, sizeof full, f->path, f->e[f->sel].name);
    long r = sc(N_UNLINKAT, AT_FDCWD_, (long)full, f->e[f->sel].dir ? 0x200 : 0, 0);
    fm_load(f);
    scpy(f->msg, r == 0 ? "Item excluido" : "Nao foi possivel excluir (pasta vazia?)", sizeof f->msg);
}

// ---- renomear, copiar, recortar, colar ----
static const char* base_name(const char* p);
static char clip_path[300]; static int clip_cut;
static int fm_exists(const char* p) { static u8 st[256]; return sc(N_FSTATAT, AT_FDCWD_, (long)p, (long)st, 0) == 0; }
static int copy_file(const char* src, const char* dst) {
    static char b[4096];
    long in = sc6(N_OPENAT, AT_FDCWD_, (long)src, 0, 0, 0, 0); if (in < 0) return -1;
    long out = sc6(N_OPENAT, AT_FDCWD_, (long)dst, 0301, 0644, 0, 0);   // WRONLY|CREAT|EXCL
    if (out < 0) { sc(N_CLOSE, in, 0, 0, 0); return -1; }
    long r; int bad = 0;
    while ((r = sc(N_READ, in, (long)b, sizeof b, 0)) > 0) if (sc(N_WRITE, out, (long)b, r, 0) != r) { bad = 1; break; }
    if (r < 0) bad = 1;
    sc(N_CLOSE, in, 0, 0, 0); sc(N_CLOSE, out, 0, 0, 0);
    if (bad) sc(N_UNLINKAT, AT_FDCWD_, (long)dst, 0, 0);
    return bad ? -1 : 0;
}
static void fm_start_rename(int wi) {
    FM* f = &fms[wins[wi].inst];
    if (f->sel < 0 || f->sel >= f->n || seq(f->e[f->sel].name, "..")) { scpy(f->msg, "Selecione um item para renomear", sizeof f->msg); return; }
    dlg = 4; dlg_arg = wi; scpy(dlg_name, f->e[f->sel].name, sizeof dlg_name);
}
static void fm_rename_do(FM* f) {
    if (f->sel < 0 || f->sel >= f->n) return;
    char nn[48], a[300], b[300]; scpy(nn, dlg_name, sizeof nn);
    if (!nn[0] || seq(nn, ".") || seq(nn, "..")) { scpy(f->msg, "Nome invalido", sizeof f->msg); return; }
    if (seq(nn, f->e[f->sel].name)) return;
    path_join(a, sizeof a, f->path, f->e[f->sel].name); path_join(b, sizeof b, f->path, nn);
    if (fm_exists(b)) { scpy(f->msg, "Ja existe um item com esse nome", sizeof f->msg); return; }
    long r = sc6(N_RENAMEAT, AT_FDCWD_, (long)a, AT_FDCWD_, (long)b, 0, 0);
    fm_load(f);
    if (r == 0) { for (int i = 0; i < f->n; i++) if (seq(f->e[i].name, nn)) f->sel = i; scpy(f->msg, "Renomeado", sizeof f->msg); }
    else scpy(f->msg, "Nao foi possivel renomear", sizeof f->msg);
}
static void fm_clip(FM* f, int cut) {
    if (f->sel < 0 || f->sel >= f->n || seq(f->e[f->sel].name, "..")) { scpy(f->msg, "Selecione um item", sizeof f->msg); return; }
    if (!cut && f->e[f->sel].dir) { scpy(f->msg, "Copiar pasta: use Cortar", sizeof f->msg); return; }
    path_join(clip_path, sizeof clip_path, f->path, f->e[f->sel].name); clip_cut = cut;
    scpy(f->msg, cut ? "Recortado" : "Copiado", sizeof f->msg);
}
static void fm_paste(FM* f) {
    if (!clip_path[0]) { scpy(f->msg, "Area de transferencia vazia", sizeof f->msg); return; }
    char nm[48], dst[300]; const char* bn = base_name(clip_path);
    scpy(nm, bn, sizeof nm); path_join(dst, sizeof dst, f->path, nm);
    for (int k = 1; fm_exists(dst) && k < 50; k++) {
        scpy(nm, bn, 36); scat(nm, "_copia", sizeof nm); if (k > 1) scati(nm, k, sizeof nm);
        path_join(dst, sizeof dst, f->path, nm);
    }
    long r;
    if (clip_cut) {
        r = sc6(N_RENAMEAT, AT_FDCWD_, (long)clip_path, AT_FDCWD_, (long)dst, 0, 0);
        if (r == -18 && copy_file(clip_path, dst) == 0) r = sc(N_UNLINKAT, AT_FDCWD_, (long)clip_path, 0, 0);   // outro disco
        if (r == 0) clip_path[0] = 0;
    } else r = copy_file(clip_path, dst);
    fm_load(f);
    if (r == 0) { for (int i = 0; i < f->n; i++) if (seq(f->e[i].name, nm)) f->sel = i; scpy(f->msg, clip_cut ? "Movido" : "Colado", sizeof f->msg); }
    else scpy(f->msg, "Falha ao colar", sizeof f->msg);
}
static void fm_newfile(FM* f, int wi) {
    char nm[40], full[300];
    for (int k = 0; k < 99; k++) {
        scpy(nm, "novo_arquivo", sizeof nm); if (k) scati(nm, k + 1, sizeof nm); scat(nm, ".txt", sizeof nm);
        path_join(full, sizeof full, f->path, nm);
        long fd = sc6(N_OPENAT, AT_FDCWD_, (long)full, 0301, 0644, 0, 0);
        if (fd >= 0) {
            sc(N_CLOSE, fd, 0, 0, 0); fm_load(f);
            for (int i = 0; i < f->n; i++) if (seq(f->e[i].name, nm)) f->sel = i;
            fm_start_rename(wi); return;
        }
        if (fd != -17) { scpy(f->msg, "Falha ao criar arquivo", sizeof f->msg); return; }
    }
}
static void fm_draw(int wi, int cx, int cy, int cw, int ch) {
    FM* f = &fms[wins[wi].inst];
    static const char* const lb[] = { "Sobe", "Início", "Raiz", "SD", "Atual", "Pasta+", "Arq+", "Renom.", "Copiar", "Cortar", "Colar", "Apagar" };
    static const int ac[] = { A_FUP, A_FHOME, A_FROOT, A_FSD, A_FREF, A_FNEW, A_FFILE, A_FREN, A_FCOPY, A_FCUT, A_FPASTE, A_FDEL };
    int rowsb = 0, bx = cx + 2;
    for (int i = 0; i < 12; i++) { int bw = tw(lb[i]) + 8; if (bx + bw > cx + cw - 2 && bx > cx + 2) { bx = cx + 2; rowsb++; } bx += bw + 2; }
    int thb = 4 + (rowsb + 1) * 13, py = cy + thb;
    fill(T.panel, cx, cy, cw, thb);
    bx = cx + 2; rowsb = 0;
    for (int i = 0; i < 12; i++) {
        int bw = tw(lb[i]) + 8; if (bx + bw > cx + cw - 2 && bx > cx + 2) { bx = cx + 2; rowsb++; }
        btn(bx, cy + 2 + rowsb * 13, bw, 11, lb[i], ac[i], 0, wi, 0); bx += bw + 2;
    }
    fill(T.bg, cx, py, cw, 15);
    fill(T.line, cx + 2, py + 2, cw - 4, 11); fill(T.field, cx + 3, py + 3, cw - 6, 9);
    if (f->edit) { fill(T.accent, cx + 2, py + 2, cw - 4, 11); fill(T.field, cx + 3, py + 3, cw - 6, 9); }
    clip_push(cx + 3, py + 3, cw - 6, 9);
    if (f->edit) { char e[270]; scpy(e, f->eb, sizeof e); scat(e, "_", sizeof e); text(cx + 5, py + 4, T.fg, e); }
    else text(cx + 5, py + 4, T.fg, f->path);
    clip_pop();
    reg(cx * z, py * z, cw * z, 15 * z, A_FPATH, 0, wi);
    int ly0 = py + 15, ly1 = cy + ch - 12, rows = (ly1 - ly0) / 12; if (rows < 1) rows = 1;
    int maxs = f->n - rows; if (maxs < 0) maxs = 0;
    if (f->scroll > maxs) f->scroll = maxs; if (f->scroll < 0) f->scroll = 0;
    fill(T.field, cx, ly0, cw, ly1 - ly0);
    clip_push(cx, ly0, cw, ly1 - ly0);
    for (int r = 0; r < rows && f->scroll + r < f->n; r++) {
        int i = f->scroll + r, y = ly0 + r * 12; Ent* e = &f->e[i];
        int sl = i == f->sel, hv = over(cx, y, cw, 12);
        if (sl) fill(T.accent, cx, y, cw, 12); else if (hv) fill(T.hover, cx, y, cw, 12);
        if (e->dir) { fill(0xd9a21b, cx + 3, y + 2, 5, 2); fill(0xe9b33a, cx + 3, y + 3, 11, 7); fill(0xf7d56e, cx + 3, y + 5, 11, 5); }
        else { fill(0xf5f7fa, cx + 5, y + 2, 8, 9); fill(0x9aa5b4, cx + 7, y + 5, 4, 1); fill(0x9aa5b4, cx + 7, y + 7, 4, 1); }
        text(cx + 18, y + 2, sl ? 0xffffff : T.fg, e->name);
        if (!e->dir) { char sz[24]; fmt_size(e->size, sz, sizeof sz); rtext(cx, y + 2, cw - 8, sl ? 0xffffff : T.dim, sz); }
        reg(cx * z, y * z, cw * z, 12 * z, A_FROW, i, wi);
    }
    clip_pop();
    if (f->n > rows) {
        int sbh = ly1 - ly0, th = sbh * rows / f->n; if (th < 8) th = 8;
        int ty = ly0 + (maxs ? (sbh - th) * f->scroll / maxs : 0);
        fill(T.panel2, cx + cw - 4, ly0, 4, sbh); fill(T.dim, cx + cw - 4, ty, 4, th);
    }
    fill(T.panel, cx, ly1, cw, 12);
    char s[80]; s[0] = 0;
    if (f->msg[0]) scpy(s, f->msg, sizeof s); else { scati(s, f->n - (seq(f->path, "/") ? 0 : 1), sizeof s); scat(s, " itens", sizeof s); }
    if (clip_path[0] && !f->msg[0]) { scat(s, "  |  ", sizeof s); scat(s, base_name(clip_path), sizeof s); scat(s, clip_cut ? " (mover)" : " (copiar)", sizeof s); }
    clip_push(cx, ly1, cw, 12); text(cx + 4, ly1 + 2, T.dim, s); clip_pop();
}

// ===================== Bloco de Notas =====================
#define NPMAX 8192
typedef struct { int used; char buf[NPMAX]; int len, cur, scroll, dirty, cols, follow, tx, ty; char path[256], msg[40]; } NP;
static NP nps[3];

static int np_next(NP* n, int i) { if (i >= n->len) return n->len; i++; while (i < n->len && ((u8)n->buf[i] & 0xc0) == 0x80) i++; return i; }
static int np_prev(NP* n, int i) { if (i <= 0) return 0; i--; while (i > 0 && ((u8)n->buf[i] & 0xc0) == 0x80) i--; return i; }
static void np_pos(NP* n, int cols, int idx, int* row, int* col) {
    int r = 0, c = 0, i = 0;
    for (;;) {
        u8 ch = i < n->len ? (u8)n->buf[i] : 0;
        if (i < n->len && ch != '\n' && c >= cols) { r++; c = 0; }
        if (i == idx || i >= n->len) { *row = r; *col = c; return; }
        if (ch == '\n') { r++; c = 0; i++; } else { c++; i = np_next(n, i); }
    }
}
static int np_idx(NP* n, int cols, int row, int col) {
    int r = 0, c = 0, i = 0;
    for (;;) {
        u8 ch = i < n->len ? (u8)n->buf[i] : 0;
        if (i < n->len && ch != '\n' && c >= cols) { if (r == row) return np_prev(n, i); r++; c = 0; }
        if (r == row && c >= col) return i;
        if (i >= n->len) return n->len;
        if (ch == '\n') { if (r == row) return i; r++; c = 0; i++; }
        else { c++; i = np_next(n, i); }
    }
}
static void np_ins(NP* n, const char* s, int len) {
    if (n->len + len >= NPMAX) { scpy(n->msg, "Limite de 8 KB atingido", sizeof n->msg); return; }
    memmove(n->buf + n->cur + len, n->buf + n->cur, n->len - n->cur);
    memcpy(n->buf + n->cur, s, len); n->len += len; n->cur += len; n->buf[n->len] = 0; n->dirty = 1; n->msg[0] = 0;
}
static void np_del(NP* n, int a, int b) {
    memmove(n->buf + a, n->buf + b, n->len - b); n->len -= b - a; n->cur = a; n->buf[n->len] = 0; n->dirty = 1;
}
static void np_read(NP* n, const char* path) {
    n->len = 0; n->buf[0] = 0; n->cur = 0; n->dirty = 0; n->scroll = 0;
    long fd = sc6(N_OPENAT, AT_FDCWD_, (long)path, 0, 0, 0, 0);
    if (fd < 0) { scpy(n->msg, "Nao foi possivel abrir o arquivo", sizeof n->msg); return; }
    long r;
    while (n->len < NPMAX - 1 && (r = sc(N_READ, fd, (long)n->buf + n->len, NPMAX - 1 - n->len, 0)) > 0) n->len += (int)r;
    if (n->len >= NPMAX - 1) scpy(n->msg, "Arquivo truncado em 8 KB", sizeof n->msg);
    sc(N_CLOSE, fd, 0, 0, 0); n->buf[n->len] = 0;
    for (int i = 0; i < n->len; i++) if (n->buf[i] == '\r') n->buf[i] = ' ';
}
static int np_save(NP* n) {
    if (!n->path[0]) {
        static u8 st[256]; char nm[40];
        for (int k = 0; k < 99; k++) {
            scpy(nm, "nota", sizeof nm); if (k) scati(nm, k + 1, sizeof nm); scat(nm, ".txt", sizeof nm);
            path_join(n->path, sizeof n->path, homedir, nm);
            if (sc(N_FSTATAT, AT_FDCWD_, (long)n->path, (long)st, 0) != 0) break;
        }
    }
    long fd = sc6(N_OPENAT, AT_FDCWD_, (long)n->path, 01101, 0644, 0, 0);
    if (fd < 0) { scpy(n->msg, "Erro ao salvar", sizeof n->msg); return -1; }
    long off = 0; while (off < n->len) { long r = sc(N_WRITE, fd, (long)n->buf + off, n->len - off, 0); if (r <= 0) break; off += r; }
    sc(N_CLOSE, fd, 0, 0, 0); n->dirty = 0; scpy(n->msg, "Salvo", sizeof n->msg);
    return 0;
}
static const char* base_name(const char* p) { const char* b = p; for (; *p; p++) if (*p == '/') b = p + 1; return b; }

static void np_draw(int wi, int cx, int cy, int cw, int ch) {
    NP* n = &nps[wins[wi].inst];
    fill(T.panel, cx, cy, cw, 15);
    btn(cx + 2, cy + 2, 34, 11, "Novo", A_NNEW, 0, wi, 0);
    btn(cx + 38, cy + 2, 40, 11, "Salvar", A_NSAVE, 0, wi, 0);
    clip_push(cx + 82, cy, cw - 84, 15);
    text(cx + 84, cy + 4, T.dim, n->path[0] ? n->path : "(sem titulo)"); clip_pop();
    int ty0 = cy + 16, ty1 = cy + ch - 12, lh = 10, rows = (ty1 - ty0 - 2) / lh; if (rows < 1) rows = 1;
    n->cols = (cw - 8) / 6; if (n->cols < 4) n->cols = 4;
    fill(T.field, cx, ty0, cw, ty1 - ty0);
    int crow, ccol; np_pos(n, n->cols, n->cur, &crow, &ccol);
    if (n->follow) { if (crow < n->scroll) n->scroll = crow; if (crow >= n->scroll + rows) n->scroll = crow - rows + 1; n->follow = 0; }
    if (n->scroll < 0) n->scroll = 0;
    n->tx = cx + 3; n->ty = ty0 + 1;
    clip_push(cx, ty0, cw, ty1 - ty0);
    int r = 0, c = 0, i = 0;
    for (;;) {
        u8 chh = i < n->len ? (u8)n->buf[i] : 0;
        if (i < n->len && chh != '\n' && c >= n->cols) { r++; c = 0; }
        if (i == n->cur && r >= n->scroll && r < n->scroll + rows) fill(T.accent, n->tx + c * 6, n->ty + (r - n->scroll) * lh, 1, 9);
        if (i >= n->len || r >= n->scroll + rows) break;
        if (chh == '\n') { r++; c = 0; i++; continue; }
        int nx = np_next(n, i);
        if (r >= n->scroll && chh != '\t' && chh != ' ') {
            char t[6]; int k = 0; for (int j = i; j < nx && k < 4; j++) t[k++] = n->buf[j]; t[k] = 0;
            text(n->tx + c * 6, n->ty + (r - n->scroll) * lh + 1, T.fg, t);
        }
        c++; i = nx;
    }
    reg(cx * z, ty0 * z, cw * z, (ty1 - ty0) * z, A_NPOS, 0, wi);
    clip_pop();
    fill(T.panel, cx, ty1, cw, 12);
    char s[96]; s[0] = 0;
    scat(s, "Ln ", sizeof s); scati(s, crow + 1, sizeof s); scat(s, ", Col ", sizeof s); scati(s, ccol + 1, sizeof s);
    scat(s, "   ", sizeof s); scati(s, n->len, sizeof s); scat(s, " bytes", sizeof s);
    if (n->dirty) scat(s, "  *", sizeof s);
    if (n->msg[0]) { scat(s, "  - ", sizeof s); scat(s, n->msg, sizeof s); }
    text(cx + 4, ty1 + 2, T.dim, s);
}
static void np_key(int wi, u32 k, int st) {
    NP* n = &nps[wins[wi].inst]; n->follow = 1;
    int row, col;
    if ((st & 4) && (k == 's' || k == 'S')) { np_save(n); return; }
    if (k == 0xff0d) np_ins(n, "\n", 1);
    else if (k == 0xff09) np_ins(n, "  ", 2);
    else if (k == 0xff08) { if (n->cur > 0) np_del(n, np_prev(n, n->cur), n->cur); }
    else if (k == 0xffff) { if (n->cur < n->len) np_del(n, n->cur, np_next(n, n->cur)); }
    else if (k == 0xff51) n->cur = np_prev(n, n->cur);
    else if (k == 0xff53) n->cur = np_next(n, n->cur);
    else if (k == 0xff52 || k == 0xff54) {
        np_pos(n, n->cols, n->cur, &row, &col);
        row += k == 0xff52 ? -1 : 1;
        if (row < 0) n->cur = 0; else n->cur = np_idx(n, n->cols, row, col);
    }
    else if (k == 0xff50) { np_pos(n, n->cols, n->cur, &row, &col); n->cur = np_idx(n, n->cols, row, 0); }
    else if (k == 0xff57) { np_pos(n, n->cols, n->cur, &row, &col); n->cur = np_idx(n, n->cols, row, 9999); }
    else if (k == 0xff55) n->scroll -= 6;
    else if (k == 0xff56) n->scroll += 6;
    else if ((k >= 32 && k < 127) || (k >= 0xa0 && k < 0x800)) { char e[4]; int m = enc8(k, e); np_ins(n, e, m); }
}
static int open_note(const char* path) {
    int s = -1; for (int i = 0; i < 3; i++) if (!nps[i].used) { s = i; break; }
    if (s < 0) return -1;
    NP* n = &nps[s]; n->used = 1; n->len = 0; n->cur = 0; n->scroll = 0; n->dirty = 0; n->msg[0] = 0; n->path[0] = 0; n->buf[0] = 0; n->follow = 1; n->cols = 30;
    int wi = win_new(AP_NOTE, s, 230, 150);
    if (wi < 0) { n->used = 0; return -1; }
    if (path && path[0]) { scpy(n->path, path, sizeof n->path); np_read(n, path); }
    return wi;
}

// ===================== Calculadora =====================
typedef struct { long acc; char in[20]; int hasin, err, fresh; char op; } Calc;
static Calc calc;
static long fx_parse(const char* s) {
    int neg = 0; if (*s == '-') { neg = 1; s++; }
    long ip = 0; while (*s >= '0' && *s <= '9') ip = ip * 10 + (*s++ - '0');
    long fr = 0; int nd = 0;
    if (*s == '.') { s++; while (*s >= '0' && *s <= '9' && nd < 3) { fr = fr * 10 + (*s++ - '0'); nd++; } }
    while (nd < 3) { fr *= 10; nd++; }
    long v = ip * 1000 + fr; return neg ? -v : v;
}
static void fx_fmt(long v, char* o, int cap) {
    o[0] = 0; if (v < 0) { scat(o, "-", cap); v = -v; }
    scati(o, v / 1000, cap);
    long f = v % 1000;
    if (f) { char t[6]; t[0] = '.'; t[1] = (char)('0' + f / 100); t[2] = (char)('0' + f / 10 % 10); t[3] = (char)('0' + f % 10); t[4] = 0; int k = 4; while (t[k - 1] == '0') k--; t[k] = 0; scat(o, t, cap); }
}
static long calc_apply(long a, long b, char op) {
    switch (op) {
    case '+': return a + b;
    case '-': return a - b;
    case '*': return a * b / 1000;
    case '/': if (!b) { calc.err = 1; return 0; } return a * 1000 / b;
    }
    return b;
}
static void calc_reset(void) { calc.acc = 0; calc.in[0] = 0; calc.hasin = 0; calc.err = 0; calc.fresh = 0; calc.op = 0; }
static void calc_key(int ch) {
    Calc* c = &calc;
    if (c->err) calc_reset();
    if ((ch >= '0' && ch <= '9') || ch == '.') {
        if (c->fresh) { calc_reset(); }
        if (!c->hasin) { c->in[0] = 0; c->hasin = 1; }
        int n = slen(c->in);
        if (ch == '.') {
            for (int i = 0; i < n; i++) if (c->in[i] == '.') return;
            if (n == 0 || (n == 1 && c->in[0] == '-')) scat(c->in, "0", sizeof c->in);
            scat(c->in, ".", sizeof c->in);
        } else if (n < 12) {
            if ((n == 1 && c->in[0] == '0') || (n == 2 && c->in[0] == '-' && c->in[1] == '0')) { c->in[n - 1] = (char)ch; }
            else { c->in[n] = (char)ch; c->in[n + 1] = 0; }
        }
    } else if (ch == '+' || ch == '-' || ch == '*' || ch == '/') {
        if (c->hasin) { long v = fx_parse(c->in); c->acc = c->op ? calc_apply(c->acc, v, c->op) : v; c->hasin = 0; c->in[0] = 0; }
        c->op = (char)ch; c->fresh = 0;
    } else if (ch == '=') {
        if (c->hasin) { long v = fx_parse(c->in); c->acc = c->op ? calc_apply(c->acc, v, c->op) : v; }
        c->hasin = 0; c->in[0] = 0; c->op = 0; c->fresh = 1;
    } else if (ch == 'C') calc_reset();
    else if (ch == '<') { if (c->hasin) { int n = slen(c->in); if (n) c->in[n - 1] = 0; if (!c->in[0]) c->hasin = 0; } }
    else if (ch == '~') {
        if (c->hasin) {
            if (c->in[0] == '-') memmove(c->in, c->in + 1, slen(c->in)); else if (slen(c->in) < 18) { memmove(c->in + 1, c->in, slen(c->in) + 1); c->in[0] = '-'; }
        } else c->acc = -c->acc;
    } else if (ch == '%') {
        if (c->hasin) { long v = fx_parse(c->in) / 100; fx_fmt(v, c->in, sizeof c->in); } else c->acc /= 100;
    }
}
static void calc_draw(int wi, int cx, int cy, int cw, int ch) {
    Calc* c = &calc;
    fill(T.bg, cx, cy, cw, ch);
    fill(T.line, cx + 3, cy + 3, cw - 6, 26); fill(T.field, cx + 4, cy + 4, cw - 8, 24);
    char d[40], h[40];
    if (c->err) scpy(d, "Erro", sizeof d); else if (c->hasin) scpy(d, c->in, sizeof d); else fx_fmt(c->acc, d, sizeof d);
    h[0] = 0; if (c->op && !c->err) { fx_fmt(c->acc, h, sizeof h); scat(h, " ", sizeof h); char o[2] = { c->op, 0 }; scat(h, o, sizeof h); }
    if (h[0]) rtext(cx + 6, cy + 6, cw - 12, T.dim, h);
    int big = tw(d) * 2 <= cw - 12;
    if (big) textp((cx + cw - 6) * z - tw(d) * 2 * z, (cy + 14) * z, 2 * z, T.fg, d); else rtext(cx + 6, cy + 17, cw - 12, T.fg, d);
    static const char* const lab[20] = { "C", "<-", "%", "/", "7", "8", "9", "x", "4", "5", "6", "-", "1", "2", "3", "+", "+/-", "0", ".", "=" };
    static const char key[20] = { 'C', '<', '%', '/', '7', '8', '9', '*', '4', '5', '6', '-', '1', '2', '3', '+', '~', '0', '.', '=' };
    int gy = cy + 33, gh = cy + ch - 3 - gy, bh = (gh - 3 * 4) / 5, bw = (cw - 6 - 3 * 3) / 4;
    if (bh < 8) bh = 8; if (bw < 10) bw = 10;
    for (int i = 0; i < 20; i++) {
        int r = i / 4, q = i % 4, k = key[i];
        int st = k == '=' ? 2 : 0;
        btn(cx + 3 + q * (bw + 3), gy + r * (bh + 3), bw, bh, lab[i], A_CKEY, k, wi, st);
    }
}
static void calc_kbd(u32 k) {
    if ((k >= '0' && k <= '9') || k == '.' || k == '+' || k == '-' || k == '*' || k == '/' || k == '%') calc_key((int)k);
    else if (k == ',') calc_key('.');
    else if (k == 'x' || k == 'X') calc_key('*');
    else if (k == '=' || k == 0xff0d) calc_key('=');
    else if (k == 0xff08) calc_key('<');
    else if (k == 'c' || k == 'C' || k == 0xff1b) calc_key('C');
}

// ===================== Configuracoes (Quartz Interface) =====================
static struct { int page, scroll, maxscroll; } S;
static void kv(int x, int y, const char* k, const char* v) { text(x, y, T.dim, k); text(x + 72, y, T.fg, v); }
static void set_draw(int wi, int cx, int cy, int cw, int ch) {
    static const char* const tabs[4] = { "Personalizar", "Tela", "Sistema", "Sobre" };
    fill(T.bg, cx, cy, cw, ch);
    fill(T.panel, cx, cy, cw, 16);
    int bx = cx + 2;
    for (int i = 0; i < 4; i++) { int bw = tw(tabs[i]) + 10; btn(bx, cy + 2, bw, 12, tabs[i], A_SPAGE, i, wi, S.page == i ? 2 : 0); bx += bw + 2; }
    clip_push(cx, cy + 17, cw, ch - 17);
    int x = cx + 8, y = cy + 22 - S.scroll, y0 = y;
    char b[80];
    if (S.page == 0) {
        text(x, y, T.dim, "Tema"); y += 10;
        btn(x, y, 60, 13, "Escuro", A_STHEME, 1, wi, cfg.dark ? 2 : 0); btn(x + 64, y, 60, 13, "Claro", A_STHEME, 0, wi, cfg.dark ? 0 : 2); y += 21;
        text(x, y, T.dim, "Cor de destaque"); y += 10;
        for (int i = 0; i < 8; i++) {
            int sx = x + i * 19;
            if (cfg.accent == i) frame(T.fg, sx - 2, y - 2, 18, 18); else if (over(sx, y, 15, 15)) frame(T.dim, sx - 1, y - 1, 16, 16);
            fill(accents[i], sx, y, 15, 15); reg(sx * z, y * z, 15 * z, 15 * z, A_SACC, i, wi);
        }
        y += 24;
        text(x, y, T.dim, "Plano de fundo"); y += 10;
        static const char* const wn[4] = { "Cristal", "Aurora", "Floresta", "Grade" };
        static const u32 wa[4] = { 0x0a0c20, 0x1a0b3d, 0x04200f, 0x12161c }, wb[4] = { 0x1a3a7a, 0xd9467a, 0x2e8b57, 0x2a303a };
        int sw = (cw - 16 - 12) / 4; if (sw < 38) sw = 38;
        for (int i = 0; i < 4; i++) {
            int sx = x + i * (sw + 4);
            for (int k = 0; k < 4; k++) fill(mix(wa[i], wb[i], k * 33), sx + 1, y + 1 + k * 4, sw - 2, 4);
            frame(cfg.wall == i ? T.accent : T.line, sx, y, sw, 18); if (cfg.wall == i) frame(T.accent, sx + 1, y + 1, sw - 2, 16);
            ctext(sx, y + 21, sw, T.fg, wn[i]); reg(sx * z, y * z, sw * z, 30 * z, A_SWALL, i, wi);
        }
        y += 36;
        text(x, y, T.dim, "Barra de tarefas"); y += 10;
        btn(x, y, 60, 13, "Embaixo", A_STB, 0, wi, cfg.tb_top ? 0 : 2); btn(x + 64, y, 60, 13, "No topo", A_STB, 1, wi, cfg.tb_top ? 2 : 0); y += 21;
        text(x, y, T.dim, "Abrir icones"); y += 10;
        btn(x, y, 60, 13, "Um clique", A_SCLICK, 1, wi, cfg.one_click ? 2 : 0); btn(x + 64, y, 66, 13, "Dois cliques", A_SCLICK, 0, wi, cfg.one_click ? 0 : 2); y += 20;
    } else if (S.page == 1) {
        text(x, y, T.dim, "Escala da interface"); y += 10;
        btn(x, y, 16, 13, "-", A_SSCALE, -1, wi, 0);
        b[0] = 0; if (!cfg.scale) scpy(b, "Automática", sizeof b); else { scat(b, cfg.scale > 0 ? "+" : "", sizeof b); scati(b, cfg.scale, sizeof b); }
        ctext(x + 18, y + 3, 70, T.fg, b);
        btn(x + 90, y, 16, 13, "+", A_SSCALE, 1, wi, 0); y += 20;
        b[0] = 0; scat(b, "Zoom atual: ", sizeof b); scati(b, z, sizeof b); scat(b, "x", sizeof b); text(x, y, T.dim, b); y += 14;
        text(x, y, T.dim, "Relógio"); y += 10;
        btn(x, y, 60, 13, "24 horas", A_SCLK, 1, wi, cfg.clock24 ? 2 : 0); btn(x + 64, y, 60, 13, "12 horas", A_SCLK, 0, wi, cfg.clock24 ? 0 : 2); y += 21;
        text(x, y, T.dim, "Fuso horário"); y += 10;
        btn(x, y, 16, 13, "-", A_SUTC, -1, wi, 0);
        b[0] = 0; scat(b, "UTC", sizeof b); if (cfg.utc >= 0) scat(b, "+", sizeof b); scati(b, cfg.utc, sizeof b);
        ctext(x + 18, y + 3, 70, T.fg, b);
        btn(x + 90, y, 16, 13, "+", A_SUTC, 1, wi, 0); y += 20;
        char t[16], d[16]; clock_str(t, d); b[0] = 0; scat(b, "Agora: ", sizeof b); scat(b, d, sizeof b); scat(b, "  ", sizeof b); scat(b, t, sizeof b);
        text(x, y, T.fg, b); y += 14;
        b[0] = 0; scat(b, "Resolução: ", sizeof b); scati(b, W, sizeof b); scat(b, " x ", sizeof b); scati(b, H, sizeof b); scat(b, " px", sizeof b);
        text(x, y, T.dim, b); y += 12;
        text(x, y, T.dim, "As opções são salvas automaticamente."); y += 10;
    } else if (S.page == 2) {
        char un[390]; for (int i = 0; i < 390; i++) un[i] = 0;
        long si[16]; for (int i = 0; i < 16; i++) si[i] = 0;
        sc(N_UNAME, (long)un, 0, 0, 0);
        int sir = (int)sc(N_SYSINFO, (long)si, 0, 0, 0);
        kv(x, y, "Quartz OS", "Quartz Desktop " QZ_VERSION); y += 11;
        b[0] = 0; scpy(b, un, 40); scat(b, " ", sizeof b); scat(b, un + 130, 60); kv(x, y, "Kernel", b); y += 11;
        kv(x, y, "Arquitetura", un + 260); y += 11;
        kv(x, y, "Host", un + 65); y += 11;
        kv(x, y, "Usuário", "root"); y += 11;
        b[0] = 0; scati(b, W, sizeof b); scat(b, "x", sizeof b); scati(b, H, sizeof b); scat(b, "  (X11 ", sizeof b); scat(b, dispenv[0] ? dispenv : "?", sizeof b); scat(b, ")", sizeof b);
        kv(x, y, "Tela", b); y += 11;
        if (sir == 0) {
            u32 unit = *(u32*)((u8*)si + 104); if (!unit) unit = 1;
            unsigned long tot = (unsigned long)si[4] * unit / 1048576, fr = (unsigned long)si[5] * unit / 1048576;
            b[0] = 0; scati(b, (long)(tot - fr), sizeof b); scat(b, " / ", sizeof b); scati(b, (long)tot, sizeof b); scat(b, " MB em uso", sizeof b);
            kv(x, y, "Memória", b); y += 11;
            b[0] = 0; long up = si[0]; scati(b, up / 3600, sizeof b); scat(b, " h ", sizeof b); scati(b, up / 60 % 60, sizeof b); scat(b, " min", sizeof b);
            kv(x, y, "Atividade", b); y += 11;
        }
        kv(x, y, "Pasta atual", cwd); y += 11;
        kv(x, y, "Raiz do SO", fsroot); y += 11;
    } else {
        int s = 22 * z; icon(IC_LOGO, (cx + (cw - 22) / 2) * z, y * z, s); y += 26;
        ctext(cx, y, cw, T.fg, "QUARTZ OS " QZ_VERSION); y += 11;
        ctext(cx, y, cw, T.accent, "Quartz Desktop - Quartz Interface"); y += 14;
        ctext(cx, y, cw, T.dim, "Interface X11 sem libc, desenhada à mão."); y += 10;
        ctext(cx, y, cw, T.dim, "Base: kernelbox-quartz"); y += 10;
        ctext(cx, y, cw, T.dim, "Licença GPLv3"); y += 16;
        text(x, y, T.fg, "Atalhos"); y += 11;
        text(x, y, T.dim, "Super        Menu Quartz"); y += 10;
        text(x, y, T.dim, "Ctrl+Alt+T   Novo terminal"); y += 10;
        text(x, y, T.dim, "Alt+Tab      Alternar janela"); y += 10;
        text(x, y, T.dim, "Alt+F4       Fechar janela"); y += 10;
        text(x, y, T.dim, "Botão direito na área de trabalho"); y += 10;
    }
    S.maxscroll = (y - y0) + 12 - (ch - 22); if (S.maxscroll < 0) S.maxscroll = 0;
    if (S.scroll > S.maxscroll) S.scroll = S.maxscroll;
    clip_pop();
}

// ===================== despacho dos aplicativos =====================
static void app_draw(int wi, int cx, int cy, int cw, int ch) {
    switch (wins[wi].app) {
    case AP_TERM: term_draw(wi, cx, cy, cw, ch); break;
    case AP_FILES: fm_draw(wi, cx, cy, cw, ch); break;
    case AP_NOTE: np_draw(wi, cx, cy, cw, ch); break;
    case AP_CALC: calc_draw(wi, cx, cy, cw, ch); break;
    case AP_SET: set_draw(wi, cx, cy, cw, ch); break;
    }
}
static void win_title(const Win* w, char* o, int cap) {
    o[0] = 0;
    switch (w->app) {
    case AP_FILES: scpy(o, fms[w->inst].path, cap); break;
    case AP_NOTE: { NP* n = &nps[w->inst]; scpy(o, n->path[0] ? base_name(n->path) : "Sem título", cap); if (n->dirty) scat(o, " *", cap); break; }
    default: scpy(o, app_name[w->app], cap);
    }
}
static void win_close(int i) {
    Win* w = &wins[i];
    if (w->app == AP_TERM) terms[w->inst].used = 0;
    else if (w->app == AP_FILES) fms[w->inst].used = 0;
    else if (w->app == AP_NOTE) nps[w->inst].used = 0;
    w->used = 0;
    int k = 0; for (; k < nz; k++) if (zord[k] == i) break;
    for (; k < nz - 1; k++) zord[k] = zord[k + 1];
    if (nz) nz--;
    if (focus == i) focus_top();
    dirty = 1;
}
static void request_close(int i) {
    if (wins[i].app == AP_NOTE && nps[wins[i].inst].dirty) {
        dlg = 3; dlg_arg = i; menu = 0; scpy(dlg_name, nps[wins[i].inst].path[0] ? base_name(nps[wins[i].inst].path) : "Sem título", sizeof dlg_name);
    } else win_close(i);
    dirty = 1;
}
static int launch(int app) {
    int s = -1;
    if (app == AP_CALC || app == AP_SET) {
        for (int i = 0; i < MAXW; i++) if (wins[i].used && wins[i].app == app) { win_focus(i); return i; }
    }
    switch (app) {
    case AP_TERM: {
        for (int i = 0; i < 3; i++) if (!terms[i].used) { s = i; break; }
        if (s < 0) return -1;
        Term* t = &terms[s]; t->used = 1; t->total = 0; t->len = 0; t->col = 0; t->scroll = 0; t->closeme = 0; t->input[0] = 0; t->last[0] = 0; t->cols = 40;
        t_say(t, "Quartz Desktop - terminal (digite help)");
        int wi = win_new(AP_TERM, s, 250, 150); if (wi < 0) t->used = 0; return wi;
    }
    case AP_FILES: {
        for (int i = 0; i < 3; i++) if (!fms[i].used) { s = i; break; }
        if (s < 0) return -1;
        FM* f = &fms[s]; f->used = 1; scpy(f->path, homedir[0] ? homedir : cwd, sizeof f->path); fm_load(f);
        int wi = win_new(AP_FILES, s, 255, 165); if (wi < 0) f->used = 0; return wi;
    }
    case AP_NOTE: return open_note(0);
    case AP_CALC: calc_reset(); return win_new(AP_CALC, 0, 134, 150);
    case AP_SET: S.page = 0; S.scroll = 0; return win_new(AP_SET, 0, 250, 175);
    }
    return -1;
}

// ===================== area de trabalho =====================
static void grad(u32 a, u32 b) {
    int n = 32;
    for (int i = 0; i < n; i++) { int y0 = H * i / n, y1 = H * (i + 1) / n; fillp(mix(a, b, i * 100 / (n - 1)), 0, y0, W, y1 - y0 + 1); }
}
static void wallpaper(void) {
    switch (cfg.wall) {
    case 0: {
        grad(0x0a0c20, 0x1a3a7a);
        int s = (W < H ? W : H) / 4, cy = (ay0() + ay1()) * z / 2 - s / 2 - 8 * z;
        icon(IC_LOGO, W / 2 - s / 2, cy, s);
        const char* t = "QUARTZ OS"; textp(W / 2 - ulen(t) * 6 * 2 * z / 2, cy + s + 8 * z, 2 * z, 0xffffff, t);
        break;
    }
    case 1: grad(0x1a0b3d, 0xd9467a); break;
    case 2: grad(0x04200f, 0x2e8b57); break;
    default: {
        fillp(cfg.dark ? 0x12161c : 0xdde4ec, 0, 0, W, H);
        u32 g = cfg.dark ? 0x1a2028 : 0xcdd6e0;
        for (int x = 0; x < LW; x += 16) fill(g, x, 0, 1, LH);
        for (int y = 0; y < LH; y += 16) fill(g, 0, y, LW, 1);
        fill(T.accent, 0, 0, LW, 1);
    }
    }
}
static const int desk_apps[5] = { AP_TERM, AP_FILES, AP_NOTE, AP_CALC, AP_SET };
static const char* const desk_lbl[5] = { "Terminal", "Arquivos", "Notas", "Calc.", "Config." };
static void desk_icons(void) {
    int cw = 54, chh = 50, x = 4, y = ay0() + 4;
    int lightbg = cfg.wall == 3 && !cfg.dark;
    for (int i = 0; i < 5; i++) {
        if (y + chh > ay1()) { y = ay0() + 4; x += cw; }
        int sl = sel_icon == i, hv = over(x, y, cw - 2, chh - 2);
        if (sl) { fill(T.accent, x, y, cw - 2, chh - 2); fill(mix(T.accent, 0, 55), x + 1, y + 1, cw - 4, chh - 4); }
        else if (hv) frame(lightbg ? T.dim : 0xcfd8e6, x, y, cw - 2, chh - 2);
        icon(desk_apps[i], (x + 11) * z, (y + 4) * z, 30 * z);
        if (!lightbg) ctext(x + 1, y + 38, cw - 2, 0x000000, desk_lbl[i]);
        ctext(x, y + 37, cw - 2, lightbg ? 0x1d232b : 0xffffff, desk_lbl[i]);
        reg(x * z, y * z, (cw - 2) * z, (chh - 2) * z, A_ICON, i, -1);
        y += chh;
    }
}

// ===================== janelas: moldura =====================
static void draw_win(int i) {
    Win* w = &wins[i]; int act = i == focus;
    int x = w->x, y = w->y, ww = w->w, hh = w->h;
    fill(act ? T.accent : T.line, x, y, ww, hh); fill(T.bg, x + 1, y + 1, ww - 2, hh - 2);
    fill(act ? T.accent : T.panel2, x + 1, y + 1, ww - 2, TH - 1);
    reg(x * z, y * z, ww * z, hh * z, A_WFOCUS, 0, i);
    u32 tfg = act ? 0xffffff : T.dim;
    icon(w->app, (x + 3) * z, (y + 2) * z, 10 * z);
    char tt[260]; win_title(w, tt, sizeof tt);
    clip_lu(x + 15, y + 1, ww - 15 - 48, TH - 1); text(x + 16, y + 4, tfg, tt); clip_all();
    reg((x + 1) * z, (y + 1) * z, (ww - 2 - 48) * z, (TH - 1) * z, A_WTITLE, 0, i);
    int bx = x + ww - 1 - 48;
    for (int b = 0; b < 3; b++) {
        int xx = bx + b * 16, hv = over(xx, y + 1, 16, TH - 1);
        if (hv) fill(b == 2 ? 0xe05555 : mix(act ? T.accent : T.panel2, 0xffffff, 25), xx, y + 1, 16, TH - 1);
        u32 gcol = (b == 2 && hv) ? 0xffffff : tfg;
        if (b == 0) fill(gcol, xx + 5, y + 8, 6, 1);
        else if (b == 1) {
            if (w->max) { frame(gcol, xx + 5, y + 5, 5, 5); fill(gcol, xx + 7, y + 3, 4, 1); fill(gcol, xx + 10, y + 3, 1, 5); }
            else frame(gcol, xx + 5, y + 4, 6, 6);
        } else for (int k = 0; k < 6; k++) { fill(gcol, xx + 5 + k, y + 4 + k, 1, 1); fill(gcol, xx + 10 - k, y + 4 + k, 1, 1); }
        reg(xx * z, (y + 1) * z, 16 * z, (TH - 1) * z, A_WMIN + b, 0, i);
    }
    int cx, cy, cw, ch; win_cont(w, &cx, &cy, &cw, &ch);
    clip_lu(cx, cy, cw, ch); app_draw(i, cx, cy, cw, ch); clip_all();
    if (!w->max) {
        for (int k = 0; k < 3; k++) fill(act ? T.accent : T.dim, x + ww - 3 - k * 3, y + hh - 3, 1, 1), fill(act ? T.accent : T.dim, x + ww - 3, y + hh - 3 - k * 3, 1, 1);
        reg((x + ww - 8) * z, (y + hh - 8) * z, 8 * z, 8 * z, A_WGRIP, 0, i);
    }
}

// ===================== barra de tarefas, Menu Quartz, contexto, dialogo =====================
static int tby(void) { return cfg.tb_top ? 0 : LH - TBH; }
static void draw_taskbar(void) {
    int ty = tby();
    fill(T.tb, 0, ty, LW, TBH); fill(T.line, 0, cfg.tb_top ? TBH - 1 : ty, LW, 1);
    int sw = 58, shv = over(2, ty + 2, sw, TBH - 4);
    fill(menu == 1 ? T.accent : shv ? T.hover : T.panel, 2, ty + 3, sw, TBH - 6);
    icon(IC_LOGO, 6 * z, (ty + 5) * z, 12 * z);
    text(21, ty + 7, menu == 1 ? 0xffffff : T.fg, "Quartz");
    reg(2 * z, (ty + 2) * z, sw * z, (TBH - 4) * z, A_START, 0, -1);
    // bandeja: relogio + mostrar area de trabalho
    int trw = 62, trx = LW - 6 - trw;
    char t[16], d[16]; clock_str(t, d);
    ctext(trx, ty + 3, trw, T.fg, t); ctext(trx, ty + 12, trw, T.dim, d);
    fill(T.line, LW - 6, ty + 3, 1, TBH - 6); fill(shv ? T.hover : T.panel, LW - 5, ty + 3, 4, TBH - 6);
    reg((LW - 6) * z, ty * z, 6 * z, TBH * z, A_SHOWDESK, 0, -1);
    // botoes das janelas (ordem de abertura)
    int order[MAXW], n = 0;
    for (int i = 0; i < MAXW; i++) if (wins[i].used) order[n++] = i;
    for (int a = 1; a < n; a++) { int v = order[a], b = a - 1; while (b >= 0 && wins[order[b]].seq > wins[v].seq) { order[b + 1] = order[b]; b--; } order[b + 1] = v; }
    int x0 = 2 + sw + 6, x1 = trx - 4;
    if (n) {
        int bw = (x1 - x0) / n - 2; if (bw > 84) bw = 84; if (bw < 22) bw = 22;
        for (int k = 0; k < n; k++) {
            int i = order[k], x = x0 + k * (bw + 2), actv = i == focus && !wins[i].min, hv = over(x, ty + 2, bw, TBH - 4);
            if (x + bw > x1 + 4) break;
            fill(actv ? T.panel2 : hv ? T.panel : T.tb, x, ty + 2, bw, TBH - 4);
            fill(actv ? T.accent : T.dim, x + 2, cfg.tb_top ? ty + TBH - 4 : ty + TBH - 4, bw - 4, actv ? 2 : 1);
            icon(wins[i].app, (x + 3) * z, (ty + 5) * z, 11 * z);
            char tt[260]; win_title(&wins[i], tt, sizeof tt);
            clip_push(x + 16, ty + 2, bw - 18, TBH - 4); text(x + 17, ty + 7, wins[i].min ? T.dim : T.fg, tt); clip_pop();
            reg(x * z, (ty + 2) * z, bw * z, (TBH - 4) * z, A_TASK, i, -1);
        }
    }
}
static const char* const mnames[6] = { "Terminal", "Arquivos", "Bloco de Notas", "Calculadora", "Configurações", "Sobre o Quartz" };
static void draw_start(void) {
    int W_ = 128, rh = 16, need;
    need = 22 + 6 * rh + 7 + 2 * rh + 4;
    if (need > ay1() - ay0()) { rh = 12; need = 22 + 6 * rh + 7 + 2 * rh + 4; }
    int x = 1, y = cfg.tb_top ? TBH : ay1() - need;
    fill(T.line, x, y, W_, need); fill(T.menu, x + 1, y + 1, W_ - 2, need - 2);
    fill(T.accent, x + 1, y + 1, W_ - 2, 21);
    icon(IC_LOGO, (x + 5) * z, (y + 4) * z, 14 * z);
    text(x + 24, y + 5, 0xffffff, "root"); text(x + 24, y + 13, mix(T.accent, 0xffffff, 70), "Quartz OS " QZ_VERSION);
    reg(x * z, y * z, W_ * z, need * z, A_CTX, -1, -1);
    for (int i = 0; i < 6; i++) {
        int iy = y + 22 + i * rh;
        if (over(x + 1, iy, W_ - 2, rh)) fill(T.hover, x + 1, iy, W_ - 2, rh);
        icon(i < 5 ? i : IC_INFO, (x + 5) * z, (iy + (rh - 12) / 2) * z, 12 * z);
        text(x + 22, iy + (rh - 7) / 2, T.fg, mnames[i]);
        reg((x + 1) * z, iy * z, (W_ - 2) * z, rh * z, A_MAPP, i, -1);
    }
    int sy = y + 22 + 6 * rh + 3; fill(T.line, x + 6, sy, W_ - 12, 1);
    for (int i = 0; i < 2; i++) {
        int iy = sy + 4 + i * rh;
        if (over(x + 1, iy, W_ - 2, rh)) fill(T.hover, x + 1, iy, W_ - 2, rh);
        icon(i ? IC_POWER : IC_EXIT, (x + 5) * z, (iy + (rh - 12) / 2) * z, 12 * z);
        text(x + 22, iy + (rh - 7) / 2, T.fg, i ? "Desligar" : "Sair para o shell");
        reg((x + 1) * z, iy * z, (W_ - 2) * z, rh * z, i ? A_MOFF : A_MEXIT, 0, -1);
    }
}
static const char* const cnames[5] = { "Novo terminal", "Arquivos", "Personalizar", "Configurações de tela", "Atualizar" };
static const char* const fcn[6] = { "Abrir", "Renomear", "Copiar", "Recortar", "Colar", "Apagar" };
static const int fca[6] = { A_FROW, A_FREN, A_FCOPY, A_FCUT, A_FPASTE, A_FDEL };
static const char* const dcn[4] = { "Colar", "Nova pasta", "Novo arquivo", "Atualizar" };
static const int dca[4] = { A_FPASTE, A_FNEW, A_FFILE, A_FREF };
static void draw_ctx(void) {
    int n = ctx_kind == 1 ? 6 : ctx_kind == 2 ? 4 : 5;
    const char* const* nm = ctx_kind == 1 ? fcn : ctx_kind == 2 ? dcn : cnames;
    int w = 140, rh = 13, h = n * rh + 4, x = ctx_x, y = ctx_y;
    if (x + w > LW) x = LW - w; if (y + h > ay1()) y = ay1() - h; if (x < 0) x = 0; if (y < ay0()) y = ay0();
    fill(T.line, x, y, w, h); fill(T.menu, x + 1, y + 1, w - 2, h - 2);
    for (int i = 0; i < n; i++) {
        int iy = y + 2 + i * rh;
        if (over(x + 1, iy, w - 2, rh)) fill(T.hover, x + 1, iy, w - 2, rh);
        text(x + 8, iy + 3, T.fg, nm[i]);
        reg((x + 1) * z, iy * z, (w - 2) * z, rh * z, ctx_kind ? A_FCTX : A_CTX, i, -1);
    }
}
static void draw_dlg(void) {
    modal0 = nhits;
    int w = LW - 12 < 214 ? LW - 12 : 214, h = 66, x = (LW - w) / 2, y = (LH - h) / 2;
    const char *tl = "Quartz", *m1 = "", *b1 = "Cancelar", *b2 = "OK"; int danger = 0;
    char m2[80]; m2[0] = 0;
    if (dlg == 1) { tl = "Desligar"; m1 = "Encerrar o Quartz OS agora?"; b2 = "Desligar"; danger = 1; }
    else if (dlg == 2) { tl = "Excluir"; m1 = "Excluir este item?"; scpy(m2, dlg_name, sizeof m2); b2 = "Excluir"; danger = 1; }
    else if (dlg == 4) { tl = "Renomear"; m1 = "Novo nome:"; scpy(m2, dlg_name, sizeof m2); scat(m2, "_", sizeof m2); }
    else { tl = "Bloco de Notas"; m1 = "Salvar alterações em:"; scpy(m2, dlg_name, sizeof m2); b1 = "Descartar"; b2 = "Salvar"; }
    fill(0x000000, x + 2, y + 2, w, h); fill(T.accent, x, y, w, h); fill(T.bg, x + 1, y + 1, w - 2, h - 2);
    text(x + 6, y + 4, 0xffffff, tl); fill(T.accent, x + 1, y + 1, w - 2, 14);
    text(x + 6, y + 4, 0xffffff, tl);
    text(x + 8, y + 22, T.fg, m1); clip_push(x + 8, y + 31, w - 16, 10); text(x + 8, y + 32, dlg == 4 ? T.fg : T.dim, m2); clip_pop();
    int bw = 56, by = y + h - 17;
    btn(x + w - 6 - bw, by, bw, 13, b2, A_DOK, 0, -1, danger ? 4 : 2);
    btn(x + w - 6 - 2 * bw - 4, by, bw, 13, b1, A_DNO, 0, -1, 0);
    if (dlg == 3) btn(x + 6, by, 44, 13, "Voltar", A_DNO + 100, 0, -1, 0);
}

// ===================== quadro completo =====================
static int cur_on, curx, cury;
static u8 evq[64][32]; static int evn;
// ---- xframe: quadros sem piscar e sincronizados com o servidor ----
// 1) o quadro (com o cursor) vai para a janela em UMA copia por regiao, sem estados intermediarios;
// 2) a janela nao tem fundo (o servidor nunca a "limpa" sozinho);
// 3) depois de cada quadro espera o servidor terminar (xsync), sem acumular quadros.
static int own_cursor = 1, xerr;
static void xsync(void) {
    u32 q[1] = { 43 | 1 << 16 }; wr(q, 4);                    // GetInputFocus: ida e volta
    for (;;) {
        u8 h[32];
        if (rd(h, 32)) return;
        if (h[0] == 1) return;                                // resposta chegou
        if (h[0] == 0) { xerr = 1; continue; }                // erro: guarda
        if (evn && (h[0] & 0x7f) == 6 && (evq[evn - 1][0] & 0x7f) == 6) { memcpy(evq[evn - 1], h, 32); continue; }  // junta movimentos
        if (evn < 64) { memcpy(evq[evn], h, 32); evn++; }
    }
}
// ---- cursor proprio ----
// O cursor do X11 fica INVISIVEL (cursor 1x1 sem pixels) e o Quartz desenha a sua seta.
// Sem piscar: a seta e desenhada no buffer (pix) so por um instante; a area (quadro novo,
// cursor antigo apagado e cursor novo) vai para a janela numa unica copia por regiao,
// e depois o que estava no buffer e restaurado. A janela nunca mostra um estado intermediario.
// Se o servidor recusar o cursor invisivel, mantem a seta do sistema (left_ptr).
#define CUR_COLS 12
#define CUR_ROWS 18
static const char* const cur_bmp[CUR_ROWS] = {      // '#' contorno, '.' preenchimento
    "#           ",
    "##          ",
    "#.#         ",
    "#..#        ",
    "#...#       ",
    "#....#      ",
    "#.....#     ",
    "#......#    ",
    "#.......#   ",
    "#........#  ",
    "#.........# ",
    "#......#####",
    "#...#..#    ",
    "#..# #..#   ",
    "#.#  #..#   ",
    "##    #..#  ",
    "#     #..#  ",
    "       ##   ",
};
#define CUR_MAXR 64
static u16 cr_blk[CUR_MAXR][4], cr_wht[CUR_MAXR][4];
static int n_blk, n_wht, cur_z, cur_depth, curw, curh;
static u32 cpix, cgc;                                         // pixmap de apoio e GC do cursor

static void setup_cursor(void) {
    cpix = idbase + 6; cgc = idbase + 7;
    u32 src = idbase + 8, sgc = idbase + 9, cur = idbase + 5;
    u32 mkc[6] = { 55 | 6 << 16, cgc, win, 0x10004, 0, 0 };
    u32 pm[4] = { 53 | 1u << 8 | 4 << 16, src, win, 1 | 1 << 16 };        // pixmap 1x1, 1 bit
    u32 g1[5] = { 55 | 5 << 16, sgc, src, 4, 0 };                         // fg = 0
    u32 pf[5] = { 70 | 5 << 16, src, sgc, 0, 1 | 1 << 16 };               // pinta o pixel com 0
    u32 cc[8] = { 93 | 8 << 16, cur, src, src, 0, 0, 0, 0 };              // fonte = mascara = vazio
    u32 fg_[2] = { 60 | 2 << 16, sgc }, fp_[2] = { 54 | 2 << 16, src };
    u32 ch[4] = { 2 | 4 << 16, win, 0x4000, cur };
    xerr = 0;
    wr(mkc, 24); wr(pm, 16); wr(g1, 20); wr(pf, 20); wr(cc, 32); wr(fg_, 8); wr(fp_, 8); wr(ch, 16);
    xsync();
    if (!xerr) { own_cursor = 1; return; }
    // o servidor recusou: usa a seta do sistema (fonte "cursor", glifo left_ptr)
    u32 font = idbase + 4;
    u32 of[5] = { 45 | 5 << 16, font, 6, 'c' | 'u' << 8 | 'r' << 16 | (u32)'s' << 24, 'o' | 'r' << 8 };
    u32 gc_[8] = { 94 | 8 << 16, cur, font, font, 68 | 69u << 16, 0, 0xffffu << 16, 0xffffu | 0xffffu << 16 };
    xerr = 0; wr(of, 20); wr(gc_, 32); wr(ch, 16); xsync();
    own_cursor = xerr ? 1 : 0;
}
// (re)cria o pixmap de apoio e os retangulos da seta quando a escala (z) ou a profundidade mudam
static void cur_prepare(void) {
    if (cur_z == z && cur_depth == depth) return;
    if (cur_z) { u32 f[2] = { 54 | 2 << 16, cpix }; wr(f, 8); }
    u32 mp[4] = { 53 | (u32)depth << 8 | 4 << 16, cpix, win, (u32)(CUR_COLS * z) | (u32)(CUR_ROWS * z) << 16 };
    wr(mp, 16);
    n_blk = n_wht = 0;
    for (int r = 0; r < CUR_ROWS; r++) {
        const char* s = cur_bmp[r];
        for (int c = 0; s[c]; ) {
            char k = s[c]; int e = c;
            while (s[e] == k) e++;
            if (k == '#' && n_blk < CUR_MAXR) { u16* q = cr_blk[n_blk++]; q[0] = (u16)(c * z); q[1] = (u16)(r * z); q[2] = (u16)((e - c) * z); q[3] = (u16)z; }
            if (k == '.' && n_wht < CUR_MAXR) { u16* q = cr_wht[n_wht++]; q[0] = (u16)(c * z); q[1] = (u16)(r * z); q[2] = (u16)((e - c) * z); q[3] = (u16)z; }
            c = e;
        }
    }
    cur_z = z; cur_depth = depth;
}

typedef struct { int x0, y0, x1, y1; } Rc;
static Rc rc_clamp(Rc r) {
    if (r.x0 < 0) r.x0 = 0; if (r.y0 < 0) r.y0 = 0;
    if (r.x1 > W) r.x1 = W; if (r.y1 > H) r.y1 = H;
    return r;
}
static int rc_ok(Rc r) { return r.x1 > r.x0 && r.y1 > r.y0; }
static int rc_touch(Rc a, Rc b) { return a.x0 <= b.x1 && b.x0 <= a.x1 && a.y0 <= b.y1 && b.y0 <= a.y1; }

static u32 cq[512]; static int cqn;                           // pedidos montados e enviados de uma vez
static void cq_put(const u32* p, int n) { for (int i = 0; i < n && cqn < 512; i++) cq[cqn++] = p[i]; }
static void cq_copy(u32 s, u32 d, int sx, int sy, int dx, int dy, int w, int h) {
    u32 q[7] = { 62 | 7 << 16, s, d, gc, (u32)(u16)sx | (u32)(u16)sy << 16, (u32)(u16)dx | (u32)(u16)dy << 16, (u32)w | (u32)h << 16 };
    cq_put(q, 7);
}
static void cq_rects(u32 col, u16 (*r)[4], int n, int ox, int oy) {
    u32 g[4] = { 56 | 4 << 16, cgc, 4, px(col) }; cq_put(g, 4);
    u32 h[3] = { 70 | (u32)(3 + 2 * n) << 16, pix, cgc }; cq_put(h, 3);
    for (int i = 0; i < n; i++) {
        u32 a[2] = { (u32)(u16)(r[i][0] + ox) | (u32)(u16)(r[i][1] + oy) << 16, (u32)r[i][2] | (u32)r[i][3] << 16 };
        cq_put(a, 2);
    }
}

// Envia para a janela a regiao (x0,y0)-(x1,y1) do buffer, junto com o cursor.
// Regiao vazia (0,0,0,0) = so atualiza o cursor.
static void present_rect(int x0, int y0, int x1, int y1) {
    flush();
    int show = own_cursor && mx >= 0;
    Rc rs[3]; int n = 0;
    Rc r = { x0, y0, x1, y1 }; r = rc_clamp(r);
    if (rc_ok(r)) rs[n++] = r;
    Rc nb = { mx, my, mx + CUR_COLS * z, my + CUR_ROWS * z }; nb = rc_clamp(nb);
    int nbok = show && rc_ok(nb);
    if (nbok) rs[n++] = nb;
    if (cur_on) { Rc ob = { curx, cury, curx + curw, cury + curh }; ob = rc_clamp(ob); if (rc_ok(ob)) rs[n++] = ob; }
    for (int i = 0; i < n; i++)                               // junta regioes que se tocam: cada pixel vai uma vez so
        for (int j = i + 1; j < n; ) {
            if (rc_touch(rs[i], rs[j])) {
                if (rs[j].x0 < rs[i].x0) rs[i].x0 = rs[j].x0; if (rs[j].y0 < rs[i].y0) rs[i].y0 = rs[j].y0;
                if (rs[j].x1 > rs[i].x1) rs[i].x1 = rs[j].x1; if (rs[j].y1 > rs[i].y1) rs[i].y1 = rs[j].y1;
                rs[j] = rs[--n]; j = i + 1;
            } else j++;
        }
    cqn = 0;
    if (nbok) {
        cur_prepare();
        cq_copy(pix, cpix, nb.x0, nb.y0, nb.x0 - mx, nb.y0 - my, nb.x1 - nb.x0, nb.y1 - nb.y0);   // guarda o que a seta cobre
        cq_rects(0x000000, cr_blk, n_blk, mx, my);
        cq_rects(0xffffff, cr_wht, n_wht, mx, my);
    }
    for (int i = 0; i < n; i++) cq_copy(pix, win, rs[i].x0, rs[i].y0, rs[i].x0, rs[i].y0, rs[i].x1 - rs[i].x0, rs[i].y1 - rs[i].y0);
    if (nbok) cq_copy(cpix, pix, nb.x0 - mx, nb.y0 - my, nb.x0, nb.y0, nb.x1 - nb.x0, nb.y1 - nb.y0);   // buffer volta ao normal
    if (cqn) wr(cq, 4 * cqn);
    cur_on = show; curx = mx; cury = my; curw = CUR_COLS * z; curh = CUR_ROWS * z;
    xsync();
}
static void present(void) { present_rect(0, 0, W, H); }
static int hov_i = -1;
static void draw_all(void) {
    int part = !dirty && dpart;                  // so mudou o destaque do mouse: refaz so aquela area
    if (part) { fcx0 = dx0 < 0 ? 0 : dx0; fcy0 = dy0 < 0 ? 0 : dy0; fcx1 = dx1 > W ? W : dx1; fcy1 = dy1 > H ? H : dy1; frozen = 1; }
    else { fcx0 = 0; fcy0 = 0; fcx1 = W; fcy1 = H; frozen = 0; nhits = 0; }
    dpart = 0;
    flush(); dst = pix; ggc = gc; modal0 = 0; clip_all();
    wallpaper();
    reg(0, 0, W, H, A_DESK, 0, -1);
    desk_icons();
    for (int k = 0; k < nz; k++) { int i = zord[k]; if (wins[i].used && !wins[i].min) draw_win(i); }
    draw_taskbar();
    if (menu == 1) draw_start(); else if (menu == 2) draw_ctx();
    if (dlg) draw_dlg();
    present_rect(fcx0, fcy0, fcx1, fcy1);
    frozen = 0; fcx0 = 0; fcy0 = 0; fcx1 = W; fcy1 = H; clip_all();
    hov_i = find_hit(mx, my);
}

// ===================== entrada =====================
static u32 keysym(const u8* e) {
    int kc = e[1];
    if (!per || kc < minkc || kc > maxkc) return 0;
    u32 base = (u32)(kc - minkc) * per;
    if (base + 1 >= sizeof(keys) / 4) return 0;
    u32 k = keys[base]; int st = *(u16*)(e + 28);
    if ((st & 1) && per > 1 && keys[base + 1]) k = keys[base + 1];
    else if (k >= 'a' && k <= 'z' && (st & 3)) k -= 32;
    if (k >= 0xffb0 && k <= 0xffb9) k = '0' + (k - 0xffb0);
    else if (k == 0xffab) k = '+'; else if (k == 0xffad) k = '-'; else if (k == 0xffaa) k = '*';
    else if (k == 0xffaf) k = '/'; else if (k == 0xffae) k = '.'; else if (k == 0xff8d) k = 0xff0d;
    if (k >= 0x1000000) k -= 0x1000000;
    return k;
}
static int pop_ev(u8* e) {
    if (!evn) return 0;
    memcpy(e, evq[0], 32); memmove(evq[0], evq[1], (evn - 1) * 32); evn--; return 1;
}
// pergunta ao servidor o mapeamento ATUAL desta tecla (o XSDL remapeia teclas na hora)
static void refresh_key(int kc) {
    if (kc < minkc || kc > maxkc) return;
    u32 q[2] = { 101 | 2 << 16, (u32)kc | 1u << 8 }; wr(q, 8);
    for (;;) {
        u8 h[32];
        if (rd(h, 32)) return;
        if (h[0] == 1) {
            u32 words = *(u32*)(h + 4), pk = h[1];
            if (!per && pk) per = (int)pk;
            for (u32 i = 0; i < words; i++) {
                u32 k; if (rd(&k, 4)) return;
                u32 idx = (u32)(kc - minkc) * per + i;
                if ((int)i < per && idx < sizeof(keys) / 4) keys[idx] = k;
            }
            return;
        }
        if (h[0] == 0) return;
        if (evn < 64) { memcpy(evq[evn], h, 32); evn++; }
    }
}
static void relayout(void) {
    int base = W / 270, b2 = H / 190; if (b2 < base) base = b2; if (base < 1) base = 1;
    z = base + cfg.scale; if (z < 1) z = 1; if (z > 8) z = 8;
    while (z > 1 && (W / z < 200 || H / z < 150)) z--;
    LW = W / z; LH = H / z; clip_all(); clamp_wins();
}
static void cfg_changed(void) { theme_apply(); relayout(); cfg_save(); dirty = 1; }
static void make_pixmap(int fresh) {
    if (!fresh) { u32 f[2] = { 54 | 2 << 16, pix }; wr(f, 8); }
    u32 mp[4] = { 53 | (u32)depth << 8 | 4 << 16, pix, win, (u32)W | (u32)H << 16 };
    wr(mp, 16); colvalid = 0;
}

static void do_act(int act, int arg, int wi, int bx, int by, u32 t) {
    int dbl = (t - last_t < 450 && act == last_act && arg == last_arg);
    last_t = t; last_act = act; last_arg = arg;
    switch (act) {
    case A_DESK: sel_icon = -1; break;
    case A_ICON: sel_icon = arg; if (cfg.one_click || dbl) { launch(desk_apps[arg]); sel_icon = -1; last_t = 0; } break;
    case A_START: menu = menu == 1 ? 0 : 1; break;
    case A_TASK: {
        Win* w = &wins[arg];
        if (w->min) win_focus(arg); else if (focus == arg) { w->min = 1; focus_top(); } else win_focus(arg);
        break;
    }
    case A_SHOWDESK: {
        int any = 0; for (int i = 0; i < MAXW; i++) if (wins[i].used && !wins[i].min) any = 1;
        if (any) { for (int i = 0; i < MAXW; i++) if (wins[i].used && !wins[i].min) wins[i].min = 2; focus = -1; }
        else { for (int i = 0; i < MAXW; i++) if (wins[i].used && wins[i].min == 2) wins[i].min = 0; focus_top(); }
        break;
    }
    case A_MAPP: menu = 0; if (arg < 5) launch(arg); else { launch(AP_SET); S.page = 3; S.scroll = 0; } break;
    case A_MEXIT: menu = 0; quit_gui = 1; break;
    case A_MOFF: menu = 0; dlg = 1; break;
    case A_CTX:
        if (arg < 0) break;
        menu = 0;
        if (arg == 0) launch(AP_TERM); else if (arg == 1) launch(AP_FILES);
        else if (arg == 2 || arg == 3) { launch(AP_SET); S.page = arg == 2 ? 0 : 1; S.scroll = 0; }
        break;
    case A_WTITLE:
        if (dbl) { win_toggle_max(wi); last_t = 0; }
        else if (!wins[wi].max) { drag = 1; drag_win = wi; drag_dx = bx - wins[wi].x * z; drag_dy = by - wins[wi].y * z; }
        break;
    case A_WMIN: wins[wi].min = 1; focus_top(); break;
    case A_WMAX: win_toggle_max(wi); break;
    case A_WCLOSE: request_close(wi); break;
    case A_WGRIP: drag = 2; drag_win = wi; drag_dx = (wins[wi].x + wins[wi].w) * z - bx; drag_dy = (wins[wi].y + wins[wi].h) * z - by; break;
    case A_DOK:
        if (dlg == 1) quit_gui = 2;
        else if (dlg == 2) { if (wins[dlg_arg].used) fm_delete(&fms[wins[dlg_arg].inst]); }
        else if (dlg == 4) { if (wins[dlg_arg].used) fm_rename_do(&fms[wins[dlg_arg].inst]); }
        else if (dlg == 3) { if (wins[dlg_arg].used) { if (np_save(&nps[wins[dlg_arg].inst]) == 0) win_close(dlg_arg); } }
        dlg = 0; break;
    case A_DNO: if (dlg == 3 && wins[dlg_arg].used) { nps[wins[dlg_arg].inst].dirty = 0; win_close(dlg_arg); } dlg = 0; break;
    case A_DNO + 100: dlg = 0; break;
    case A_TCMD: { Term* tm = &terms[wins[wi].inst]; term_exec(tm, tq[arg]); tm->scroll = 0; break; }
    case A_FUP: { FM* f = &fms[wins[wi].inst]; path_up(f->path); fm_load(f); break; }
    case A_FHOME: { FM* f = &fms[wins[wi].inst]; scpy(f->path, homedir, sizeof f->path); fm_load(f); break; }
    case A_FROOT: { FM* f = &fms[wins[wi].inst]; scpy(f->path, "/", sizeof f->path); fm_load(f); break; }
    case A_FSD: {
        FM* f = &fms[wins[wi].inst];
        static const char* const sd[] = { "/sdcard", "/storage/emulated/0", "/storage/self/primary" };
        int ok = 0;
        for (int i = 0; i < 3 && !ok; i++) {
            long fd = sc6(N_OPENAT, AT_FDCWD_, (long)sd[i], O_DIR_, 0, 0, 0);
            if (fd >= 0) { sc(N_CLOSE, fd, 0, 0, 0); scpy(f->path, sd[i], sizeof f->path); fm_load(f); ok = 1; }
        }
        if (!ok) scpy(f->msg, "Sem acesso: rode termux-setup-storage", sizeof f->msg);
        break;
    }
    case A_FNEW: { FM* f = &fms[wins[wi].inst]; fm_newdir(f); if (f->sel >= 0) fm_start_rename(wi); break; }
    case A_FPATH: { FM* f = &fms[wins[wi].inst]; f->edit = 1; scpy(f->eb, f->path, sizeof f->eb); break; }
    case A_FFILE: fm_newfile(&fms[wins[wi].inst], wi); break;
    case A_FREN: fm_start_rename(wi); break;
    case A_FCOPY: fm_clip(&fms[wins[wi].inst], 0); break;
    case A_FCUT: fm_clip(&fms[wins[wi].inst], 1); break;
    case A_FPASTE: fm_paste(&fms[wins[wi].inst]); break;
    case A_FREF: fm_load(&fms[wins[wi].inst]); break;
    case A_FDEL: {
        FM* f = &fms[wins[wi].inst];
        if (f->sel < 0 || seq(f->e[f->sel].name, "..")) { scpy(f->msg, "Selecione um item para apagar", sizeof f->msg); break; }
        dlg = 2; dlg_arg = wi; scpy(dlg_name, f->e[f->sel].name, sizeof dlg_name); break;
    }
    case A_FCTX: {
        int cw = ctx_win; menu = 0;
        if (cw < 0 || !wins[cw].used || wins[cw].app != AP_FILES) break;
        if (ctx_kind == 1) { if (arg == 0) fm_open_sel(cw); else do_act(fca[arg], 0, cw, bx, by, t); }
        else do_act(dca[arg], 0, cw, bx, by, t);
        break;
    }
    case A_FROW: { FM* f = &fms[wins[wi].inst]; if (f->sel == arg || dbl) { f->sel = arg; fm_open_sel(wi); } else f->sel = arg; break; }
    case A_NNEW: { NP* n = &nps[wins[wi].inst]; if (n->dirty) np_save(n); n->len = 0; n->cur = 0; n->buf[0] = 0; n->path[0] = 0; n->dirty = 0; n->scroll = 0; n->msg[0] = 0; break; }
    case A_NSAVE: np_save(&nps[wins[wi].inst]); break;
    case A_NPOS: {
        NP* n = &nps[wins[wi].inst];
        int row = (by - n->ty * z) / (10 * z) + n->scroll, col = (bx - n->tx * z + 3 * z) / (6 * z);
        if (row < 0) row = 0; if (col < 0) col = 0;
        n->cur = np_idx(n, n->cols, row, col); break;
    }
    case A_CKEY: calc_key(arg); break;
    case A_SPAGE: S.page = arg; S.scroll = 0; break;
    case A_STHEME: cfg.dark = arg; cfg_changed(); break;
    case A_SACC: cfg.accent = arg; cfg_changed(); break;
    case A_SWALL: cfg.wall = arg; cfg_changed(); break;
    case A_STB: cfg.tb_top = arg; cfg_changed(); break;
    case A_SCLICK: cfg.one_click = arg; cfg_changed(); break;
    case A_SSCALE: cfg.scale += arg; if (cfg.scale < -1) cfg.scale = -1; if (cfg.scale > 3) cfg.scale = 3; cfg_changed(); break;
    case A_SCLK: cfg.clock24 = arg; cfg_changed(); break;
    case A_SUTC: cfg.utc += arg; if (cfg.utc < -12) cfg.utc = -12; if (cfg.utc > 14) cfg.utc = 14; cfg_changed(); break;
    }
    dirty = 1;
}

static void on_press(int button, int x, int y, u32 t) {
    mx = x; my = y;
    { u32 f[3] = { 42 | 2 << 8 | 3 << 16, win, 0 }; wr(f, 12); }
    if (dirty || dpart) { draw_all(); dirty = 0; }
    int hi = find_hit(x, y);
    if (button == 4 || button == 5) {
        if (hi < 0 || hits[hi].win < 0) return;
        int wi = hits[hi].win, up = button == 4;
        switch (wins[wi].app) {
        case AP_TERM: terms[wins[wi].inst].scroll += up ? 3 : -3; break;
        case AP_FILES: fms[wins[wi].inst].scroll += up ? -3 : 3; break;
        case AP_NOTE: nps[wins[wi].inst].scroll += up ? -3 : 3; break;
        case AP_SET: S.scroll += up ? -12 : 12; if (S.scroll < 0) S.scroll = 0; if (S.scroll > S.maxscroll) S.scroll = S.maxscroll; break;
        }
        dirty = 1; return;
    }
    if (hi < 0) { if (menu) { menu = 0; dirty = 1; } return; }
    Hit h = hits[hi];
    if (menu) {
        int mc = h.act == A_MAPP || h.act == A_MEXIT || h.act == A_MOFF || h.act == A_CTX || h.act == A_FCTX || h.act == A_START;
        if (!mc) { menu = 0; dirty = 1; return; }
    }
    if (button == 3) {
        if (dlg) return;
        if (h.win >= 0 && wins[h.win].used && wins[h.win].app == AP_FILES && (h.act == A_FROW || h.act == A_WFOCUS)) {
            FM* f = &fms[wins[h.win].inst];
            if (h.act == A_FROW) { f->sel = h.arg; ctx_kind = 1; } else ctx_kind = 2;
            win_focus(h.win); ctx_win = h.win; menu = 2; ctx_x = x / z; ctx_y = y / z; dirty = 1; return;
        }
        if (h.act == A_DESK || h.act == A_ICON) { ctx_kind = 0; ctx_win = -1; menu = 2; ctx_x = x / z; ctx_y = y / z; dirty = 1; }
        return;
    }
    if (button != 1) return;
    if (h.win >= 0 && h.win != focus && !dlg) { win_focus(h.win); dirty = 1; }
    do_act(h.act, h.arg, h.win, x, y, t);
}

static void on_motion(int x, int y) {
    mx = x; my = y;
    if (drag && drag_win >= 0 && wins[drag_win].used) {
        Win* w = &wins[drag_win];
        if (drag == 1) {
            int nx = (x - drag_dx) / z, ny = (y - drag_dy) / z;
            if (nx < 40 - w->w) nx = 40 - w->w; if (nx > LW - 40) nx = LW - 40;
            if (ny < ay0()) ny = ay0(); if (ny > ay1() - TH) ny = ay1() - TH;
            w->x = nx; w->y = ny;
        } else {
            int nw = (x + drag_dx) / z - w->x, nh = (y + drag_dy) / z - w->y;
            if (nw < app_minw[w->app]) nw = app_minw[w->app]; if (nh < app_minh[w->app]) nh = app_minh[w->app];
            if (w->x + nw > LW) nw = LW - w->x; if (w->y + nh > ay1()) nh = ay1() - w->y;
            w->w = nw; w->h = nh;
        }
        dirty = 1; return;
    }
    int ni = find_hit(x, y);
    if (ni != hov_i) {
        int a0 = hov_i >= 0 && hov_i < nhits ? hits[hov_i].act : A_NONE, a1 = ni >= 0 ? hits[ni].act : A_NONE;
        #define HL(a) ((a) != A_NONE && (a) != A_DESK && (a) != A_WFOCUS && (a) != A_WTITLE && (a) != A_NPOS)
        if (HL(a0) || HL(a1)) {
            if (dirty) { /* ja vai redesenhar tudo */ }
            else {
                int m = 4 * z, ids[2] = { hov_i, ni };
                for (int q = 0; q < 2; q++) {
                    int i = ids[q];
                    if (i < 0 || i >= nhits || !HL(hits[i].act)) continue;
                    int x0 = hits[i].x - m, y0 = hits[i].y - m, x1 = hits[i].x + hits[i].w + m, y1 = hits[i].y + hits[i].h + m;
                    if (!dpart) { dx0 = x0; dy0 = y0; dx1 = x1; dy1 = y1; dpart = 1; }
                    else { if (x0 < dx0) dx0 = x0; if (y0 < dy0) dy0 = y0; if (x1 > dx1) dx1 = x1; if (y1 > dy1) dy1 = y1; }
                }
            }
        }
        #undef HL
        hov_i = ni;
    }
}

static void on_key(const u8* e) {
    refresh_key(e[1]);
    u32 k = keysym(e); int st = *(u16*)(e + 28);
    if (!k) return;
    if (k == 0xffeb || k == 0xffec) { menu = menu == 1 ? 0 : 1; dirty = 1; return; }
    if (k == 0xff1b && (dlg || menu)) { dlg = 0; menu = 0; dirty = 1; return; }
    if ((st & 4) && (st & 8) && (k == 't' || k == 'T')) { launch(AP_TERM); dirty = 1; return; }
    if ((st & 8) && k == 0xffc1) { if (focus >= 0) request_close(focus); dirty = 1; return; }
    if ((st & 8) && k == 0xff09) {
        for (int q = 0; q < nz; q++) { int i = zord[q]; if (wins[i].used && !wins[i].min && i != focus) { win_focus(i); break; } }
        dirty = 1; return;
    }
    if (dlg) {
        if (dlg == 4 && k != 0xff0d) {
            int n = slen(dlg_name);
            if (k == 0xff08) { if (n) dlg_name[n - 1] = 0; }
            else if (k >= 32 && k < 127 && k != '/' && n < 39) { dlg_name[n] = (char)k; dlg_name[n + 1] = 0; }
            dirty = 1; return;
        }
        if (k == 0xff0d) do_act(A_DOK, 0, -1, 0, 0, 0);
        return;
    }
    if (menu) menu = 0;
    if (focus >= 0 && wins[focus].used) {
        switch (wins[focus].app) {
        case AP_TERM: term_key(focus, k, st); break;
        case AP_NOTE: np_key(focus, k, st); break;
        case AP_CALC: calc_kbd(k); break;
        case AP_FILES: {
            FM* f = &fms[wins[focus].inst];
            if (f->edit) {                                   // digitando um caminho
                int n = slen(f->eb);
                if (k == 0xff0d) {
                    char np[300]; if (f->eb[0] == '/') scpy(np, f->eb, sizeof np); else path_join(np, sizeof np, f->path, f->eb);
                    long fd = sc6(N_OPENAT, AT_FDCWD_, (long)np, O_DIR_, 0, 0, 0);
                    f->edit = 0;
                    if (fd < 0) scpy(f->msg, "Pasta nao encontrada", sizeof f->msg);
                    else { sc(N_CLOSE, fd, 0, 0, 0); scpy(f->path, np, sizeof f->path); fm_load(f); }
                } else if (k == 0xff1b) f->edit = 0;
                else if (k == 0xff08) { if (n) f->eb[n - 1] = 0; }
                else if (k >= 32 && k < 127 && n < 250) { f->eb[n] = (char)k; f->eb[n + 1] = 0; }
                break;
            }
            if (k >= 32 && k < 127 && !(st & 4)) { f->edit = 1; f->eb[0] = (char)k; f->eb[1] = 0; break; }   // comeca a digitar
            if (k == 0xff52 && f->sel > 0) f->sel--; else if (k == 0xff54 && f->sel < f->n - 1) f->sel++;
            else if (k == 0xff0d) fm_open_sel(focus); else if (k == 0xff08) { path_up(f->path); fm_load(f); }
            else if (k == 0xffff) do_act(A_FDEL, 0, focus, 0, 0, 0);
            else if (k == 0xffbf) do_act(A_FREN, 0, focus, 0, 0, 0);
            else if ((st & 4) && (k == 'c' || k == 'C')) do_act(A_FCOPY, 0, focus, 0, 0, 0);
            else if ((st & 4) && (k == 'x' || k == 'X')) do_act(A_FCUT, 0, focus, 0, 0, 0);
            else if ((st & 4) && (k == 'v' || k == 'V')) do_act(A_FPASTE, 0, focus, 0, 0, 0);
            break;
        }
        }
    }
    dirty = 1;
}

// ===================== conexao X11 =====================
static int x_open(void) {
    int num = 0;
    for (char** e = hv_environ(); *e; e++) {
        const char* s = *e;
        if (s[0]=='D' && s[1]=='I' && s[2]=='S' && s[3]=='P' && s[4]=='L' && s[5]=='A' && s[6]=='Y' && s[7]=='=') {
            scpy(dispenv, s + 8, sizeof dispenv);
            while (*s && *s != ':') s++;
            if (*s) while (*++s >= '0' && *s <= '9') num = num * 10 + *s - '0';
        }
    }
    int port = 6000 + num;
    u8 sa[16] = { 2, 0, (u8)(port >> 8), (u8)port, 127, 0, 0, 1 };
    xfd = sc(N_SOCKET, 2, 1 | 02000000, 0, 0);
    if (xfd < 0 || sc(N_CONNECT, xfd, (long)sa, sizeof(sa), 0) < 0) return -1;
    u8 hello[12] = { 'l', 0, 11 }, h[8];
    wr(hello, 12);
    static u8 s[32768];
    if (rd(h, 8) || h[0] != 1) return -1;
    long n = *(u16*)(h + 6) * 4L;
    if (n > (long)sizeof(s) || rd(s, n)) return -1;
    idbase = *(u32*)(s + 4); minkc = s[26]; maxkc = s[27];
    u8* sr = s + 32 + ((*(u16*)(s + 16) + 3) & ~3) + 8 * s[21];
    root = *(u32*)sr; white = *(u32*)(sr + 8); black = *(u32*)(sr + 12);
    W = *(u16*)(sr + 20); H = *(u16*)(sr + 22); depth = sr[38];
    win = idbase; gc = idbase + 1; xgc = idbase + 2; pix = idbase + 3; ggc = gc;
    u32 cw[10] = { 1 | 10 << 16, win, root, 0, (u32)W | (u32)H << 16, 1 << 16, 0, 0x801, 0, 0x804d };   // fundo: None
    u32 rootev[4] = { 2 | 4 << 16, root, 0x800, 0x20000 };
    u32 map[2] = { 8 | 2 << 16, win };
    u32 mkgc[6] = { 55 | 6 << 16, gc, win, 0x10004, white, 0 };
    u32 focus_[3] = { 42 | 2 << 8 | 3 << 16, win, 0 };
    u32 mkx[6] = { 55 | 6 << 16, xgc, win, 5, 6, px(0xffffff) };
    wr(cw, 40); wr(rootev, 16); wr(map, 8); wr(mkgc, 24); wr(mkx, 24); wr(focus_, 12);
    make_pixmap(1);
    return 0;
}

void gui_main(void) {
    if (x_open()) { eipc_print("gui: sem conexao X11 (abra o XSDL; export DISPLAY=127.0.0.1:0)\n"); if (xfd >= 0) sc(N_CLOSE, xfd, 0, 0, 0); return; }
    setup_cursor();
    mx = -1; my = -1; quit_gui = 0; menu = 0; dlg = 0; dirty = 1; nz = 0; focus = -1;
    for (int i = 0; i < MAXW; i++) wins[i].used = 0;
    for (int i = 0; i < 3; i++) { terms[i].used = 0; fms[i].used = 0; nps[i].used = 0; }
    shell(0, "mkdir -p $HOME/kbox_fs && cd $HOME/kbox_fs && mkdir -p system dev lib etc proc sys bin root tmp && echo root:x:0:0:root:/root:/system/bin/sh > etc/passwd");
    fsroot[0] = 0;
    for (char** e = hv_environ(); *e; e++)
        if ((*e)[0]=='H' && (*e)[1]=='O' && (*e)[2]=='M' && (*e)[3]=='E' && (*e)[4]=='=') scpy(fsroot, *e + 5, 230);
    scat(fsroot, "/kbox_fs", sizeof fsroot);
    scpy(homedir, fsroot, sizeof homedir); scat(homedir, "/root", sizeof homedir);
    scpy(cfgpath, fsroot, sizeof cfgpath); scat(cfgpath, "/etc/quartz.conf", sizeof cfgpath);
    sc(N_CHDIR, (long)homedir, 0, 0, 0); cwd_refresh();
    cfg_load(); theme_apply(); relayout();
    last_min = -1;
    int need_present = 0;
    while (!quit_gui) {
        long r = evn ? 1 : poll_fd(xfd, 1000);
        if (r < 0) break;
        if (r == 0) {
            long m = (now_s() + cfg.utc * 3600L) / 60;
            if (m != last_min) { last_min = m; dirty = 1; }
        } else {
            u8 e[32];
            if (!pop_ev(e) && rd(e, 32)) break;
            int t = e[0] & 0x7f;
            if (t == 2) on_key(e);
            else if (t == 4) on_press(e[1], *(short*)(e + 24), *(short*)(e + 26), *(u32*)(e + 4));
            else if (t == 5) { drag = 0; drag_win = -1; }
            else if (t == 6) on_motion(*(short*)(e + 24), *(short*)(e + 26));
            else if (t == 12) need_present = 1;
            else if (t == 22 && *(u32*)(e + 8) == root) {
                int nw = *(u16*)(e + 20), nh = *(u16*)(e + 22);
                if (nw != W || nh != H) {
                    W = nw; H = nh;
                    u32 q[5] = { 12 | 5 << 16, win, 0x0c, (u32)W, (u32)H };
                    wr(q, 20); make_pixmap(0); relayout(); dirty = 1;
                }
            }
        }
        if (!quit_gui && !evn && poll_fd(xfd, 0) <= 0) {
            if (dirty || dpart) { draw_all(); dirty = 0; need_present = 0; }
            else if (need_present) { present(); need_present = 0; }
            else if (own_cursor && mx >= 0 && (!cur_on || curx != mx || cury != my)) present_rect(0, 0, 0, 0);   // so o cursor andou
        }
    }
    sc(N_CLOSE, xfd, 0, 0, 0);
    if (quit_gui == 2) eipc_call(0, EIPC_SYS_EXIT, 0);
}
