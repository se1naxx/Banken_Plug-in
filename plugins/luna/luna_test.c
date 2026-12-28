/* SPDX-License-Identifier: MIT
 * Copyright (c) 2026 Se1naxX */
/* 記録と印の試験（Linux / macOS）。作りものの画面だけを使う */
#include "luna_core.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int fails, checks;
#define CHECK(c, ...) do { checks++; if (!(c)) { fails++; printf("NG %d 行: ", __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)
static LunaHist h;
static ToolVideo v;
static uint32_t limit = 0xFFFFFFFF;
static int grow(uint32_t upto) { return upto <= limit; }
#define BIT(m, i) ((m)[(i) >> 3] >> ((i) & 7) & 1)

static void blank(void) {
    memset(&v, 0, sizeof v);
    v.structSize = sizeof v; v.lcdc = 0x91; v.bgp = 0xE4; v.flags = TOOL_VIDEO_COMPARE | TOOL_VIDEO_FIRST; v.seq = v.first = 1;
}
static void step(void) { v.seq++; v.first = v.seq; v.lost = 0; v.flags &= ~TOOL_VIDEO_FIRST; memset(v.tileMark, 0, LUNA_MARKS); }
static void put(int bank, int at, uint8_t x) {         /* 変えて、本体と同じ印をつける */
    if (v.vram[bank][at] == x) return;
    v.vram[bank][at] = x;
    int i = at < 0x1800 ? bank * 384 + at / 16 : at - 0x1800;
    uint8_t *m = at < 0x1800 ? v.tileMark : bank ? v.attrMark : v.mapMark;
    m[i >> 3] |= (uint8_t)(1 << (i & 7));
}

/* でたらめに変えて、でたらめに行き来する。前に見た絵と 1 バイトも違わないこと */
static void test_history(uint32_t cap, int frames, int hard) {
    enum { KEEP = 6000 };
    static ToolVideo *ref; if (!ref) ref = malloc(KEEP * sizeof *ref);
    h.cap = cap; luna_reset(&h); h.used = 0; blank(); srand(7);
    int bad = 0, order = 0;
    for (int f = 0; f < frames; f++) {
        if (f) { step(); int n = rand() % (hard ? 3000 : 20); while (n--) { int a = rand() % 0x2000; put(rand() & 1, a, (uint8_t)rand()); } v.scx++; v.oam[rand() % 160] = (uint8_t)rand(); }
        ref[f] = v;
        luna_add(&h, &v);
        if (rand() % 4 == 0) {
            uint32_t i = h.lo + (uint32_t)rand() % (h.hi - h.lo);
            luna_go(&h, i);
            if (memcmp(&h.view.v, &ref[i], sizeof v)) bad++;
            if (h.viewAt != i) order++;
        }
    }
    for (uint32_t i = h.hi; i-- > h.lo;) { luna_go(&h, i); if (memcmp(&h.view.v, &ref[i], sizeof v)) bad++; }
    CHECK(!bad && !order, "cap %u: %d 枚が違う", cap, bad);
    CHECK(h.hi == (uint32_t)frames && h.used <= cap, "数");
    printf("  cap %u: %d コマのうち %u コマを覚えていた\n", cap, frames, h.hi - h.lo);
}

static void test_marks(void) {
    uint32_t at;
    h.cap = 1 << 22; luna_reset(&h); blank();
    luna_add(&h, &v);
    CHECK(h.kind[0] == LK_NONE, "最初の 1 枚に印");
    step(); put(0, 0x1800 + 5 * 32 + 6, 9); luna_add(&h, &v);          /* 見えている所が変わる */
    CHECK(h.kind[1] == LK_ODD && BIT(h.cur.odd, 768 + 5 * 32 + 6), "見えている所");
    step(); put(0, 0x1800 + 5 * 32 + 6, 8); luna_add(&h, &v);          /* 2 回目はいつもの変化 */
    CHECK(h.kind[2] == LK_SAME, "くり返し");
    step(); put(0, 0x1800 + 25, 9); luna_add(&h, &v);                  /* 画面の外 */
    CHECK(h.kind[3] == LK_NONE, "画面の外");
    step(); v.scx = 48; luna_add(&h, &v);                              /* それが見えてくる */
    CHECK(h.kind[4] == LK_NONE, "スクロール");
    step(); put(0, 300 * 16, 1); luna_add(&h, &v);                     /* 使っていないタイル */
    CHECK(h.kind[5] == LK_NONE, "使っていないタイル");
    step(); v.oam[0] = 50; luna_add(&h, &v);
    CHECK(h.kind[6] == LK_NONE, "動く絵");
    step(); put(0, 9 * 16, 1); luna_add(&h, &v);                       /* 使っているタイルの絵（0x1800+25 の 9 番） */
    CHECK(h.kind[7] == LK_ODD && BIT(h.cur.odd, 9), "タイルの絵");
    step(); for (int i = 0; i < 1024; i++) put(0, 0x1800 + i, 40); luna_add(&h, &v);
    CHECK(h.kind[8] == LK_SCENE, "場面");
    CHECK(luna_find(&h, 0, 1, &at) && at == 1, "次");
    CHECK(luna_find(&h, 8, -1, &at) && at == 7, "前");
    CHECK(!luna_find(&h, 8, 1, &at), "もうない");
    /* うらのマップに描いて、入れかえる */
    blank(); v.game = 77; luna_add(&h, &v);
    step(); put(0, 0x1C00 + 4 * 32 + 4, 9); put(0, 9 * 16, 255); luna_add(&h, &v);
    CHECK(h.kind[1] == LK_NONE, "うらに描いただけ");
    step(); v.lcdc |= 8; luna_add(&h, &v);
    CHECK(h.kind[2] == LK_ODD && BIT(h.cur.odd, 768 + 1024 + 4 * 32 + 4), "入れかえで見えた変化");
    step(); v.lcdc &= ~8; luna_add(&h, &v);
    CHECK(h.kind[3] == LK_SAME, "行ったり来たり");
    blank(); v.game = 78; luna_add(&h, &v);
    for (int i = 0; i < 9; i++) { step(); luna_add(&h, &v); }
    /* 絵が抜けても、重ねた印で気づく（変わって、元に戻ったもの） */
    step(); v.first = v.seq; v.seq += 100; v.lost = 100; v.mapMark[(3 * 32 + 10) >> 3] |= 1 << ((3 * 32 + 10) & 7); luna_add(&h, &v);
    CHECK(h.kind[10] == LK_ODD && BIT(h.cur.odd, 768 + 3 * 32 + 10) && h.lost == 100, "抜けたコマの印");
    luna_go(&h, h.hi - 1); at = h.viewAt; step(); luna_add(&h, &v);
    CHECK(h.viewAt == at && h.view.v.seq + 1 == h.cur.v.seq, "止めて見ているのに動いた");
    /* 最初の 1 枚に、抜けたコマが重なっていても気づく */
    blank(); v.game = 4; v.seq = 200; v.lost = 199; v.mapMark[5] |= 1; luna_add(&h, &v);
    CHECK(h.kind[0] == LK_ODD && BIT(h.cur.odd, 768 + 40) && h.lost == 199, "最初の 1 枚の印");
    /* リセット：前の記録は残らない */
    uint32_t used = h.used; h.mem[0] = 1;
    blank(); v.game = 5; luna_add(&h, &v);
    int left = 0; for (uint32_t i = 0; i < used; i++) left |= h.mem[i];
    CHECK(h.hi == 1 && !left && !h.lost, "消えていない");
}

int main(int argc, char **argv) {
    (void)argc; (void)argv;
    h.mem = calloc(1, 1 << 26); h.at = calloc(LUNA_FRAMES, 4); h.kind = calloc(LUNA_FRAMES, 1); h.grow = grow;
    test_history(1 << 26, 3000, 0);
    test_history(300000, 6000, 0);
    test_history(100000, 3000, 1);
    limit = 200000; test_history(1 << 26, 4000, 0); limit = 0xFFFFFFFF;   /* 途中でメモリがなくなる */
    test_marks();
    static LunaUi u; luna_ui_init(&u, 0);
    luna_reset(&h); luna_paint(&u, &h);                                  /* ゲームがない窓 */
    for (int en = 0; en < 2; en++) for (int k = 0; k < 20000; k++) {      /* でたらめに押しても落ちない */
        u.en = en;
        if (k % 50 == 0) { if (!h.hi) blank(); else step(); for (int i = 0; i < 40; i++) put(rand() & 1, rand() % 0x2000, (uint8_t)rand());
            v.lcdc = (uint8_t)rand(); v.wx = (uint8_t)rand(); v.wy = (uint8_t)rand(); v.scy = (uint8_t)rand(); v.flags = (v.flags & 24) | (rand() & 7); for (int i = 0; i < 160; i++) v.oam[i] = (uint8_t)rand();
            luna_add(&h, &v); if (u.live) { luna_ui_frame(&u, &h.cur); luna_go(&h, h.hi - 1); } u.stamp = rand() & 1; luna_paint(&u, &h); }
        luna_click(&u, &h, rand() % LUNA_W, rand() % LUNA_H);
        CHECK(u.sel < 768 && h.viewAt >= h.lo && h.viewAt < (h.hi ? h.hi : 1), "場所");
        CHECK(u.textN < 90, "字の数 %d", u.textN);
    }
    printf("試験 %d、NG %d\n", checks, fails);
    return fails != 0;
}
