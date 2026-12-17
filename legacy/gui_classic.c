// gui.c - GUI do kernel: fala o protocolo X11 direto por TCP, sem libc/libX11.
#include "bus.h"

char** hv_environ(void);

#if defined(__aarch64__)
enum { N_READ=63, N_WRITE=64, N_CLOSE=57, N_SOCKET=198, N_CONNECT=203, N_PIPE2=59, N_DUP3=24,
       N_EXECVE=221, N_WAIT4=260, N_CHDIR=49, N_GETCWD=17, N_EXIT=94 };
static long sc(long n, long a, long b, long c, long d) {
    register long x8 __asm__("x8") = n, x0 __asm__("x0") = a, x1 __asm__("x1") = b,
                  x2 __asm__("x2") = c, x3 __asm__("x3") = d, x4 __asm__("x4") = 0;
    __asm__ volatile("svc 0" : "+r"(x0) : "r"(x8), "r"(x1), "r"(x2), "r"(x3), "r"(x4) : "memory");
    return x0;
}
static long do_fork(void) { return sc(220, 17, 0, 0, 0); }
#else
enum { N_READ=0, N_WRITE=1, N_CLOSE=3, N_SOCKET=41, N_CONNECT=42, N_PIPE2=293, N_DUP3=292,
       N_EXECVE=59, N_WAIT4=61, N_CHDIR=80, N_GETCWD=79, N_EXIT=231 };
static long sc(long n, long a, long b, long c, long d) {
    long r; register long r10 __asm__("r10") = d;
    __asm__ volatile("syscall" : "=a"(r) : "0"(n), "D"(a), "S"(b), "d"(c), "r"(r10) : "rcx", "r11", "memory");
    return r;
}
static long do_fork(void) { return sc(57, 0, 0, 0, 0); }
#endif

typedef uint8_t u8; typedef uint16_t u16; typedef uint32_t u32;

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

static long xfd;
static u32 root, win, gc, idbase, black, white;
static u32 xgc;
static int depth = 24, mode, mx = -1, my = -1;   // 0=inicio 1=terminal 2=sobre
static void cursor(void);
static int W, H, z, minkc, maxkc, per;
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

// ---------- desenho ----------
static struct { u32 head, drawable, gc; u16 r[1000][4]; } batch;
static int nr;
static void flush(void) {
    if (!nr) return;
    batch.head = 70 | (u32)(3 + 2 * nr) << 16; batch.drawable = win; batch.gc = gc;
    wr(&batch, 12 + 8 * nr); nr = 0;
}
static void rect(int x, int y, int w, int h) {
    u16* r = batch.r[nr++]; r[0] = x; r[1] = y; r[2] = w; r[3] = h;
    if (nr == 1000) flush();
}
static void color(u32 c) { flush(); u32 q[4] = { 56 | 4 << 16, gc, 4, c }; wr(q, 16); }
static u32 px(u32 c) { return depth == 16 ? (c >> 8 & 0xf800) | (c >> 5 & 0x7e0) | (c >> 3 & 0x1f) : c; }
static void fill(u32 c, int x, int y, int w, int h) { color(px(c)); rect(x, y, w, h); }
static void text(int x, int y, const char* s) {
    for (; *s && x < W; s++, x += 6 * z) {
        int c = (u8)*s; if (c < 32 || c > 126) c = '?';
        for (int i = 0; i < 5; i++)
            for (int j = 0; j < 8; j++)
                if (font[(c - 32) * 5 + i] >> j & 1) rect(x + i * z, y + j * z, z, z);
    }
}

// ---------- terminal ----------
#define ROWS 300
#define COLS 200
static char lines[ROWS][COLS], input[160];
static int total, len, cols = 80;
static const char* btn[] = { "ls", "pwd", "cd ..", "uname", "clear", "inicio" };

static void newline(void) {
    if (total == ROWS) { for (int i = 1; i < ROWS; i++) for (int j = 0; j < COLS; j++) lines[i-1][j] = lines[i][j]; total--; }
    lines[total++][0] = 0;
}
static void put(const char* s, long n) {
    static int col;
    if (n < 0) { newline(); col = 0; return; }
    for (long i = 0; i < n; i++) {
        if (s[i] == '\n' || col >= cols || col >= COLS - 1) { newline(); col = 0; if (s[i] == '\n') continue; }
        if (!total) newline();
        lines[total-1][col++] = s[i] == '\t' ? ' ' : s[i]; lines[total-1][col] = 0;
    }
}
static void say(const char* s) { long n = 0; while (s[n]) n++; put(0, -1); put(s, n); }
static int eq(const char* a, const char* b) { while (*a && *a == *b) { a++; b++; } return *a == *b; }

static void shell(const char* cmd) {
    int p[2];
    if (sc(N_PIPE2, (long)p, 02000000, 0, 0) < 0) { say("erro no pipe"); return; }
    long pid = do_fork();
    if (pid == 0) {
        sc(N_DUP3, p[1], 1, 0, 0); sc(N_DUP3, p[1], 2, 0, 0); sc(N_CLOSE, 0, 0, 0, 0);
        const char* sh = "/system/bin/sh";
#if !defined(__aarch64__)
        sh = "/bin/sh";
#endif
        const char* av[] = { sh, "-c", "exec timeout 10 sh -c \"$0\" </dev/null", cmd, 0 };
        sc(N_EXECVE, (long)sh, (long)av, (long)hv_environ(), 0);
        sc(N_EXIT, 127, 0, 0, 0);
    }
    sc(N_CLOSE, p[1], 0, 0, 0);
    char b[512]; long n; put(0, -1);
    while (pid > 0 && (n = sc(N_READ, p[0], (long)b, sizeof(b), 0)) > 0) put(b, n);
    sc(N_CLOSE, p[0], 0, 0, 0);
    if (pid > 0) sc(N_WAIT4, pid, 0, 0, 0); else say("erro no fork");
}

static int run(const char* c) {
    char echo[170] = "# "; int i = 0; while (c[i] && i < 160) { echo[i+2] = c[i]; i++; } echo[i+2] = 0;
    say(echo);
    if (eq(c, "exit") || eq(c, "inicio")) { mode = 0; return 1; }
    if (eq(c, "clear")) total = 0;
    else if (c[0] == 'c' && c[1] == 'd' && (c[2] == ' ' || !c[2])) {
        const char* d = c[2] ? c + 3 : "/";
        if (sc(N_CHDIR, (long)d, 0, 0, 0) < 0) say("cd: falhou");
        else { static char cwd[256]; if (sc(N_GETCWD, (long)cwd, sizeof(cwd), 0, 0) > 0) say(cwd); }
    } else if (eq(c, "whoami")) say("root");
    else if (c[0]) shell(c);
    return 1;
}

// seta do mouse, desenhada em XOR (desenhar de novo apaga)
static void cursor(void) {
    if (mx < 0) return;
    u32 old = gc; flush(); gc = xgc;
    for (int i = 0; i < 12; i++) rect(mx, my + i * z, (i < 9 ? i + 1 : 13 - i) * z, z);
    flush(); gc = old;
}

// ---------- tela inicial ----------
static const char* app[] = { "Terminal", "Arquivos", "Sobre", "Desligar" };
static const char* glyph[] = { ">_", "[]", "?", "O" };
static const u32 tint[] = { 0x222831, 0x2f80ed, 0x8e5bd9, 0xd64545 };

static void center(int y, const char* s, int k) {
    int n = 0, old = z; while (s[n]) n++;
    z *= k; text((W - n * 6 * z) / 2, y, s); z = old;
}
static int icon_y(void) { return H - 80 * z; }
static void desktop(void) {
    for (int i = 0; i < 16; i++) fill((u32)(10 + i) << 16 | (u32)(12 + i * 2) << 8 | (u32)(32 + i * 6), 0, i * H / 16, W, H / 16 + 1);
    int cy = H / 8;
    for (int i = 0; i <= 40; i++) {                       // cristal
        int half = (i < 14 ? 6 + i : 20 - (i - 14) * 20 / 26) * z;
        fill(0x7fe7ff, W / 2 - half, cy + i * z, half, z);
        fill(0x3a9fd8, W / 2, cy + i * z, half, z);
    }
    color(px(0xffffff));
    center(cy + 50 * z, "QUARTZ OS", 3);
    center(cy + 80 * z, "kernelbox - root", 1);
    int s = W / 4 < 56 * z ? W / 4 : 56 * z, x0 = (W - 4 * s) / 2, y = icon_y();
    for (int i = 0; i < 4; i++) {
        int x = x0 + i * s + (s - 36 * z) / 2, n = 0;
        fill(tint[i], x, y, 36 * z, 36 * z);
        color(px(0xffffff));
        while (glyph[i][n]) n++;
        z *= 2; text(x + (36 * z / 2 - n * 6 * z) / 2, y + 7 * z, glyph[i]); z /= 2;
        for (n = 0; app[i][n]; n++) {}
        text(x + 18 * z - n * 3 * z, y + 40 * z, app[i]);
    }
    fill(0x10141c, 0, H - 16 * z, W, 16 * z);
    color(px(0x7fe7ff)); text(4 * z, H - 12 * z, "Quartz OS 1.0");
}
static void about(void) {
    fill(0x10141c, 0, 0, W, H); color(px(0xffffff));
    center(H / 3, "QUARTZ OS 1.0", 2);
    center(H / 3 + 30 * z, "GUI propria em X11, sem libc", 1);
    center(H / 3 + 45 * z, "criado com o Claude", 1);
    center(H / 3 + 75 * z, "toque para voltar", 1);
}

static void draw(void) {
    z = (W < H ? W : H) / 270; if (z < 1) z = 1;
    cols = W / (6 * z) - 1;
    if (mode == 0) { desktop(); flush(); cursor(); return; }
    if (mode == 2) { about(); flush(); cursor(); return; }
    color(black); rect(0, 0, W, H); color(white);
    int bh = 30 * z, bw = W / 6, lh = 10 * z;
    for (int i = 0; i < 6; i++) {
        int x = i * bw;
        rect(x + z, z, bw - 2 * z, z); rect(x + z, bh - z, bw - 2 * z, z);
        rect(x + z, z, z, bh - z); rect(x + bw - 2 * z, z, z, bh - z);
        text(x + 4 * z, 11 * z, btn[i]);
    }
    int rows = (H - bh) / lh - 2, first = total > rows ? total - rows : 0, y = bh + 4 * z;
    for (int i = first; i < total; i++, y += lh) text(2 * z, y, lines[i]);
    char pr[164] = "# "; int i = 0; for (; i < len; i++) pr[i+2] = input[i];
    pr[i+2] = '_'; pr[i+3] = 0; text(2 * z, y, pr);
    flush(); cursor();
}

// ---------- X11 ----------
static void ask_keys(void) {
    u32 q[2] = { 101 | 2 << 16, (u32)minkc | (u32)(maxkc - minkc + 1) << 8 };
    wr(q, 8);
}
static void take_keys(const u8* h) {
    u32 words = *(const u32*)(h + 4), max = sizeof(keys) / 4;
    per = h[1];
    for (u32 i = 0; i < words; i++) { u32 k; if (rd(&k, 4)) return; if (i < max) keys[i] = k; }
}

static int x_open(void) {
    int num = 0;
    for (char** e = hv_environ(); *e; e++) {
        const char* s = *e;
        if (s[0]=='D' && s[1]=='I' && s[2]=='S' && s[3]=='P' && s[4]=='L' && s[5]=='A' && s[6]=='Y' && s[7]=='=') {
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
    win = idbase; gc = idbase + 1;
    u32 cw[10] = { 1 | 10 << 16, win, root, 0, (u32)W | (u32)H << 16, 1 << 16, 0, 0x802, black, 0x8045 };
    u32 rootev[4] = { 2 | 4 << 16, root, 0x800, 0x20000 };
    u32 map[2] = { 8 | 2 << 16, win };
    u32 mkgc[5] = { 55 | 5 << 16, gc, win, 4, white };
    u32 focus[3] = { 42 | 2 << 8 | 3 << 16, win, 0 };
    xgc = idbase + 2;
    u32 mkx[6] = { 55 | 6 << 16, xgc, win, 5, 6, px(0xffffff) };
    wr(cw, 40); wr(rootev, 16); wr(map, 8); wr(mkgc, 20); wr(mkx, 24); wr(focus, 12);
    ask_keys();
    return 0;
}

void gui_main(void) {
    total = len = 0;
    if (x_open()) { eipc_print("gui: sem conexao X11 (abra o XSDL; export DISPLAY=127.0.0.1:0)\n"); if (xfd >= 0) sc(N_CLOSE, xfd, 0, 0, 0); return; }
    mode = 0; mx = -1;
    shell("mkdir -p $HOME/kbox_fs && cd $HOME/kbox_fs && mkdir -p system dev lib etc proc sys bin root tmp && echo root:x:0:0:root:/root:/system/bin/sh > etc/passwd");
    char dir[256]; int n = 0;
    for (char** e = hv_environ(); *e; e++)
        if ((*e)[0]=='H' && (*e)[1]=='O' && (*e)[2]=='M' && (*e)[3]=='E' && (*e)[4]=='=')
            for (const char* h = *e + 5; *h && n < 230; h++) dir[n++] = *h;
    for (const char* t = "/kbox_fs/root"; *t; t++) dir[n++] = *t;
    dir[n] = 0; sc(N_CHDIR, (long)dir, 0, 0, 0);
    total = 0; say("Quartz OS - terminal");
    int on = 1;
    while (on) {
        u8 e[32];
        if (rd(e, 32)) break;
        int t = e[0] & 0x7f, redraw = 0;
        if (t == 1) take_keys(e);
        else if (t == 6) {                                // mouse
            cursor(); mx = *(short*)(e + 24); my = *(short*)(e + 26); cursor();
        }
        else if (t == 34) ask_keys();                     // MappingNotify
        else if (t == 12) redraw = 1;                     // Expose
        else if (t == 22 && *(u32*)(e + 8) == root) {     // tela mudou (celular virado)
            W = *(u16*)(e + 20); H = *(u16*)(e + 22);
            u32 q[5] = { 12 | 5 << 16, win, 0x0c, (u32)W, (u32)H };
            wr(q, 20); redraw = 1;
        } else if (t == 4) {                              // toque
            int x = *(short*)(e + 24), y = *(short*)(e + 26);
            u32 focus[3] = { 42 | 2 << 8 | 3 << 16, win, 0 }; wr(focus, 12);
            mx = x; my = y;
            if (mode == 2) mode = 0;
            else if (mode == 1) { if (y >= 0 && y < 30 * z && x >= 0 && x < W / 6 * 6) on = run(btn[x / (W / 6)]); }
            else if (y >= icon_y() && y < icon_y() + 50 * z) {
                int w = W / 4 < 56 * z ? W / 4 : 56 * z, i = (x - (W - 4 * w) / 2) / w;
                if (x >= (W - 4 * w) / 2 && i < 4) {
                    if (i == 3) on = 0;
                    else if (i == 2) mode = 2;
                    else { mode = 1; if (i == 1) run("ls -l $HOME/kbox_fs"); }
                }
            }
            redraw = 1;
        } else if (t == 2 && per && mode == 1) {                       // tecla
            u32 base = (u32)(e[1] - minkc) * per;
            if (base + 1 >= sizeof(keys) / 4) continue;
            u32 k = keys[base];
            if (*(u16*)(e + 28) & 1) {
                if (per > 1 && keys[base + 1]) k = keys[base + 1];
                if (k >= 'a' && k <= 'z') k -= 32;
            }
            if (k == 0xff0d || k == 0xff8d) { input[len] = 0; on = run(input); len = 0; }
            else if (k == 0xff08) { if (len) len--; }
            else if (k >= 32 && k < 127 && len < (int)sizeof(input) - 1) input[len++] = (char)k;
            redraw = 1;
        }
        if (redraw && on) draw();
    }
    sc(N_CLOSE, xfd, 0, 0, 0);
}
