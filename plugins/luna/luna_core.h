/* SPDX-License-Identifier: MIT
 * Copyright (c) 2026 Se1naxX */
/* luna_core.h : lunA の中身（Windows に関係ない部分）。覚える、さかのぼる、印をつける、窓の絵を作る。 */
#ifndef LUNA_CORE_H
#define LUNA_CORE_H
#include <stdint.h>
#include <stddef.h>
#include "../../include/tool_plugin.h"

#define LUNA_W 1120
#define LUNA_H 744
#define LUNA_FRAMES (1u << 20)          /* 覚えるコマの数の上限（約 4.8 時間） */
#define LUNA_MARKS (96 + 256 + 256)     /* ToolVideo の印と同じならび */

/* 1 コマの全部：本体からの写しと、lunA がつけた「いつもと違う」の印 */
typedef struct { ToolVideo v; uint8_t odd[LUNA_MARKS]; } LunaPic;

enum { LK_NONE, LK_SAME /* いつもの変化 */, LK_ODD /* いつもと違う */, LK_SCENE /* 場面が切りかわった */ };

/* 記録：いちばん新しい 1 コマの全部と、コマごとの違い（XOR）。メモリの中だけ */
typedef struct {
    uint8_t *mem; uint32_t cap, used, head;      /* 違いを置く輪。used = 一度でも書いた大きさ（消す時に使う） */
    uint32_t *at; uint8_t *kind;                 /* コマごとの場所と種類（LUNA_FRAMES 個） */
    uint32_t lo, hi;                             /* 覚えているコマは lo <= i < hi */
    LunaPic cur, view; uint32_t viewAt;
    int (*grow)(uint32_t upto);                  /* mem の先頭から upto バイトまでを使えるようにする。0 = だめ */
    uint32_t lost;                               /* 絵を捨てたコマの合計 */
    uint8_t tileSeen[768], mapSeen[2048], attrSeen[2048];
} LunaHist;

void luna_reset(LunaHist *h);                    /* 全部忘れる（0 で消す） */
void luna_add(LunaHist *h, const ToolVideo *v);
void luna_go(LunaHist *h, uint32_t i);           /* view を i 番のコマにする */
int  luna_find(const LunaHist *h, uint32_t from, int dir, uint32_t *out);  /* 次の「いつもと違う」か場面の切りかわり */
int  luna_visible(const ToolVideo *v, uint8_t cells[256]);  /* 画面に見えているマップのマス。数を返す */

/* 窓 */
typedef uint16_t LChar;
typedef struct { int x, y, size, align; uint32_t color; LChar s[72]; } LunaText;   /* align 0 左 1 右 2 まんなか */
enum { LB_NONE, LB_LIVE, LB_VIEWBOX, LB_GRID, LB_MARK, LB_PREV, LB_NEXT, LB_PREVODD, LB_NEXTODD, LB_BANK, LB_MAP, LB_COLOR, LB_BLINK, LB_GRAY, LB_WHOLE };
typedef struct {
    uint32_t px[LUNA_W * LUNA_H];                /* 0x00RRGGBB、上から */
    LunaText text[96]; int textN;
    int en, live, viewBox, grid, marks, bank, map /* 0 自動 1 9800 2 9C00 */, sel /* 0-767 */, stamp;
    int gray /* 色を使わず、灰色で見る */, whole /* 0 画面の所を大きく 1 マップ全体 */;
    int orange /* 印の色：0 後ろの反対色 1 オレンジ */, blink, off /* 点滅の、消えている番 */, odd /* いま「いつもと違う」の印が出ている */;
    int why;                                     /* 出すものがないわけ：0 = ある、ほかは TOOL_VIDEO_E_* か 1（本体が古い） */
    int cut;                                     /* 1 = リセットなどで記録を消した */
    uint8_t ageMap[2048], ageTile[768];          /* 生中継で印を少しの間残す。上の 1 ビット = いつもと違う */
} LunaUi;
void luna_ui_init(LunaUi *u, int en);
void luna_ui_frame(LunaUi *u, const LunaPic *p); /* 生中継の 1 コマ */
void luna_paint(LunaUi *u, const LunaHist *h);
int  luna_click(LunaUi *u, LunaHist *h, int x, int y);   /* 押した。1 = 時間の棒をつかんだ */
void luna_drag(LunaUi *u, LunaHist *h, int x);
void luna_do(LunaUi *u, LunaHist *h, int button);
#endif
