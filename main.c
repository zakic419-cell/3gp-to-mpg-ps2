/* 3GP to MPG: a standalone PS2 app, so the converter gets all the free RAM */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <kernel.h>
#include <sifrpc.h>
#include <iopcontrol.h>
#include <loadfile.h>
#include <sbv_patches.h>
#include <debug.h>
#include <libkbd.h>
#include <libpad.h>
#include <dma.h>
#include <dirent.h>
#define NEWLIB_PORT_AWARE
#include <fileXio_rpc.h>
#include <sys/stat.h>
#include "font8x8_basic.h"

#define IRX(n) extern unsigned char n[]; extern unsigned int size_##n;
IRX(usbd_irx) IRX(kbd_irx) IRX(iomanx_irx) IRX(filexio_irx) IRX(bdm_irx) IRX(fatfs_irx) IRX(usbmass_irx)
#define LOAD(n) SifExecModuleBuffer(n, size_##n, 0, NULL, NULL)
#define URL 512
#define W 640
#define H 448
#define WHITE 0xFFFFFF
#define BLACK 0x000000
#define LINKC 0x990000
static u32 fb[W * H];
static u64 pkt[12 + W * 64 / 2] __attribute__((aligned(64)));
static char padbuf[256] __attribute__((aligned(64)));

static void rect(int x, int y, int w, int h, u32 c) {
    for (int j = y < 0 ? 0 : y; j < y + h && j < H; j++)
        for (int i = x < 0 ? 0 : x; i < x + w && i < W; i++) fb[j * W + i] = c;
}

static void draw(int x, int y, const char *s, u32 c, int sc, int clip0, int clip1) {
    for (; *s; s++, x += 8 * sc)
        for (int j = 0; j < 12 * sc; j++) {
            if (y + j < clip0 || y + j >= clip1) continue;
            int bits = font8x8_basic[*s & 127][j * 2 / (3 * sc)];
            for (int i = 0; i < 8 * sc; i++)
                if ((bits >> (i / sc) & 1) && x + i >= 0 && x + i < W) fb[(y + j) * W + x + i] = c;
        }
}

static void flip_rows(int from, int to) {
    for (int y = 0; y < H; y += 64) {
        if (y + 64 <= from || y >= to) continue;
        int qwc = W * 64 / 4;
        pkt[0] = 4 | (1ULL << 60); pkt[1] = 0xE;
        pkt[2] = 10ULL << 48; pkt[3] = 0x50;
        pkt[4] = (u64)y << 48; pkt[5] = 0x51;
        pkt[6] = W | (64ULL << 32); pkt[7] = 0x52;
        pkt[8] = 0; pkt[9] = 0x53;
        pkt[10] = qwc | (1ULL << 15) | (2ULL << 58); pkt[11] = 0;
        memcpy(&pkt[12], &fb[y * W], W * 64 * 4);
        FlushCache(0);
        dma_channel_send_normal(DMA_CHANNEL_GIF, pkt, 6 + qwc, 0, 0);
        dma_channel_wait(DMA_CHANNEL_GIF, 0);
    }
}

static void flip(void) { flip_rows(0, H); }

static int pick_file(char *out, int max) {
    static char names[200][128];
    static char folder[200];
    char dir[URL] = "mass:/";
    struct padButtonStatus b;
    unsigned last = 0xffff;
    for (;;) {
        int n = 0, at = 0, chosen = -1;
        if (strcmp(dir, "mass:/")) { strcpy(names[0], ".."); folder[0] = 1; n = 1; }
        DIR *d = opendir(dir);
        struct dirent *e;
        while (d && n < 200 && (e = readdir(d))) {
            struct stat st;
            char full[URL];
            if (e->d_name[0] == '.' || strlen(e->d_name) > 126) continue;
            snprintf(full, URL, "%s%s", dir, e->d_name);
            strcpy(names[n], e->d_name);
            folder[n++] = !stat(full, &st) && S_ISDIR(st.st_mode);
        }
        if (d) closedir(d);
        int draw_it = 1;
        while (chosen < 0) {
            if (draw_it) {
                rect(0, 0, W, H, WHITE);
                draw(24, 20, "Choose a file (Enter / Cross), cancel (Esc / Circle)", LINKC, 1, 0, H);
                draw(24, 36, d ? dir : "No USB drive found", BLACK, 1, 0, H);
                for (int i = at / 22 * 22; i < n && i < at / 22 * 22 + 22; i++) {
                    char line[80];
                    int y = 60 + (i % 22) * 16;
                    snprintf(line, sizeof(line), "%.68s%s", names[i], folder[i] ? "/" : "");
                    if (i == at) rect(20, y - 3, 600, 15, LINKC);
                    draw(24, y, line, i == at ? WHITE : BLACK, 1, 0, H);
                }
                flip();
                draw_it = 0;
            }
            int step = 0, ok = 0, quit = 0;
            kbd_rawkey k;
            while (PS2KbdReadRaw(&k) > 0) {
                if (k.state != PS2KBD_RAWKEY_DOWN) continue;
                if (k.key == 0x52) step--;
                if (k.key == 0x51) step++;
                if (k.key == 0x28 || k.key == 0x58 || k.key == 0x3A) ok = 1;
                if (k.key == 0x29) quit = 1;
            }
            int st = padGetState(0, 0);
            if ((st == PAD_STATE_STABLE || st == PAD_STATE_FINDCTP1) && padRead(0, 0, &b)) {
                unsigned held = 0xffff ^ b.btns, down = held & ~last;
                last = held;
                if (down & PAD_UP) step--;
                if (down & PAD_DOWN) step++;
                if (down & PAD_CROSS) ok = 1;
                if (down & PAD_CIRCLE) quit = 1;
            }
            if (quit) return 0;
            if (step && n) { at = (at + step % n + n) % n; draw_it = 1; }
            if (ok && n) chosen = at;
            usleep(16000);
        }
        if (!folder[chosen]) { snprintf(out, max, "%s%s", dir, names[chosen]); return 1; }
        if (!strcmp(names[chosen], "..")) {
            dir[strlen(dir) - 1] = 0;
            char *slash = strrchr(dir, '/');
            if (slash) slash[1] = 0;
        } else snprintf(dir + strlen(dir), URL - strlen(dir), "%s/", names[chosen]);
    }
}

const char *convert_3gp(const char *src, const char *dst, int (*tick)(int percent));

static void convert_screen(const char *a, const char *b) {
    rect(0, 0, W, H, WHITE);
    draw(24, 40, a, BLACK, 1, 0, H);
    draw(24, 64, b, LINKC, 1, 0, H);
    flip();
}

static int convert_tick(int percent) {
    kbd_rawkey k;
    while (PS2KbdReadRaw(&k) > 0)
        if (k.state == PS2KBD_RAWKEY_DOWN && k.key == 0x29) return 1;   /* Esc */
    if (percent >= 0) {
        char t[40];
        snprintf(t, sizeof(t), "Converting... %d%%", percent);
        convert_screen(t, "Esc cancels");
    }
    return 0;
}

int main(void) {
    SifInitRpc(0);
    while (!SifIopReset("", 0));
    while (!SifIopSync());
    SifInitRpc(0);
    SifLoadFileInit();
    sbv_patch_enable_lmb();
    init_scr();
    LOAD(usbd_irx); LOAD(kbd_irx); LOAD(iomanx_irx); LOAD(filexio_irx);
    LOAD(bdm_irx); LOAD(fatfs_irx); LOAD(usbmass_irx);
    fileXioInit();
    SifLoadModule("rom0:SIO2MAN", 0, NULL);
    SifLoadModule("rom0:PADMAN", 0, NULL);
    padInit(0);
    padPortOpen(0, 0, padbuf);
    PS2KbdInit();
    PS2KbdSetReadmode(PS2KBD_READMODE_RAW);
    PS2KbdSetBlockingMode(PS2KBD_NONBLOCKING);
    sleep(3);   /* give the USB drive time to appear */
    for (;;) {
        char src[URL], dst[160], name[80];
        if (!pick_file(src, sizeof(src))) continue;
        const char *base = strrchr(src, '/');
        snprintf(name, sizeof(name), "%.70s", base ? base + 1 : src);
        char *dot = strrchr(name, '.');
        if (dot) *dot = 0;
        mkdir("mass:/Downloads", 0777);
        for (int i = 1; i < 100; i++) {
            snprintf(dst, sizeof(dst), "mass:/Downloads/%s_%d.mpg", name, i);
            FILE *old = fopen(dst, "rb");
            if (!old) break;
            fclose(old);
        }
        convert_screen("Opening file...", "");
        const char *err = convert_3gp(src, dst, convert_tick);
        convert_screen(err ? err : "Saved:", err ? "" : dst);
        sleep(5);
    }
}
