/* SPDX-License-Identifier: MIT
 * Copyright (c) 2026 Se1naxX */
/* luna_win32.h : windows.h を使わずに、lunA に要る Windows の宣言だけを書く（libc なしでビルドするため） */
#ifndef LUNA_WIN32_H
#define LUNA_WIN32_H
#include <stdint.h>
#include <stddef.h>
#define WINAPI __stdcall
#define CALLBACK __stdcall
#define IMP __declspec(dllimport)
typedef void *HANDLE, *HWND, *HINSTANCE, *HDC, *HGDIOBJ;
typedef uint32_t DWORD, UINT;
typedef int BOOL;
typedef uint16_t WCHAR;
typedef uintptr_t WPARAM;
typedef intptr_t LPARAM, LRESULT;
typedef LRESULT (CALLBACK *WNDPROC)(HWND, UINT, WPARAM, LPARAM);
typedef struct { int32_t left, top, right, bottom; } RECT;
typedef struct { int32_t x, y; } POINT;
typedef struct {
    UINT cbSize, style; WNDPROC lpfnWndProc; int cbClsExtra, cbWndExtra; HINSTANCE hInstance;
    HANDLE hIcon, hCursor, hbrBackground; const WCHAR *lpszMenuName, *lpszClassName; HANDLE hIconSm;
} WNDCLASSEXW;
typedef struct { HWND hwnd; UINT message; WPARAM wParam; LPARAM lParam; DWORD time; POINT pt; DWORD lPrivate; } MSG;
typedef struct { HDC hdc; BOOL fErase; RECT rcPaint; BOOL fRestore, fIncUpdate; uint8_t rgbReserved[32]; } PAINTSTRUCT;
typedef struct { DWORD biSize; int32_t biWidth, biHeight; uint16_t biPlanes, biBitCount; DWORD biCompression, biSizeImage; int32_t biX, biY; DWORD biClrUsed, biClrImportant, rgb[1]; } BITMAPINFO;
_Static_assert(sizeof(WNDCLASSEXW) == 80, "WNDCLASSEXW");
_Static_assert(sizeof(MSG) == 48, "MSG");
_Static_assert(sizeof(PAINTSTRUCT) == 72, "PAINTSTRUCT");
_Static_assert(sizeof(BITMAPINFO) == 44, "BITMAPINFO");
/* user32 */
IMP uint16_t WINAPI RegisterClassExW(const WNDCLASSEXW *);
IMP BOOL WINAPI UnregisterClassW(const WCHAR *, HINSTANCE);
IMP HWND WINAPI CreateWindowExW(DWORD, const WCHAR *, const WCHAR *, DWORD, int, int, int, int, HWND, HANDLE, HINSTANCE, void *);
IMP LRESULT WINAPI DefWindowProcW(HWND, UINT, WPARAM, LPARAM);
IMP BOOL WINAPI DestroyWindow(HWND);
IMP BOOL WINAPI ShowWindow(HWND, int);
IMP BOOL WINAPI SetForegroundWindow(HWND);
IMP BOOL WINAPI UpdateWindow(HWND);
IMP BOOL WINAPI GetMessageW(MSG *, HWND, UINT, UINT);
IMP BOOL WINAPI TranslateMessage(const MSG *);
IMP LRESULT WINAPI DispatchMessageW(const MSG *);
IMP void WINAPI PostQuitMessage(int);
IMP BOOL WINAPI PostMessageW(HWND, UINT, WPARAM, LPARAM);
IMP BOOL WINAPI InvalidateRect(HWND, const RECT *, BOOL);
IMP BOOL WINAPI AdjustWindowRectEx(RECT *, DWORD, BOOL, DWORD);
IMP HANDLE WINAPI LoadCursorW(HINSTANCE, const WCHAR *);
IMP HDC WINAPI BeginPaint(HWND, PAINTSTRUCT *);
IMP BOOL WINAPI EndPaint(HWND, const PAINTSTRUCT *);
IMP int WINAPI DrawTextW(HDC, const WCHAR *, int, RECT *, UINT);
IMP uintptr_t WINAPI SetTimer(HWND, uintptr_t, UINT, void *);
IMP BOOL WINAPI KillTimer(HWND, uintptr_t);
IMP HWND WINAPI SetCapture(HWND);
IMP BOOL WINAPI ReleaseCapture(void);
IMP int16_t WINAPI GetAsyncKeyState(int);
/* gdi32 */
IMP HGDIOBJ WINAPI CreateFontW(int, int, int, int, int, DWORD, DWORD, DWORD, DWORD, DWORD, DWORD, DWORD, DWORD, const WCHAR *);
IMP HGDIOBJ WINAPI SelectObject(HDC, HGDIOBJ);
IMP BOOL WINAPI DeleteObject(HGDIOBJ);
IMP int WINAPI SetBkMode(HDC, int);
IMP DWORD WINAPI SetTextColor(HDC, DWORD);
IMP HDC WINAPI CreateCompatibleDC(HDC);
IMP BOOL WINAPI DeleteDC(HDC);
IMP HGDIOBJ WINAPI CreateDIBSection(HDC, const BITMAPINFO *, UINT, void **, HANDLE, DWORD);
IMP BOOL WINAPI BitBlt(HDC, int, int, int, int, HDC, int, int, DWORD);
IMP BOOL WINAPI GdiFlush(void);
/* kernel32 */
IMP uint64_t WINAPI GetTickCount64(void);
IMP void *WINAPI VirtualAlloc(void *, size_t, DWORD, DWORD);
IMP BOOL WINAPI VirtualFree(void *, size_t, DWORD);
#endif
