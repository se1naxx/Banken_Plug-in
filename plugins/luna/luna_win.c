/* SPDX-License-Identifier: MIT
 * Copyright (c) 2026 Se1naxX */
/* luna_win.c : lunA（ルナ）の窓。本体から video_next で受け取り、luna_core に渡して、できた絵を出すだけ。
 * ファイルは読まないし、書かない。 */
#include "luna_win32.h"
#include "luna_core.h"

#define VERSION_A "0.1.0"
#define VERSION_W u"0.1.0"
#define MEM_CAP   (256u << 20)   /* 記録の上限 */
#define MEM_STEP  (1u << 20)
#define STAMP_MS  5000           /* [仮] スタンプを出しておく長さ */
#define PAINT_MS  30

void *memset(void *d, int c, size_t n);
void *memcpy(void *d, const void *s, size_t n);
void *memmove(void *d, const void *s, size_t n);
void *memmove(void *d, const void *s, size_t n) {   /* コンパイラーが呼ぶことがある */
    uint8_t *p = d; const uint8_t *q = s;
    if (p > q && p < q + n) { while (n--) ((volatile uint8_t *)p)[n] = q[n]; return d; }
    return memcpy(d, s, n);
}
void *memset(void *d, int c, size_t n) { void *r = d; __asm__ volatile("rep stosb" : "+D"(d), "+c"(n) : "a"(c) : "memory"); return r; }
void *memcpy(void *d, const void *s, size_t n) { void *r = d; __asm__ volatile("rep movsb" : "+D"(d), "+S"(s), "+c"(n) : : "memory"); return r; }

static HINSTANCE g_inst;
BOOL WINAPI _DllMainCRTStartup(HINSTANCE h, DWORD reason, void *r);
BOOL WINAPI _DllMainCRTStartup(HINSTANCE h, DWORD reason, void *r) { (void)r; if (reason == 1) g_inst = h; return 1; }

static HWND volatile g_hw;
static LunaHist H;
static LunaUi U;
static ToolVideo g_in;
static uint32_t g_at[LUNA_FRAMES];
static uint8_t g_kind[LUNA_FRAMES];
static uint32_t g_committed;
static int32_t (*g_watch)(int32_t), (*g_next)(ToolVideo *);
static HDC g_dc; static HGDIOBJ g_bmp, g_oldBmp, g_oldFont, g_font[4]; static uint32_t *g_bits;
static const int SIZES[4] = { 12, 13, 14, 15 };
static uint64_t g_stampEnd, g_painted;
static int g_dirty, g_grab, g_watching;

static int grow(uint32_t upto) {
    while (g_committed < upto) {
        if (g_committed >= MEM_CAP || !VirtualAlloc(H.mem + g_committed, MEM_STEP, 0x1000 /* COMMIT */, 4 /* READWRITE */)) return 0;
        g_committed += MEM_STEP;
    }
    return 1;
}

static void take(void) {
    if (!g_next) { U.why = 1; return; }
    if (!g_watching) {                                  /* 別の道具が使っていたら、あくのを待つ */
        int32_t r = g_watch(1);
        if (r != TOOL_OK) { if (U.why != r) { U.why = r; g_dirty = 1; } return; }
        g_watching = 1;
    }
    for (;;) {
        g_in.structSize = sizeof g_in;
        int32_t r = g_next(&g_in);
        if (r == TOOL_OK) {
            if (H.hi && (g_in.flags & TOOL_VIDEO_FIRST)) { U.cut = 1; U.live = 1; memset(U.ageMap, 0, sizeof U.ageMap); memset(U.ageTile, 0, sizeof U.ageTile); }
            U.why = 0;
            luna_add(&H, &g_in);
            if (U.live) { luna_ui_frame(&U, &H.cur); luna_go(&H, H.hi - 1); }
            g_dirty = 1;
            continue;
        }
        if (r == TOOL_VIDEO_E_OFF) g_watching = 0;
        if (r == TOOL_VIDEO_E_NO_GAME || r == TOOL_VIDEO_E_OLD_CORE) {
            if (U.why != r) { luna_reset(&H); U.live = 1; U.why = r; g_dirty = 1; }   /* ゲームを閉じた */
        }
        return;
    }
}

static void draw(void) {
    luna_paint(&U, &H);
    GdiFlush();
    memcpy(g_bits, U.px, sizeof U.px);
    for (int i = 0; i < U.textN; i++) {
        const LunaText *t = &U.text[i];
        int f = 0; while (f < 3 && SIZES[f] < t->size) f++;
        SelectObject(g_dc, g_font[f]);
        SetTextColor(g_dc, (t->color & 255) << 16 | (t->color & 0xFF00) | t->color >> 16);
        int mid = t->align == 2 || t->align == 3 || t->align == 5, right = t->align == 1 || t->align == 5, center = t->align == 2 || t->align == 4;
        RECT r = { t->x - (right ? 900 : center ? 450 : 0), t->y - (mid ? 20 : 0), t->x + (right ? 0 : center ? 450 : 900), t->y + 20 };
        /* SINGLELINE | NOCLIP | NOPREFIX */
        DrawTextW(g_dc, t->s, -1, &r, 0x20u | 0x100u | 0x800u | (mid ? 4u : 0u) | (right ? 2u : center ? 1u : 0u));
    }
}

static int down(int vk) { return GetAsyncKeyState(vk) < 0; }

static LRESULT CALLBACK proc(HWND hw, UINT m, WPARAM w, LPARAM l) {
    int x = (int16_t)(l & 0xFFFF), y = (int16_t)(l >> 16 & 0xFFFF);
    switch (m) {
    case 0x0113: {                                      /* WM_TIMER */
        uint64_t now = GetTickCount64();
        /* 見るのは、この 2 つのキーが下りているかだけ */
        if ((down(0x5B) || down(0x5C)) && down(0x10)) g_stampEnd = now + STAMP_MS;
        int s = now < g_stampEnd;
        if (s != U.stamp) {
            U.stamp = s; g_dirty = 1;
            if (s) { g_painted = now; g_dirty = 0; draw(); InvalidateRect(hw, 0, 0); UpdateWindow(hw); return 0; }
        }
        int off = now % 1000 >= 650;                    /* 1 秒に 1 回の、ゆっくりした点滅 */
        if (off != U.off) { U.off = off; if (U.blink && U.odd) g_dirty = 1; }
        take();
        if (g_dirty && now - g_painted >= PAINT_MS) { g_painted = now; g_dirty = 0; draw(); InvalidateRect(hw, 0, 0); }
        return 0;
    }
    case 0x000F: {                                      /* WM_PAINT */
        PAINTSTRUCT p; HDC dc = BeginPaint(hw, &p);
        BitBlt(dc, 0, 0, LUNA_W, LUNA_H, g_dc, 0, 0, 0x00CC0020u);
        EndPaint(hw, &p);
        return 0;
    }
    case 0x0014: return 1;                              /* WM_ERASEBKGND */
    case 0x0201: case 0x0203:                           /* 左ボタン（2 回目の早押しも） */
        if (luna_click(&U, &H, x, y)) { g_grab = 1; SetCapture(hw); }
        g_dirty = 1;
        return 0;
    case 0x0200: if (g_grab) { luna_drag(&U, &H, x); g_dirty = 1; } return 0;
    case 0x0202: if (g_grab) { g_grab = 0; ReleaseCapture(); } return 0;
    case 0x0215: g_grab = 0; return 0;                  /* WM_CAPTURECHANGED */
    case 0x0100:                                        /* WM_KEYDOWN */
        if (w == 0x25) luna_do(&U, &H, LB_PREV); else if (w == 0x27) luna_do(&U, &H, LB_NEXT);
        else if (w == 0x26) luna_do(&U, &H, LB_PREVODD); else if (w == 0x28) luna_do(&U, &H, LB_NEXTODD);
        else if (w == 0x20 && !(l & 0x40000000)) luna_do(&U, &H, LB_LIVE);
        else break;
        g_dirty = 1;
        return 0;
    case 0x0010: DestroyWindow(hw); return 0;           /* WM_CLOSE */
    case 0x0002: KillTimer(hw, 1); PostQuitMessage(0); return 0;
    }
    return DefWindowProcW(hw, m, w, l);
}

static int run(HWND parent, const ToolHost *h) {
    if (g_hw) return TOOL_E_WINDOW;
    int ret = TOOL_E_WINDOW;
    luna_ui_init(&U, h->language == TOOL_LANG_EN);
    g_watch = 0; g_next = 0; g_watching = g_grab = 0; g_stampEnd = g_painted = 0;
    if (h->structSize >= offsetof(ToolHost, video_next) + sizeof h->video_next && h->video_watch && h->video_next) { g_watch = h->video_watch; g_next = h->video_next; }
    memset(&H, 0, sizeof H);
    H.at = g_at; H.kind = g_kind; H.cap = MEM_CAP; H.grow = grow; g_committed = 0;
    H.mem = VirtualAlloc(0, MEM_CAP, 0x2000 /* RESERVE */, 4);
    BITMAPINFO bi; memset(&bi, 0, sizeof bi);
    bi.biSize = 40; bi.biWidth = LUNA_W; bi.biHeight = -LUNA_H; bi.biPlanes = 1; bi.biBitCount = 32;
    g_dc = CreateCompatibleDC(0);
    g_bmp = CreateDIBSection(g_dc, &bi, 0, (void **)&g_bits, 0, 0);
    for (int i = 0; i < 4; i++) g_font[i] = CreateFontW(-SIZES[i], 0, 0, 0, 400, 0, 0, 0, 1, 0, 0, 5, 0, u"Yu Gothic UI");
    WNDCLASSEXW wc; memset(&wc, 0, sizeof wc);
    wc.cbSize = sizeof wc; wc.lpfnWndProc = proc; wc.hInstance = g_inst; wc.hCursor = LoadCursorW(0, (const WCHAR *)(uintptr_t)32512); wc.lpszClassName = u"LunaMain";
    if (H.mem && g_dc && g_bmp) {
        g_oldBmp = SelectObject(g_dc, g_bmp); g_oldFont = SelectObject(g_dc, g_font[0]); SetBkMode(g_dc, 1);
        take(); g_dirty = 0; draw();
        RegisterClassExW(&wc);
        RECT r = { 0, 0, LUNA_W, LUNA_H };
        AdjustWindowRectEx(&r, 0x00CA0000u, 0, 0);
        HWND w = CreateWindowExW(0, u"LunaMain", U.en ? u"lunA - map and tile debugger  [" VERSION_W u"]" : u"ルナ（lunA）マップタイルデバッガ  [" VERSION_W u"]",
                                 0x00CA0000u, (int)0x80000000, (int)0x80000000, r.right - r.left, r.bottom - r.top, parent, 0, g_inst, 0);
        if (w) {
            g_hw = w; ret = TOOL_OK;
            SetTimer(w, 1, 15, 0);
            ShowWindow(w, 5); SetForegroundWindow(w); UpdateWindow(w);
            MSG msg;
            while (GetMessageW(&msg, 0, 0, 0) > 0) { TranslateMessage(&msg); DispatchMessageW(&msg); }
            g_hw = 0;
        }
        UnregisterClassW(u"LunaMain", g_inst);
    }
    /* 閉じたら消す：本体の列も、こちらの記録も、窓の絵も、0 にしてから手放す */
    if (g_watching) g_watch(0);
    g_watching = 0;
    luna_reset(&H);
    if (H.mem) VirtualFree(H.mem, 0, 0x8000 /* RELEASE */);
    memset(&H, 0, sizeof H); memset(&U, 0, sizeof U); memset(&g_in, 0, sizeof g_in);
    if (g_bits) { GdiFlush(); memset(g_bits, 0, (size_t)LUNA_W * LUNA_H * 4); g_bits = 0; }
    if (g_oldBmp) { SelectObject(g_dc, g_oldBmp); SelectObject(g_dc, g_oldFont); g_oldBmp = 0; }
    if (g_bmp) { DeleteObject(g_bmp); g_bmp = 0; }
    if (g_dc) { DeleteDC(g_dc); g_dc = 0; }
    for (int i = 0; i < 4; i++) DeleteObject(g_font[i]);
    return ret;
}

/* ------------------------------------------------------------------ 道具プラグインの口 v1（include/tool_plugin.h） */
__declspec(dllexport) uint32_t tool_api_version(void);
__declspec(dllexport) uint32_t tool_api_version(void) { return TOOL_API_VERSION; }

__declspec(dllexport) const ToolInfo *tool_info(void);
__declspec(dllexport) const ToolInfo *tool_info(void) {
    static const ToolInfo info = {
        TOOL_API_VERSION, sizeof(ToolInfo), "ルナ（lunA）", "lunA", VERSION_A,
        "ルナ（lunA：マップとタイルを見る）...", "lunA (maps and tiles)...",
    };
    return &info;
}

__declspec(dllexport) int32_t tool_open(const ToolHost *h);
__declspec(dllexport) int32_t tool_open(const ToolHost *h) {
    if (!h || h->structSize < offsetof(ToolHost, send_kiss_mail_letter)) return TOOL_E_PARAM;
    return run((HWND)h->window, h);
}

/* 本体が終わるとき、別のスレッドから呼ばれる。待たずに戻る */
__declspec(dllexport) void tool_request_close(void);
__declspec(dllexport) void tool_request_close(void) {
    HWND w = g_hw;
    if (w) PostMessageW(w, 0x0010, 0, 0);
}
