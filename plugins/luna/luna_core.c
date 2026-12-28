/* SPDX-License-Identifier: MIT
 * Copyright (c) 2026 Se1naxX */
#include "luna_core.h"

void *memset(void *, int, size_t);
void *memcpy(void *, const void *, size_t);

#define BIT(m, i) ((m)[(i) >> 3] >> ((i) & 7) & 1)
#define SET(m, i) ((m)[(i) >> 3] |= (uint8_t)(1 << ((i) & 7)))
#define MARK(p) ((const uint8_t *)(p)->tileMark)       /* tileMark, mapMark, attrMark は続いている */
_Static_assert(offsetof(ToolVideo, attrMark) == offsetof(ToolVideo, tileMark) + 352, "marks");
enum { M_MAP = 96 * 8, M_ATTR = M_MAP + 2048 };

/* ------------------------------------------------------------------ 記録 */

#define DIFF_MAX (sizeof(LunaPic) + sizeof(LunaPic) / 6 * 4 + 64)
static LunaPic g_pic;
static uint8_t g_diff[DIFF_MAX];

void luna_reset(LunaHist *h) {
    if (h->mem) memset(h->mem, 0, h->used);
    if (h->hi) {
        uint32_t n = h->hi < LUNA_FRAMES ? h->hi : LUNA_FRAMES;
        memset(h->at, 0, n * sizeof *h->at);
        memset(h->kind, 0, n);
    }
    h->head = h->lo = h->hi = h->viewAt = h->lost = 0;
    memset(&g_pic, 0, sizeof g_pic);
    memset(g_diff, 0, sizeof g_diff);
    memset(&h->cur, 0, sizeof h->cur);
    memset(&h->view, 0, sizeof h->view);
    memset(h->tileSeen, 0, sizeof h->tileSeen);
    memset(h->mapSeen, 0, sizeof h->mapSeen);
    memset(h->attrSeen, 0, sizeof h->attrSeen);
}

int luna_visible(const ToolVideo *v, uint8_t cells[256]) {
    memset(cells, 0, 256);
    if (!(v->lcdc & 0x80)) return 0;                   /* 画面が消えている */
    int color = (v->flags & TOOL_VIDEO_COLOR) != 0, n = 0;
    if (!color && !(v->lcdc & 1)) return 0;            /* 初代では、背景とウィンドウが出ない */
    int win = (v->lcdc & 0x20) && v->wy < 144 && v->wx < 167;
    int bg = v->lcdc & 8 ? 1024 : 0;
    for (int y = 0; y < 144; y += 1) {
        int my = (y + v->scy) & 255;
        if (y && (my & 7)) continue;                   /* マスの行が変わる所だけ */
        for (int x = 0; x < 160; x++) {
            int mx = (x + v->scx) & 255;
            if (x && (mx & 7)) continue;
            /* マス全体がウィンドウの下なら、見えていない */
            if (win && y >= v->wy && x >= v->wx - 7) break;
            SET(cells, bg + (my >> 3) * 32 + (mx >> 3));
        }
    }
    if (win) {
        int base = v->lcdc & 0x40 ? 1024 : 0;
        for (int y = 0; y <= (143 - v->wy) >> 3; y++)
            for (int x = 0; x <= (166 - v->wx) >> 3 && x < 32; x++) SET(cells, base + y * 32 + x);
    }
    for (int i = 0; i < 2048; i++) n += BIT(cells, i);
    return n;
}

/* マスが指すタイルの番号（0-767） */
static int cell_tile(const ToolVideo *v, int c) {
    int t = v->vram[0][0x1800 + c], b = v->flags & TOOL_VIDEO_COLOR ? v->vram[1][0x1800 + c] >> 3 & 1 : 0;
    if (!(v->lcdc & 0x10) && t < 128) t += 256;
    return b * 384 + t;
}

/* うらのマップに描いておいて、表と入れかえるゲームがある（LCDC のマップの切りかえ）。
 * 書いた時は見えていないので、入れかわったコマで、同じ場所にあったマスとくらべる。1 = 絵か属性がちがう */
static int swapped(const LunaHist *h, const LunaPic *p, const uint8_t *cells, const uint8_t *was, int c) {
    const ToolVideo *a = &h->cur.v, *b = &p->v;
    int o = c ^ 1024;
    if (BIT(was, c) || !BIT(was, o) || BIT(cells, o) || a->scx != b->scx || a->scy != b->scy || a->wx != b->wx || a->wy != b->wy) return 0;
    int s = cell_tile(a, o), t = cell_tile(b, c);
    if ((b->flags & TOOL_VIDEO_COLOR) && a->vram[1][0x1800 + o] != b->vram[1][0x1800 + c]) return 1;
    const uint8_t *x = a->vram[s / 384] + s % 384 * 16, *y = b->vram[t / 384] + t % 384 * 16;
    for (int i = 0; i < 16; i++) if (x[i] != y[i]) return 1;
    return 0;
}

/* 印を「いつもの」と「いつもと違う」に分ける。画面に見えている所だけを見る */
static int judge(LunaHist *h, LunaPic *p, int first) {
    static uint8_t cells[256], was[256];
    const uint8_t *m = MARK(&p->v);
    int seen = luna_visible(&p->v, cells), before = luna_visible(&h->cur.v, was), hit = 0, odd = 0;
    if (!seen || (first && !p->v.lost)) return LK_NONE;
    if (first) memcpy(was, cells, sizeof was);          /* 最初の 1 枚に、抜けたコマの印が重なっている */
    else if (!before) goto scene;                           /* 消えていた画面がついた */
    for (int c = 0; c < 2048; c++) {
        if (!BIT(cells, c)) continue;
        int t = cell_tile(&p->v, c);
        hit += (BIT(was, c) && (BIT(m, M_MAP + c) || BIT(m, M_ATTR + c))) || BIT(m, t) || (!first && swapped(h, p, cells, was, c));
    }
    if (hit * 3 > seen) goto scene;                    /* 見えている所の 3 分の 1 より多い [仮] */
    static uint8_t tiles[96];
    memset(tiles, 0, sizeof tiles);
    for (int c = 0; c < 2048; c++) {
        if (!BIT(cells, c)) continue;
        SET(tiles, cell_tile(&p->v, c));
        /* いま見えはじめたマスは、スクロールの分かもしれない。印をつけない */
        if (!first && swapped(h, p, cells, was, c)) {
            SET(p->v.mapMark, c);                      /* 画面の上では、ここが変わった。こちらの写しにだけ、細いわくの印を足す */
            if (!h->mapSeen[c] && !h->mapSeen[c ^ 1024]) { h->mapSeen[c] = h->mapSeen[c ^ 1024] = 1; SET(p->odd, M_MAP + c); odd++; }
            continue;
        }
        if (!BIT(was, c)) continue;
        if (BIT(m, M_MAP + c)) { if (!h->mapSeen[c]) { h->mapSeen[c] = 1; SET(p->odd, M_MAP + c); odd++; } }
        if (BIT(m, M_ATTR + c)) { if (!h->attrSeen[c]) { h->attrSeen[c] = 1; SET(p->odd, M_ATTR + c); odd++; } }
    }
    for (int t = 0; t < 768; t++)
        if (BIT(tiles, t) && BIT(m, t) && !h->tileSeen[t]) { h->tileSeen[t] = 1; SET(p->odd, t); odd++; }
    return odd ? LK_ODD : hit ? LK_SAME : LK_NONE;
scene:
    memset(h->tileSeen, 0, sizeof h->tileSeen);
    memset(h->mapSeen, 0, sizeof h->mapSeen);
    memset(h->attrSeen, 0, sizeof h->attrSeen);
    return LK_SCENE;
}

/* 違いの形：{u16 場所, u16 長さ, 長さ分の XOR} のくり返し。場所と長さが 0 で終わり */
static uint32_t diff(const uint8_t *a, const uint8_t *b, uint8_t *o) {
    uint32_t n = 0, i = 0, size = sizeof(LunaPic);
    while (i < size) {
        if (a[i] == b[i]) { i++; continue; }
        uint32_t s = i, e = i + 1;
        for (uint32_t j = e; j < size && j < e + 5; j++) if (a[j] != b[j]) e = j + 1;   /* 近い違いはつなぐ */
        o[n] = (uint8_t)s; o[n + 1] = (uint8_t)(s >> 8); o[n + 2] = (uint8_t)(e - s); o[n + 3] = (uint8_t)((e - s) >> 8); n += 4;
        for (; s < e; s++) o[n++] = a[s] ^ b[s];
        i = e;
    }
    o[n] = o[n + 1] = o[n + 2] = o[n + 3] = 0;
    return n + 4;
}
static void flip(LunaPic *p, const uint8_t *d) {
    uint8_t *b = (uint8_t *)p;
    for (;;) {
        uint32_t s = d[0] | (uint32_t)d[1] << 8, n = d[2] | (uint32_t)d[3] << 8;
        if (!n) return;
        d += 4;
        while (n--) b[s++] ^= *d++;
    }
}
#define AT(h, i) ((h)->at[(i) % LUNA_FRAMES])
#define KIND(h, i) ((h)->kind[(i) % LUNA_FRAMES])

static void drop(LunaHist *h) {
    if (h->viewAt == h->lo) { flip(&h->view, h->mem + AT(h, h->lo + 1)); h->viewAt++; }
    h->lo++;
}

void luna_add(LunaHist *h, const ToolVideo *v) {
    int first = h->hi == 0 || (v->flags & TOOL_VIDEO_FIRST) || v->game != h->cur.v.game;
    if (first) luna_reset(h);
    memset(&g_pic, 0, sizeof g_pic);
    g_pic.v = *v;
    g_pic.v.left = 0;                                  /* 受け取りの都合の数。覚えない */
    h->lost += v->lost;
    int k = judge(h, &g_pic, first);
    if (first) {
        h->cur = h->view = g_pic;
        KIND(h, 0) = (uint8_t)k;
        h->hi = 1;
        return;
    }
    uint32_t n = diff((const uint8_t *)&h->cur, (const uint8_t *)&g_pic, g_diff);
    if (n > h->cap) { luna_reset(h); luna_add(h, v); return; }
    if (h->head + n > h->used && h->head + n <= h->cap) {
        if (!h->grow || h->grow(h->head + n)) h->used = h->head + n;
        else h->cap = h->used;                         /* もうメモリがない：ここまでの大きさで回す */
    }
    if (n > h->cap) { luna_reset(h); luna_add(h, v); return; }
    if (h->head + n > h->cap) {                        /* 先頭へもどる。前の周の残りは、先頭の分より古いので、先に捨てる */
        while (h->hi - h->lo > 1 && AT(h, h->lo + 1) >= h->head) drop(h);
        h->head = 0;
    }
    h->cur = g_pic;
    /* これから書く所にある、古いコマを捨てる。違い i は「i-1 から i」なので、lo の違いはもう使わない */
    while (h->hi - h->lo > 1 && (h->hi - h->lo >= LUNA_FRAMES - 1 || (AT(h, h->lo + 1) >= h->head && AT(h, h->lo + 1) < h->head + n)))
        drop(h);
    memcpy(h->mem + h->head, g_diff, n);
    AT(h, h->hi) = h->head;
    KIND(h, h->hi) = (uint8_t)k;
    h->head += n;
    h->hi++;                                           /* view は動かさない。生中継なら、窓が luna_go で進める */
}

void luna_go(LunaHist *h, uint32_t i) {
    if (!h->hi) return;
    if (i < h->lo) i = h->lo;
    if (i >= h->hi) i = h->hi - 1;
    uint32_t far = i > h->viewAt ? i - h->viewAt : h->viewAt - i;
    if (h->hi - 1 - i < far) { h->view = h->cur; h->viewAt = h->hi - 1; }
    while (h->viewAt < i) flip(&h->view, h->mem + AT(h, ++h->viewAt));
    while (h->viewAt > i) flip(&h->view, h->mem + AT(h, h->viewAt--));
}

int luna_find(const LunaHist *h, uint32_t from, int dir, uint32_t *out) {
    for (uint32_t i = from;;) {
        if (dir < 0 ? i <= h->lo : i + 1 >= h->hi) return 0;
        i = dir < 0 ? i - 1 : i + 1;
        if (KIND(h, i) >= LK_ODD) { *out = i; return 1; }
    }
}

/* ------------------------------------------------------------------ 窓の絵 */

enum { C_FACE = 0xF0F0F0, C_WHITE = 0xFFFFFF, C_INK = 0x18181C, C_SUB = 0x606068, C_LINE = 0xC4C4C8, C_BLUE = 0x0066CC,
       C_RED = 0xD6483C, C_ODD = 0xE26A00, C_SAME = 0xF0B870, C_SCENE = 0x8C8C94, C_BAR = 0xCECED4 };
enum { TX = 20, TY = 88, TZ = 17, MX = 326, MY = 84, PX = 860, BARX = 226, BARW = 720, BARY = 636,
       SX = MX + 16, SY = MY + 40 };                   /* 大きく見る時の、画面の左上（3 倍。まわりも少し見せる） */

static struct { int x0, y0, x1, y1; } g_clip = { 0, 0, LUNA_W, LUNA_H };   /* この外には描かない */
static void clip(int x, int y, int w, int hh) { g_clip.x0 = x; g_clip.y0 = y; g_clip.x1 = x + w; g_clip.y1 = y + hh; }
static void unclip(void) { clip(0, 0, LUNA_W, LUNA_H); }
static void box(LunaUi *u, int x, int y, int w, int hh, uint32_t c) {
    for (int j = y < g_clip.y0 ? g_clip.y0 : y; j < y + hh && j < g_clip.y1; j++)
        for (int i = x < g_clip.x0 ? g_clip.x0 : x; i < x + w && i < g_clip.x1; i++) u->px[j * LUNA_W + i] = c;
}
static void edge(LunaUi *u, int x, int y, int w, int hh, int t, uint32_t c) {
    box(u, x, y, w, t, c); box(u, x, y + hh - t, w, t, c); box(u, x, y, t, hh, c); box(u, x + w - t, y, t, hh, c);
}
static LChar *cat(LChar *o, const LChar *s) { while (*s) *o++ = *s++; *o = 0; return o; }
static LChar *num(LChar *o, uint32_t v, int base, int width) {
    LChar b[12]; int n = 0;
    do { b[n++] = (LChar)u"0123456789ABCDEF"[v % (uint32_t)base]; v /= (uint32_t)base; } while (v);
    while (n < width) b[n++] = '0';
    while (n) *o++ = b[--n];
    *o = 0;
    return o;
}
static LChar *say(LunaUi *u, int x, int y, int size, uint32_t c, int align, const LChar *s) {
    static LunaText spare;
    LunaText *t = u->textN < (int)(sizeof u->text / sizeof *u->text) ? &u->text[u->textN++] : &spare;
    t->x = x; t->y = y; t->size = size; t->color = c; t->align = align;
    return cat(t->s, s);
}
#define TR(ja, e) (u->en ? (const LChar *)(e) : (const LChar *)(ja))

static uint32_t rgb555(const uint8_t *p) {
    uint32_t c = p[0] | (uint32_t)p[1] << 8, r = c & 31, g = c >> 5 & 31, b = c >> 10 & 31;
    return (r << 3 | r >> 2) << 16 | (g << 3 | g >> 2) << 8 | (b << 3 | b >> 2);
}
static const uint32_t GRAY[4] = { 0xE8F0D8, 0xA0B888, 0x587050, 0x182820 };
static void pal_dmg(uint32_t o[4], uint8_t r) { for (int i = 0; i < 4; i++) o[i] = GRAY[r >> (i * 2) & 3]; }
static void pal_cgb(uint32_t o[4], const uint8_t *p, int n) { for (int i = 0; i < 4; i++) o[i] = rgb555(p + n * 8 + i * 2); }

/* タイル 1 枚。t = 0-767、f = 1 左右 2 上下の裏返し */
static void tile(LunaUi *u, const ToolVideo *v, int t, int x, int y, int z, int f, const uint32_t c[4]) {
    const uint8_t *d = v->vram[t / 384] + t % 384 * 16;
    for (int j = 0; j < 8; j++) {
        int r = f & 2 ? 7 - j : j, a = d[r * 2], b = d[r * 2 + 1];
        for (int i = 0; i < 8; i++) {
            int s = f & 1 ? i : 7 - i;
            uint32_t q = c[(a >> s & 1) | (b >> s & 1) << 1];
            box(u, x + i * z, y + j * z, z, z, q);
        }
    }
}
static void tile_at(int t, int *x, int *y) { t %= 384; *x = TX + t % 16 * 18; *y = TY + t / 16 * TZ + t / 128 * 6; }
static int map_shown(const LunaUi *u, const ToolVideo *v) { return u->map ? u->map - 1 : v->lcdc >> 3 & 1; }

/* 押せる所 */
typedef struct { int id, x, y, w, h; } Hot;
static const Hot HOT[] = {
    { LB_LIVE, 16, 10, 110, 28 }, { LB_VIEWBOX, 144, 12, 190, 24 }, { LB_GRID, 342, 12, 74, 24 }, { LB_MARK, 424, 12, 156, 24 },
    { LB_COLOR, 590, 10, 128, 28 }, { LB_BLINK, 732, 12, 70, 24 },
    { LB_GRAY, 812, 12, 110, 24 },
    { LB_BANK, 210, 54, 100, 22 }, { LB_WHOLE, 378, 54, 150, 22 }, { LB_MAP, 700, 54, 138, 22 },
    { LB_PREVODD, 16, 622, 58, 28 }, { LB_PREV, 80, 622, 32, 28 }, { LB_NEXT, 116, 622, 32, 28 }, { LB_NEXTODD, 154, 622, 58, 28 },
};
static const Hot *hot(int id) { for (unsigned i = 0; i < sizeof HOT / sizeof *HOT; i++) if (HOT[i].id == id) return &HOT[i]; return HOT; }
static void button(LunaUi *u, int id, const LChar *s, int size) {
    const Hot *b = hot(id);
    box(u, b->x, b->y, b->w, b->h, 0xFCFCFC); edge(u, b->x, b->y, b->w, b->h, 1, C_LINE);
    say(u, b->x + b->w / 2, b->y + b->h / 2, size, C_INK, 2, s);
}
static void check(LunaUi *u, int id, int on, const LChar *s) {
    const Hot *b = hot(id); int x = b->x, y = b->y + 4;
    box(u, x, y, 16, 16, on ? C_BLUE : C_WHITE); edge(u, x, y, 16, 16, 1, on ? C_BLUE : 0x828288);
    if (on) for (int i = 0; i < 9; i++) box(u, x + 3 + i, y + (i < 3 ? 7 + i : 12 - i), 2, 2, C_WHITE);
    say(u, x + 23, b->y + 12, 13, C_INK, 3, s);
}

/* スタンプ。lunA の 4 文字を、ななめに、浮きぼりで重ねる */
static const uint8_t FONT[4][9] = {
    { 4, 4, 4, 4, 4, 4, 4, 0, 0 }, { 0, 0, 17, 17, 17, 19, 13, 0, 0 }, { 0, 0, 22, 25, 17, 17, 17, 0, 0 }, { 14, 17, 17, 31, 17, 17, 17, 0, 0 },
};
static int stamp_ink(int x, int y) {
    /* 約 25 度まわす（9/10、4/10）。1 文字の点は 4 ドット */
    int a = (x * 9 - y * 4) / 10 + 4000, b = (x * 4 + y * 9) / 10 + 4000;
    int row = b / 64; a += row % 2 * 80;
    int cx = a % 160 / 4, cy = b % 64 / 4;
    if (cx >= 24 || cy >= 7) return 0;
    return cx % 6 < 5 && FONT[cx / 6][cy] >> (4 - cx % 6) & 1;
}
/* 絵のない所にも、わざと押す（リコの決まり）。タイルだけを切り出しにくくするため */
static void stamp(LunaUi *u, int x, int y, int w, int hh) {
    for (int j = 0; j < hh; j++) for (int i = 0; i < w; i++) {
        int a = stamp_ink(i, j), b = stamp_ink(i + 1, j + 1);
        if (!a && !b) continue;
        uint32_t *p = &u->px[(y + j) * LUNA_W + x + i], t = a ? 0xFFFFFF : 0;
        uint32_t o = 0;
        for (int s = 0; s < 24; s += 8) o |= (((*p >> s & 255) * 5 + (t >> s & 255) * 5) / 10) << s;
        *p = o;
    }
}

/* 1 色だけのタイル（無地） */
static int flat(const ToolVideo *v, int t) {
    const uint8_t *d = v->vram[t / 384] + t % 384 * 16;
    for (int i = 0; i < 16; i++) if (d[i] != d[i & 1] || (d[i] != 0 && d[i] != 255)) return 0;
    return 1;
}

void luna_ui_init(LunaUi *u, int en) {
    memset(u, 0, sizeof *u);
    u->en = en; u->live = u->viewBox = u->marks = 1; u->sel = -1; u->why = TOOL_VIDEO_E_EMPTY;
}

void luna_ui_frame(LunaUi *u, const LunaPic *p) {
    const uint8_t *m = MARK(&p->v);
    for (int i = 0; i < 2048; i++) {
        if (u->ageMap[i] & 127) u->ageMap[i]--; else u->ageMap[i] = 0;
        if (BIT(p->odd, M_MAP + i) || BIT(p->odd, M_ATTR + i)) u->ageMap[i] = 128 | 60;
        else if ((BIT(m, M_MAP + i) || BIT(m, M_ATTR + i)) && !(u->ageMap[i] & 128)) u->ageMap[i] = 20;
    }
    for (int i = 0; i < 768; i++) {
        if (u->ageTile[i] & 127) u->ageTile[i]--; else u->ageTile[i] = 0;
        if (BIT(p->odd, i)) u->ageTile[i] = 128 | 60;
        else if (BIT(m, i) && !(u->ageTile[i] & 128)) u->ageTile[i] = 20;
    }
}

/* 印の強さ：0 なし 1 いつもの 2 いつもと違う */
static int lv_map(const LunaUi *u, const LunaPic *p, const uint8_t *cells, int c) {
    if (!BIT(cells, c)) return 0;                      /* 見えていない所は、スクロールの書き足し。印をつけない */
    if (u->live) return u->ageMap[c] & 128 ? 2 : u->ageMap[c] ? 1 : 0;
    const uint8_t *m = MARK(&p->v);
    return BIT(p->odd, M_MAP + c) || BIT(p->odd, M_ATTR + c) ? 2 : BIT(m, M_MAP + c) || BIT(m, M_ATTR + c);
}
static int lv_tile(const LunaUi *u, const LunaPic *p, int t) {
    if (u->live) return u->ageTile[t] & 128 ? 2 : u->ageTile[t] ? 1 : 0;
    return BIT(p->odd, t) ? 2 : BIT(MARK(&p->v), t);
}
/* 後ろの反対色：マスの平均をとり、赤・緑・青のそれぞれを、遠い方のはしにする。灰色の上でも、かならず差が出る */
static uint32_t opposite(const LunaUi *u, int x, int y, int z) {
    uint32_t r = 0, g = 0, b = 0, n = 0;
    for (int j = y; j < y + z; j++) for (int i = x; i < x + z; i++) {
        if (i < g_clip.x0 || i >= g_clip.x1 || j < g_clip.y0 || j >= g_clip.y1) continue;
        uint32_t c = u->px[j * LUNA_W + i];
        n++; r += c >> 16 & 255; g += c >> 8 & 255; b += c & 255;
    }
    return (r < 128 * n ? 0xFF0000u : 0) | (g < 128 * n ? 0xFF00u : 0) | (b < 128 * n ? 0xFFu : 0);
}
/* 太いわく = いつもと違う、細いわく = 変わった所。点滅するのは太い方だけ */
static void ring(LunaUi *u, int x, int y, int z, int lv, uint32_t opp) {
    if (lv == 2 && !(u->blink && u->off)) {
        edge(u, x - 1, y - 1, z + 2, z + 2, 2, u->orange ? C_ODD : opp);
        if (!u->orange) edge(u, x + 1, y + 1, z - 2, z - 2, 1, opp ^ 0xFFFFFF);   /* 1 マスの中に 2 色ある時も見えるように、内側に逆の線 */
    } else if (lv == 1) edge(u, x, y, z, z, 1, u->orange ? C_SAME : opp);
}

static int window_on(const ToolVideo *v) {
    return (v->lcdc & 0x20) && v->wy < 144 && v->wx < 167 && ((v->flags & TOOL_VIDEO_COLOR) || (v->lcdc & 1));
}
/* 画面のドット (x, y) にあるマス */
static int screen_cell(const ToolVideo *v, int x, int y) {
    if (window_on(v) && x >= v->wx - 7 && y >= v->wy && x >= 0 && x < 160 && y < 144)
        return (v->lcdc & 0x40 ? 1024 : 0) + ((y - v->wy) >> 3) * 32 + ((x - v->wx + 7) >> 3);
    return (v->lcdc & 8 ? 1024 : 0) + (((y + v->scy) >> 3) & 31) * 32 + (((x + v->scx) >> 3) & 31);
}
static void pal_of(uint32_t c[4], const LunaUi *u, const ToolVideo *v, int q) {
    if (u->gray) pal_dmg(c, 0xE4); else if (v->flags & TOOL_VIDEO_COLOR) pal_cgb(c, v->bgPalette, q); else pal_dmg(c, v->bgp);
}
/* マップの 1 マス。pass 0 = 絵、1 = わく */
static void cell(LunaUi *u, const LunaPic *p, const uint8_t *cells, int i, int x, int y, int z, int pass, int uses) {
    static uint32_t opp[2048];
    const ToolVideo *v = &p->v;
    int t = cell_tile(v, i), a = v->flags & TOOL_VIDEO_COLOR ? v->vram[1][0x1800 + i] : 0, w = z * 8;
    if (!pass) {
        uint32_t c[4];
        pal_of(c, u, v, a & 7);
        tile(u, v, t, x, y, z, a >> 5 & 3, c);
        opp[i] = opposite(u, x, y, w);
        return;
    }
    if (u->grid) { box(u, x, y, w, 1, 0x90A0B0); box(u, x, y, 1, w, 0x90A0B0); }
    if (t == u->sel && uses <= 200) edge(u, x, y, w, w, z - 1, C_BLUE);
    int l = lv_map(u, p, cells, i);
    if (!l && BIT(cells, i)) l = lv_tile(u, p, t);     /* 絵が変わったタイルを使っているマス */
    if (u->marks) ring(u, x, y, w, l, opp[i]);
}

static void paint_time(LunaUi *u, const LunaHist *h) {
    LChar *o;
    button(u, LB_PREVODD, TR(u"◀ 印", u"◀ mark"), 12); button(u, LB_PREV, u"◀", 12);
    button(u, LB_NEXT, u"▶", 12); button(u, LB_NEXTODD, TR(u"印 ▶", u"mark ▶"), 12);
    say(u, 114, 654, 12, C_SUB, 4, TR(u"1 コマ", u"1 frame"));
    box(u, BARX, BARY - 3, BARW, 6, C_BAR);
    uint32_t n = h->hi - h->lo;
    if (n > 1) {
        int at = (int)((uint64_t)(h->viewAt - h->lo) * (BARW - 1) / (n - 1));
        box(u, BARX, BARY - 3, at, 6, C_BLUE);
        for (int x = 0; x < BARW; x++) {               /* 1 ドットに入るコマの中で、いちばん強い印 */
            uint32_t a = h->lo + (uint32_t)((uint64_t)n * (uint32_t)x / BARW), b = h->lo + (uint32_t)((uint64_t)n * (uint32_t)(x + 1) / BARW);
            int odd = 0, scene = 0;
            for (uint32_t i = a; i < b || i == a; i++) { odd |= KIND(h, i) == LK_ODD; scene |= KIND(h, i) == LK_SCENE; }
            if (scene) box(u, BARX + x, BARY - 14, 1, 9, C_SCENE);
            if (odd) box(u, BARX + x, BARY - 14, 2, 9, C_ODD);
        }
        box(u, BARX + at - 7, BARY - 8, 15, 16, C_BLUE); box(u, BARX + at - 4, BARY - 5, 9, 10, C_WHITE);
        uint32_t t = h->cur.v.seq - h->view.v.seq;     /* 抜けたコマも数える */
        t = t * 1000 / 5973;
        int lx = BARX + at; if (lx < BARX + 110) lx = BARX + 110; if (lx > BARX + BARW - 70) lx = BARX + BARW - 70;
        if (!u->live) { o = say(u, lx, 654, 12, C_INK, 4, u""); o = num(o, t / 10, 10, 1); o = cat(o, u"."); o = num(o, t % 10, 10, 1); cat(o, TR(u" 秒前", u" s ago")); }
        else if (n) { t = h->hi - h->lo; o = say(u, BARX, 654, 12, C_SUB, 0, TR(u"おぼえている長さ ", u"Kept: ")); o = num(o, t / 60, 10, 1); cat(o, TR(u" 秒", u" s")); }
        say(u, BARX + BARW, 654, 12, C_SUB, 1, TR(u"今", u"now"));
    }
    box(u, 964, 620, 8, 8, C_ODD); say(u, 978, 624, 12, C_INK, 3, TR(u"いつもと違う（太いわく）", u"unusual (thick)"));
    box(u, 964, 638, 8, 8, C_SAME); say(u, 978, 642, 12, C_SUB, 3, TR(u"変わった所（細いわく）", u"changed (thin)"));
    box(u, 964, 656, 8, 8, C_SCENE); say(u, 978, 660, 12, C_SUB, 3, TR(u"場面が切りかわった", u"scene change"));
}

void luna_paint(LunaUi *u, const LunaHist *h) {
    static uint8_t cells[256], pals[768];
    const LunaPic *p = &h->view; const ToolVideo *v = &p->v;
    int color = (v->flags & TOOL_VIDEO_COLOR) != 0, have = h->hi != 0;
    uint32_t c[4]; LChar *o;
    u->textN = 0;
    box(u, 0, 0, LUNA_W, LUNA_H, C_FACE);
    button(u, LB_LIVE, u->live ? TR(u"止めて見る", u"Freeze view") : TR(u"今にもどる", u"Back to now"), 13);
    check(u, LB_VIEWBOX, u->viewBox, TR(u"画面に出ている所をかこむ", u"Show the screen area"));
    check(u, LB_GRID, u->grid, TR(u"ます目", u"Grid"));
    check(u, LB_MARK, u->marks, TR(u"「変わったよ」の印", u"Mark changes"));
    button(u, LB_COLOR, u->orange ? TR(u"わく：オレンジ", u"Marks: orange") : TR(u"わく：反対色", u"Marks: contrast"), 12);
    check(u, LB_BLINK, u->blink, TR(u"点滅", u"Blink"));
    check(u, LB_GRAY, u->gray, TR(u"灰色で見る", u"Gray"));
    if (have) {
        o = say(u, LUNA_W - 16, 686, 12, C_SUB, 1, v->flags & TOOL_VIDEO_LINK ? TR(u"2P の通信中：1P の画面", u"Linked play: screen of 1P") : TR(u"1P の画面", u"Screen of 1P"));
        if (u->live && v->flags & TOOL_VIDEO_STOPPED) cat(o, TR(u"（ゲームは止まっています）", u" (game stopped)"));
        else if (!u->live) cat(o, TR(u"（前のコマを見ています）", u" (looking back)"));
    }
    say(u, 16, 58, 14, C_INK, 0, TR(u"タイル", u"Tiles")); say(u, MX, 58, 14, C_INK, 0, TR(u"マップ", u"Map"));
    say(u, PX, 58, 14, C_INK, 0, TR(u"えらんだタイル", u"Selected tile"));
    box(u, 16, 84, 296, 24 * TZ + 20, C_WHITE); edge(u, 15, 83, 298, 24 * TZ + 22, 1, C_LINE);
    edge(u, MX - 1, MY - 1, 514, 514, 1, C_LINE);
    edge(u, PX - 1, 83, 162, 162, 1, C_LINE);

    if (!have) {
        const LChar *a = TR(u"ゲームを開くと、ここに出ます", u"Open a game to see it here"), *b = u"";
        if (u->why == 1) { a = TR(u"この MusashiGB では、まだ使えません", u"This MusashiGB is too old for lunA"); b = TR(u"新しい MusashiGB にしてください", u"Please update MusashiGB"); }
        else if (u->why == TOOL_VIDEO_E_OLD_CORE) { a = TR(u"gb.dll が古いので、見られません", u"gb.dll is too old"); b = TR(u"MusashiGB と同じ版の gb.dll にしてください", u"Use the gb.dll that came with MusashiGB"); }
        else if (u->why == TOOL_VIDEO_E_BUSY) a = TR(u"別の道具が見張っています", u"Another tool is watching");
        say(u, MX + 256, 320, 15, C_INK, 2, a); say(u, MX + 256, 346, 13, C_SUB, 2, b);
        goto foot;
    }
    luna_visible(v, cells);
    /* タイルの色は、マップで使っている色にする。使っていなければ灰色 */
    memset(pals, 255, sizeof pals);
    for (int i = 0; i < 2048; i++) { int t = cell_tile(v, i), q = v->vram[1][0x1800 + i] & 7; if (pals[t] == 255) pals[t] = (uint8_t)q; }
#define BGPAL(q) do { if (!color) pal_dmg(c, v->bgp); else if ((q) == 255) pal_dmg(c, 0xE4); else pal_cgb(c, v->bgPalette, q); if (u->gray) pal_dmg(c, 0xE4); } while (0)
    if (u->sel < 0) {                                  /* 何もえらんでいない時は、画面のまんなかに近い、無地でないタイル */
        for (int i = 0; i < 360 && u->sel < 0; i++) {
            int k = (i + 190) % 360, t = cell_tile(v, screen_cell(v, k % 20 * 8, k / 20 * 8));
            if (!flat(v, t)) u->sel = t;
        }
    }
    static uint32_t oppTile[384];
    int bank = color ? u->bank : 0, nMap = 0, nTile = 0, nOdd = 0;
    for (int i = 0; i < 384; i++) {
        int x, y, t = bank * 384 + i; tile_at(i, &x, &y);
        BGPAL(pals[t]); tile(u, v, t, x, y, 2, 0, c);
        oppTile[i] = opposite(u, x, y, 16);
    }
    if (u->stamp) stamp(u, 16, 84, 296, 24 * TZ + 20);
    for (int i = 0; i < 384; i++) {
        int x, y, t = bank * 384 + i; tile_at(i, &x, &y);
        if (t == u->sel) edge(u, x - 2, y - 2, 20, 20, 2, C_BLUE);
        if (u->marks) ring(u, x, y, 16, lv_tile(u, p, t), oppTile[i]);
    }
    for (int i = 0; i < 2048; i++) { int l = lv_map(u, p, cells, i); nMap += l > 0; nOdd += l == 2; }
    for (int i = 0; i < 768; i++) { int l = lv_tile(u, p, i); nTile += l > 0; nOdd += l == 2; }
    u->odd = nOdd > 0;
    int ms = map_shown(u, v) * 1024, uses = 0;
    for (int i = 0; i < 2048; i++) uses += cell_tile(v, i) == u->sel;
    /* マップ。1 回目は絵、2 回目はわく（となりの絵で、わくが消えないように） */
    for (int pass = 0; pass < 2; pass++) {
        if (pass && u->stamp) { unclip(); stamp(u, MX, MY, 512, 512); }
        if (u->whole) {
            clip(MX, MY, 512, 512);
            for (int i = 0; i < 1024; i++) cell(u, p, cells, ms + i, MX + i % 32 * 16, MY + i / 32 * 16, 2, pass, uses);
        } else {
            clip(MX, MY, 512, 512);
            int gx = (v->scx - 6) >> 3, gy = (v->scy - 14) >> 3, bg = v->lcdc & 8 ? 1024 : 0;
            for (int j = gy; j < gy + 24; j++) for (int i = gx; i < gx + 24; i++)
                cell(u, p, cells, bg + (j & 31) * 32 + (i & 31), SX + (i * 8 - v->scx) * 3, SY + (j * 8 - v->scy) * 3, 3, pass, uses);
            if (window_on(v)) {                        /* 画面では、ウィンドウが背景の上に重なる */
                int x0 = v->wx < 7 ? 0 : v->wx - 7;
                clip(SX + x0 * 3, SY + v->wy * 3, (160 - x0) * 3, (144 - v->wy) * 3);
                for (int j = 0; j <= (143 - v->wy) >> 3; j++) for (int i = 0; i < 21; i++)
                    cell(u, p, cells, (v->lcdc & 0x40 ? 1024 : 0) + j * 32 + i, SX + (v->wx - 7 + i * 8) * 3, SY + (v->wy + j * 8) * 3, 3, pass, uses);
            }
        }
    }
    unclip();
    if (u->viewBox && !u->whole) edge(u, SX - 3, SY - 3, 486, 438, 3, C_RED);
    if (u->viewBox && u->whole && map_shown(u, v) == (v->lcdc >> 3 & 1)) {
        for (int i = 0; i < 320; i++) for (int k = 0; k < 3; k++) {
            int x = MX + ((v->scx * 2 + i) & 511), a = MY + ((v->scy * 2 + k) & 511), b = MY + ((v->scy * 2 + 287 - k) & 511);
            u->px[a * LUNA_W + x] = u->px[b * LUNA_W + x] = C_RED;
        }
        for (int i = 0; i < 288; i++) for (int k = 0; k < 3; k++) {
            int y = MY + ((v->scy * 2 + i) & 511), a = MX + ((v->scx * 2 + k) & 511), b = MX + ((v->scx * 2 + 319 - k) & 511);
            u->px[y * LUNA_W + a] = u->px[y * LUNA_W + b] = C_RED;
        }
    }
    if (color) button(u, LB_BANK, bank ? TR(u"バンク 1", u"Bank 1") : TR(u"バンク 0", u"Bank 0"), 12);
    else say(u, 312, 60, 12, C_SUB, 1, TR(u"384 こ", u"384"));
    static const LChar *const MJ[3] = { u"", u"$9800", u"$9C00" };
    button(u, LB_WHOLE, u->whole ? TR(u"画面の所を大きく", u"Zoom to the screen") : TR(u"32 × 32 の全体を見る", u"Whole 32 x 32 map"), 12);
    if (u->whole) { const Hot *b = hot(LB_MAP); button(u, LB_MAP, u"", 12); u->textN--;
      o = say(u, b->x + b->w / 2, b->y + b->h / 2, 12, C_INK, 2, u->map ? u"" : TR(u"自動：", u"Auto: ")); cat(o, MJ[map_shown(u, v) + 1]); }

    /* えらんだタイル */
    if (u->sel >= 0) {
        int t = u->sel;
        BGPAL(pals[t]); tile(u, v, t, PX, 84, 20, 0, c);
        say(u, PX + 172, 88, 12, C_SUB, 0, TR(u"番号", u"No.")); num(say(u, PX + 172, 104, 14, C_INK, 0, u""), (uint32_t)t % 384, 10, 1);
        say(u, PX + 172, 130, 12, C_SUB, 0, TR(u"場所", u"At")); o = say(u, PX + 172, 146, 14, C_INK, 0, u""); if (color) { o = num(o, (uint32_t)t / 384, 10, 1); o = cat(o, u":"); } o = cat(o, u"$"); num(o, 0x8000u + (uint32_t)t % 384 * 16, 16, 4);
        say(u, PX + 172, 172, 12, C_SUB, 0, TR(u"マップに", u"Used in")); o = say(u, PX + 172, 188, 14, C_INK, 0, u""); o = num(o, (uint32_t)uses, 10, 1); cat(o, TR(u" か所", u" cells"));
        if (uses <= 200) { edge(u, PX + 172, 219, 12, 12, 2, C_BLUE); say(u, PX + 190, 217, 12, C_SUB, 0, TR(u"青いわく", u"Blue")); }
    }

    /* 動く絵 */
    int big = v->lcdc & 4, live = 0;
    box(u, PX, 280, 244, 148, C_WHITE); edge(u, PX - 1, 279, 246, 150, 1, C_LINE);
    for (int i = 0; i < 40; i++) {
        const uint8_t *s = v->oam + i * 4;
        if (!(v->lcdc & 2) || s[0] == 0 || s[0] >= 160 || s[0] + (big ? 0 : -8) <= 0 || s[1] == 0 || s[1] >= 168) continue;
        if (color) pal_cgb(c, v->objPalette, s[3] & 7); else pal_dmg(c, s[3] & 16 ? v->obp1 : v->obp0);
        if (u->gray) pal_dmg(c, 0xE4);
        c[0] = C_WHITE;                                /* 0 番の色は、すきとおる */
        int x = PX + 6 + live % 10 * 24, y = 284 + live / 10 * 36, f = s[3] >> 5 & 3, b = color ? (s[3] >> 3 & 1) * 384 : 0;
        for (int k = 0; k < (big ? 2 : 1); k++) tile(u, v, b + (big ? (s[2] & 254) + (f & 2 ? 1 - k : k) : s[2]), x, y + k * 16, 2, f, c);
        live++;
    }
    if (u->stamp) stamp(u, PX, 280, 244, 148);
    say(u, PX, 256, 14, C_INK, 0, TR(u"動く絵", u"Sprites"));
    o = say(u, PX + 244, 258, 12, C_SUB, 1, TR(u"いま ", u"")); o = num(o, (uint32_t)live, 10, 1); cat(o, TR(u" こ", u" on screen"));

    /* 色 */
    say(u, PX, 438, 14, C_INK, 0, TR(u"色", u"Colors"));
    if (color) {
        say(u, PX + 40, 440, 12, C_SUB, 0, TR(u"背景", u"BG")); say(u, PX + 126, 440, 12, C_SUB, 0, TR(u"動く絵", u"Sprites"));
        for (int s = 0; s < 2; s++) for (int r = 0; r < 8; r++) {
            pal_cgb(c, s ? v->objPalette : v->bgPalette, r);
            for (int k = 0; k < 4; k++) { int x = PX + s * 126 + k * 30, y = 460 + r * 12; box(u, x, y, 29, 11, c[k]); edge(u, x, y, 29, 11, 1, C_LINE); }
        }
    } else {
        static const LChar *const NJ[3] = { u"背景", u"動く絵 1", u"動く絵 2" }, *const NE[3] = { u"BG", u"Sprite 1", u"Sprite 2" };
        uint8_t r[3] = { v->bgp, v->obp0, v->obp1 };
        for (int s = 0; s < 3; s++) {
            say(u, PX, 466 + s * 28, 13, C_INK, 0, u->en ? NE[s] : NJ[s]); pal_dmg(c, r[s]);
            for (int k = 0; k < 4; k++) { box(u, PX + 84 + k * 38, 464 + s * 28, 35, 21, c[k]); edge(u, PX + 84 + k * 38, 464 + s * 28, 35, 21, 1, C_LINE); }
        }
    }
    /* このコマ */
    o = say(u, PX, 564, 13, C_INK, 0, TR(u"画面の位置　よこ ", u"Scroll  x ")); o = num(o, v->scx, 10, 1); o = cat(o, TR(u"　たて ", u"  y ")); num(o, v->scy, 10, 1);
    o = say(u, PX, 582, 13, nOdd ? C_ODD : C_INK, 0, TR(u"変わった所　タイル ", u"Changed  tiles ")); o = num(o, (uint32_t)nTile, 10, 1); o = cat(o, TR(u"　マップ ", u"  map ")); num(o, (uint32_t)nMap, 10, 1);
foot:
    paint_time(u, h);
    if (h->lost) {
        o = say(u, 16, 686, 12, C_RED, 0, TR(u"受け取りが遅れて、絵が ", u"Late: pictures of ")); o = num(o, h->lost, 10, 1);
        cat(o, TR(u" コマ抜けました（変わった所の印は残っています）", u" frames were dropped (their change marks are kept)"));
    } else if (u->cut) say(u, 16, 686, 12, C_SUB, 0, TR(u"ゲームの開き直しか、リセットか、ステートで、前の記録を消しました", u"The record was cleared: a game was opened, reset, or a state was loaded"));
    box(u, 0, 708, LUNA_W, 1, C_LINE);
    say(u, 16, 717, 13, C_SUB, 0, TR(u"見るだけです。ゲームもセーブも変わりません。窓を閉じると、覚えた画面は消します。", u"Look only. The game and its save do not change. Closing the window clears what it kept."));
    say(u, LUNA_W - 16, 717, 13, C_SUB, 1, u"lunA by Se1naxX");
}

/* ------------------------------------------------------------------ 押した時 */

void luna_do(LunaUi *u, LunaHist *h, int b) {
    uint32_t i;
    switch (b) {
    case LB_LIVE: u->live = !u->live; if (u->live) luna_go(h, h->hi - 1); break;
    case LB_VIEWBOX: u->viewBox = !u->viewBox; break;
    case LB_GRID: u->grid = !u->grid; break;
    case LB_GRAY: u->gray = !u->gray; break;
    case LB_WHOLE: u->whole = !u->whole; break;
    case LB_COLOR: u->orange = !u->orange; break;
    case LB_BLINK: u->blink = !u->blink; break;
    case LB_MARK: u->marks = !u->marks; break;
    case LB_BANK: u->bank = !u->bank; break;
    case LB_MAP: if (u->whole) u->map = (u->map + 1) % 3; break;
    case LB_PREV: if (h->hi) { u->live = 0; if (h->viewAt > h->lo) luna_go(h, h->viewAt - 1); } break;
    case LB_NEXT: if (h->hi) { u->live = 0; luna_go(h, h->viewAt + 1); } break;
    case LB_PREVODD: case LB_NEXTODD:
        if (h->hi && luna_find(h, h->viewAt, b == LB_PREVODD ? -1 : 1, &i)) { u->live = 0; luna_go(h, i); }
        break;
    }
}
void luna_drag(LunaUi *u, LunaHist *h, int x) {
    if (h->hi - h->lo < 2) return;
    x -= BARX; if (x < 0) x = 0; if (x > BARW - 1) x = BARW - 1;
    u->live = 0;
    luna_go(h, h->lo + (uint32_t)((uint64_t)(h->hi - h->lo - 1) * (uint32_t)x / (BARW - 1)));
}
int luna_click(LunaUi *u, LunaHist *h, int x, int y) {
    for (unsigned i = 0; i < sizeof HOT / sizeof *HOT; i++)
        if (x >= HOT[i].x && x < HOT[i].x + HOT[i].w && y >= HOT[i].y && y < HOT[i].y + HOT[i].h) { luna_do(u, h, HOT[i].id); return 0; }
    if (!h->hi) return 0;
    if (y >= BARY - 16 && y < BARY + 14 && x >= BARX - 8 && x < BARX + BARW + 8) { luna_drag(u, h, x); return 1; }
    const ToolVideo *v = &h->view.v;
    if (x >= MX && x < MX + 512 && y >= MY && y < MY + 512) {
        u->sel = cell_tile(v, u->whole ? map_shown(u, v) * 1024 + (y - MY) / 16 * 32 + (x - MX) / 16
                                       : screen_cell(v, (x - SX + 48) / 3 - 16, (y - SY + 48) / 3 - 16));
        if (v->flags & TOOL_VIDEO_COLOR) u->bank = u->sel / 384;
        return 0;
    }
    for (int i = 0; i < 384; i++) {
        int a, b; tile_at(i, &a, &b);
        if (x >= a && x < a + 18 && y >= b && y < b + TZ) { u->sel = (v->flags & TOOL_VIDEO_COLOR ? u->bank * 384 : 0) + i; return 0; }
    }
    return 0;
}
