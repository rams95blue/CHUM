/* windows.h - tiny software Win32/GDI stand-in so gui.c's own painting code can be rendered headless on Linux
 * for preview screenshots. Only what gui.c touches; user32 calls are recorded or ignored. Not shipped. */
#ifndef SHIM_WINDOWS_H
#define SHIM_WINDOWS_H
#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include <wchar.h>

#define WINAPI
#define CALLBACK
#define APIENTRY
typedef int BOOL; typedef unsigned char BYTE; typedef unsigned short WORD; typedef uint32_t DWORD; typedef int32_t LONG;
typedef unsigned int UINT; typedef uint32_t COLORREF; typedef intptr_t LONG_PTR, INT_PTR, LRESULT, LPARAM; typedef uintptr_t WPARAM, UINT_PTR;
typedef long HRESULT; typedef void *HANDLE, *HINSTANCE, *HMODULE, *HICON, *HCURSOR, *HMENU, *HRSRC, *HGLOBAL, *LPVOID;
typedef const void *LPCVOID; typedef char *LPSTR; typedef const char *LPCSTR; typedef const wchar_t *LPCWSTR; typedef wchar_t WCHAR;
typedef struct shim_obj *HGDIOBJ, *HBITMAP, *HFONT, *HPEN, *HBRUSH;
typedef struct shim_dc *HDC;
typedef struct shim_wnd *HWND;
typedef struct { LONG left, top, right, bottom; } RECT;
typedef struct { LONG x, y; } POINT;
typedef struct { LONG cx, cy; } SIZE;
typedef LRESULT (*WNDPROC)(HWND, UINT, WPARAM, LPARAM);
typedef DWORD (*LPTHREAD_START_ROUTINE)(LPVOID);
typedef volatile LONG *PLONG_;
#define TRUE 1
#define FALSE 0
#define MAX_PATH 260

#define RGB(r, g, b) ((COLORREF)(((BYTE)(r)) | ((WORD)((BYTE)(g)) << 8) | (((DWORD)(BYTE)(b)) << 16)))
#define GetRValue(c) ((BYTE)(c))
#define GetGValue(c) ((BYTE)((c) >> 8))
#define GetBValue(c) ((BYTE)((c) >> 16))
#define LOWORD(l) ((WORD)((l) & 0xffff))
#define HIWORD(l) ((WORD)(((l) >> 16) & 0xffff))
#define MAKELPARAM(a, b) ((LPARAM)(((a) & 0xffff) | (((b) & 0xffff) << 16)))
#define MAKEWPARAM(a, b) ((WPARAM)(((a) & 0xffff) | (((b) & 0xffff) << 16)))
#define GET_X_LPARAM(l) ((int)(short)LOWORD(l))
#define GET_Y_LPARAM(l) ((int)(short)HIWORD(l))
#define MAKEINTRESOURCEA(i) ((LPCSTR)(uintptr_t)(i))

/* message & style constants (values only need to be distinct) */
enum { WM_CREATE = 1, WM_DESTROY = 2, WM_SIZE = 5, WM_PAINT = 0xF, WM_CLOSE = 0x10, WM_ERASEBKGND = 0x14, WM_SETFONT = 0x30,
       WM_DRAWITEM = 0x2B, WM_NCHITTEST = 0x84, WM_COMMAND = 0x111, WM_TIMER = 0x113, WM_CTLCOLOREDIT = 0x133,
       WM_CTLCOLORSTATIC = 0x138, WM_MOUSEMOVE = 0x200, WM_LBUTTONDOWN = 0x201, WM_LBUTTONUP = 0x202, WM_LBUTTONDBLCLK = 0x203,
       WM_RBUTTONDOWN = 0x204, WM_RBUTTONUP = 0x205, WM_MOUSELEAVE = 0x2A3, WM_APP = 0x8000 };
#define WS_CHILD 1
#define WS_VISIBLE 2
#define WS_POPUP 4
#define WS_MINIMIZEBOX 8
#define WS_SYSMENU 16
#define WS_CLIPCHILDREN 32
#define WS_CAPTION 64
#define WS_OVERLAPPED 0
#define WS_THICKFRAME 128
#define WS_VSCROLL 256
#define WS_EX_APPWINDOW 1
#define BS_OWNERDRAW 0x1000
#define ES_AUTOHSCROLL 1
#define ES_CENTER 2
#define ES_MULTILINE 4
#define ES_READONLY 8
#define ES_AUTOVSCROLL 16
#define EM_SETSEL 0xB1
#define EM_REPLACESEL 0xC2
#define EM_SETLIMITTEXT 0xC5
#define EN_CHANGE 0x300
#define GWLP_WNDPROC (-4)
#define GWLP_USERDATA (-21)
#define HTCLIENT 1
#define HTCAPTION 2
#define TME_LEAVE 2
#define MK_LBUTTON 1
#define ODS_SELECTED 1
#define ODS_DISABLED 4
#define SW_SHOW 5
#define SW_HIDE 0
#define SW_MINIMIZE 6
#define CW_USEDEFAULT 0
#define MB_YESNO 4
#define MB_ICONWARNING 0x30
#define MB_ICONQUESTION 0x20
#define MB_DEFBUTTON2 0x100
#define IDYES 6
#define RDW_INVALIDATE 1
#define RDW_ALLCHILDREN 0x80
#define SPI_GETWORKAREA 0x30
#define SM_CXICON 11
#define SM_CYICON 12
#define SM_CXSMICON 49
#define SM_CYSMICON 50
#define IDC_ARROW ((LPCSTR)32512)
#define IDC_HAND ((LPCSTR)32649)
#define IMAGE_BITMAP 0
#define IMAGE_ICON 1
#define LR_CREATEDIBSECTION 0x2000
#define SND_ASYNC 1
#define SND_NODEFAULT 2
#define SND_MEMORY 4
#define SND_LOOP 8
#define OFN_OVERWRITEPROMPT 2
#define OFN_NOCHANGEDIR 8
#define OFN_FILEMUSTEXIST 0x1000
#define CC_RGBINIT 1
#define CC_FULLOPEN 2
#define LOGPIXELSX 88
#define VK_RETURN 13
#define VK_CONTROL 0x11
#define VK_MENU 0x12
#define VK_PAUSE 0x13
#define VK_NUMLOCK 0x90
#define VK_F4 0x73
#define WM_KEYUP 0x101
#define WM_DEADCHAR 0x103
#define WM_SYSKEYDOWN 0x104
#define WM_SYSKEYUP 0x105
#define WM_SYSCHAR 0x106
#define WM_SYSDEADCHAR 0x107
#define WM_SETFOCUS 7
#define WM_KILLFOCUS 8
#define PM_NOREMOVE 0
#define KL_NAMELENGTH 9
#define VK_ESCAPE 27
#define WM_KEYDOWN 0x100
#define WM_CHAR 0x102
#define MF_STRING 0
#define MF_GRAYED 1
#define MF_POPUP 0x10
#define MF_SEPARATOR 0x800
#define TPM_RETURNCMD 0x100
#define TPM_RIGHTBUTTON 2
#define TPM_NONOTIFY 0x80
#define MF_OWNERDRAW 0x100
#define MF_DISABLED 2
#define ODT_MENU 1
#define ODS_GRAYED 2
#define MIM_BACKGROUND 2
#define MIM_APPLYTOSUBMENUS 0x80000000
#define WM_MEASUREITEM 0x2C

/* GDI */
#define NULL_BRUSH 5
#define WHITE_BRUSH 0
#define WHITE_PEN 6
#define BLACK_BRUSH 4
#define DC_BRUSH 18
#define DC_PEN 19
#define PS_SOLID 0
#define TRANSPARENT 1
#define HALFTONE 4
#define SRCCOPY 0xCC0020
#define AC_SRC_OVER 0
#define AC_SRC_ALPHA 1
#define BI_RGB 0
#define DIB_RGB_COLORS 0
#define FW_NORMAL 400
#define FW_BOLD 700
#define FW_SEMIBOLD 600
#define DEFAULT_CHARSET 1
#define OUT_TT_PRECIS 4
#define CLIP_DEFAULT_PRECIS 0
#define CLEARTYPE_QUALITY 5
#define FIXED_PITCH 1
#define FF_MODERN 0x30
#define DT_TOP 0
#define DT_LEFT 0
#define DT_CENTER 1
#define DT_RIGHT 2
#define DT_VCENTER 4
#define DT_SINGLELINE 0x20
#define DT_WORDBREAK 0x10
#define DT_CALCRECT 0x400
#define MAPVK_VSC_TO_VK 1
#define VK_LCONTROL 0xA2
#define VK_RMENU 0xA5
#define DT_NOPREFIX 0x800
#define DT_END_ELLIPSIS 0x8000

typedef struct { BYTE BlendOp, BlendFlags, SourceConstantAlpha, AlphaFormat; } BLENDFUNCTION;
typedef struct { DWORD biSize; LONG biWidth, biHeight; WORD biPlanes, biBitCount; DWORD biCompression, biSizeImage; LONG a, b; DWORD c, d; } BITMAPINFOHEADER;
typedef struct { BITMAPINFOHEADER bmiHeader; DWORD bmiColors[1]; } BITMAPINFO;
typedef struct { HDC hdc; BOOL fErase; RECT rcPaint; } PAINTSTRUCT;
typedef struct { UINT CtlType, CtlID, itemID, itemAction, itemState; HWND hwndItem; HDC hDC; RECT rcItem; uintptr_t itemData; } DRAWITEMSTRUCT;
typedef struct { DWORD cbSize, dwFlags; HWND hwndTrack; DWORD dwHoverTime; } TRACKMOUSEEVENT;
typedef struct { UINT CtlType, CtlID, itemID, itemWidth, itemHeight; uintptr_t itemData; } MEASUREITEMSTRUCT;
typedef struct { DWORD cbSize, fMask, dwStyle; UINT cyMax; HBRUSH hbrBack; DWORD dwContextHelpID; uintptr_t dwMenuData; } MENUINFO;
typedef struct { HWND hwnd; UINT message; WPARAM wParam; LPARAM lParam; DWORD time; } MSG;
typedef struct { UINT style; WNDPROC lpfnWndProc; int a, b; HINSTANCE hInstance; HICON hIcon; HCURSOR hCursor; HBRUSH hbrBackground; LPCSTR m; LPCSTR lpszClassName; } WNDCLASSA;
typedef struct { UINT style; WNDPROC lpfnWndProc; int a, b; HINSTANCE hInstance; HICON hIcon; HCURSOR hCursor; HBRUSH hbrBackground; LPCWSTR m; LPCWSTR lpszClassName; } WNDCLASSW;
typedef struct { UINT cbSize, style; WNDPROC lpfnWndProc; int a, b; HINSTANCE hInstance; HICON hIcon; HCURSOR hCursor; HBRUSH hbrBackground; LPCSTR m; LPCSTR lpszClassName; HICON hIconSm; } WNDCLASSEXA;
typedef struct { DWORD lStructSize; HWND hwndOwner; HANDLE i; COLORREF rgbResult; COLORREF *lpCustColors; DWORD Flags; } CHOOSECOLORA;
typedef struct { DWORD lStructSize; HWND hwndOwner; HANDLE i; LPCSTR lpstrFilter; LPSTR c; DWORD d, e; LPSTR lpstrFile; DWORD nMaxFile; LPSTR f; DWORD g; LPCSTR h_, t; DWORD Flags; WORD o1, o2; LPCSTR lpstrDefExt; } OPENFILENAMEA;
typedef struct { int x; } SECURITY_ATTRIBUTES;

/* ---- GDI (implemented in shim_gdi.c) */
HDC CreateCompatibleDC(HDC); BOOL DeleteDC(HDC); HBITMAP CreateCompatibleBitmap(HDC, int, int);
HBITMAP CreateDIBSection(HDC, const BITMAPINFO *, UINT, void **, HANDLE, DWORD);
HGDIOBJ SelectObject(HDC, HGDIOBJ); BOOL DeleteObject(HGDIOBJ); HGDIOBJ GetStockObject(int);
HPEN CreatePen(int, int, COLORREF); HFONT CreateFontA(int, int, int, int, int, DWORD, DWORD, DWORD, DWORD, DWORD, DWORD, DWORD, DWORD, LPCSTR);
COLORREF SetDCBrushColor(HDC, COLORREF); COLORREF SetDCPenColor(HDC, COLORREF); COLORREF SetTextColor(HDC, COLORREF);
COLORREF SetBkColor(HDC, COLORREF); int SetBkMode(HDC, int); int SetStretchBltMode(HDC, int); BOOL SetBrushOrgEx(HDC, int, int, POINT *);
int FillRect(HDC, const RECT *, HBRUSH); BOOL Rectangle(HDC, int, int, int, int); BOOL Ellipse(HDC, int, int, int, int);
BOOL Polygon(HDC, const POINT *, int); BOOL MoveToEx(HDC, int, int, POINT *); BOOL LineTo(HDC, int, int); BOOL RoundRect(HDC, int, int, int, int, int, int); BOOL BitBlt(HDC, int, int, int, int, HDC, int, int, DWORD);
BOOL StretchBlt(HDC, int, int, int, int, HDC, int, int, int, int, DWORD);
BOOL AlphaBlend(HDC, int, int, int, int, HDC, int, int, int, int, BLENDFUNCTION);
BOOL TextOutA(HDC, int, int, LPCSTR, int); BOOL TextOutW(HDC, int, int, LPCWSTR, int);
int DrawTextA(HDC, LPCSTR, int, RECT *, UINT); int DrawTextW(HDC, LPCWSTR, int, RECT *, UINT);
BOOL GetTextExtentPoint32A(HDC, LPCSTR, int, SIZE *); BOOL GetTextExtentPoint32W(HDC, LPCWSTR, int, SIZE *);
typedef void *HKL; HKL GetKeyboardLayout(DWORD); DWORD GetWindowThreadProcessId(HWND, DWORD *); UINT MapVirtualKeyExW(UINT, UINT, HKL); int ToUnicodeEx(UINT, UINT, const BYTE *, WCHAR *, int, UINT, HKL);
BOOL GetCursorPos(POINT *);
BOOL GdiFlush(void); HDC GetDC(HWND); int ReleaseDC(HWND, HDC); int GetDeviceCaps(HDC, int);
HANDLE LoadImageA(HINSTANCE, LPCSTR, UINT, int, int, UINT); HRSRC FindResourceA(HMODULE, LPCSTR, LPCSTR);
HGLOBAL LoadResource(HMODULE, HRSRC); void *LockResource(HGLOBAL);

/* ---- helpers */
static inline int MulDiv(int a, int b, int c) { return c ? (int)(((long long)a * b + (c / 2)) / c) : -1; }
static inline BOOL InflateRect(RECT *r, int dx, int dy) { r->left -= dx; r->top -= dy; r->right += dx; r->bottom += dy; return 1; }
static inline BOOL OffsetRect(RECT *r, int dx, int dy) { r->left += dx; r->right += dx; r->top += dy; r->bottom += dy; return 1; }
static inline BOOL PtInRect(const RECT *r, POINT p) { return p.x >= r->left && p.x < r->right && p.y >= r->top && p.y < r->bottom; }
static inline LONG InterlockedExchange(volatile LONG *p, LONG v) { LONG o = *p; *p = v; return o; }
static inline LONG InterlockedCompareExchange(volatile LONG *p, LONG v, LONG c) { LONG o = *p; if (o == c) *p = v; return o; }

/* ---- user32 / kernel32 (shim_user.c) */
HWND CreateWindowA(LPCSTR, LPCSTR, DWORD, int, int, int, int, HWND, HMENU, HINSTANCE, LPVOID);
HWND CreateWindowExA(DWORD, LPCSTR, LPCSTR, DWORD, int, int, int, int, HWND, HMENU, HINSTANCE, LPVOID);
HWND CreateWindowExW(DWORD, LPCWSTR, LPCWSTR, DWORD, int, int, int, int, HWND, HMENU, HINSTANCE, LPVOID);
LRESULT SendMessageA(HWND, UINT, WPARAM, LPARAM); LRESULT SendMessageW(HWND, UINT, WPARAM, LPARAM);
BOOL PostMessageA(HWND, UINT, WPARAM, LPARAM); HWND GetDlgItem(HWND, int); int GetDlgCtrlID(HWND);
BOOL EnableWindow(HWND, BOOL); BOOL IsWindowEnabled(HWND); LONG_PTR SetWindowLongPtrA(HWND, int, LONG_PTR); LONG_PTR GetWindowLongPtrA(HWND, int);
BOOL SetWindowTextA(HWND, LPCSTR); int GetWindowTextA(HWND, LPSTR, int); int GetWindowTextLengthA(HWND);
BOOL InvalidateRect(HWND, const RECT *, BOOL); BOOL RedrawWindow(HWND, const RECT *, void *, UINT);
HDC BeginPaint(HWND, PAINTSTRUCT *); BOOL EndPaint(HWND, const PAINTSTRUCT *); BOOL GetClientRect(HWND, RECT *);
HWND GetParent(HWND); BOOL SetPropA(HWND, LPCSTR, HANDLE); HANDLE GetPropA(HWND, LPCSTR);
LRESULT CallWindowProcA(WNDPROC, HWND, UINT, WPARAM, LPARAM); LRESULT DefWindowProcA(HWND, UINT, WPARAM, LPARAM);
LRESULT DefWindowProcW(HWND, UINT, WPARAM, LPARAM); BOOL TrackMouseEvent(TRACKMOUSEEVENT *);
UINT_PTR SetTimer(HWND, UINT_PTR, UINT, void *); BOOL KillTimer(HWND, UINT_PTR); void PostQuitMessage(int);
BOOL DestroyWindow(HWND); BOOL ShowWindow(HWND, int); BOOL UpdateWindow(HWND); BOOL MoveWindow(HWND, int, int, int, int, BOOL);
int MessageBoxA(HWND, LPCSTR, LPCSTR, UINT); BOOL ScreenToClient(HWND, POINT *);
BOOL GetMessageA(MSG *, HWND, UINT, UINT); BOOL TranslateMessage(const MSG *); LRESULT DispatchMessageA(const MSG *);
WORD RegisterClassA(const WNDCLASSA *); WORD RegisterClassW(const WNDCLASSW *); WORD RegisterClassExA(const WNDCLASSEXA *);
HCURSOR LoadCursor(HINSTANCE, LPCSTR); HICON LoadIconA(HINSTANCE, LPCSTR); int GetSystemMetrics(int); BOOL SystemParametersInfoA(UINT, UINT, void *, UINT);
BOOL ChooseColorA(CHOOSECOLORA *); BOOL GetOpenFileNameA(OPENFILENAMEA *); BOOL GetSaveFileNameA(OPENFILENAMEA *);
BOOL PlaySoundA(LPCSTR, HMODULE, DWORD);
HMENU CreatePopupMenu(void); BOOL AppendMenuA(HMENU, UINT, UINT_PTR, LPCSTR); BOOL TrackPopupMenu(HMENU, UINT, int, int, int, HWND, const RECT *);
BOOL DestroyMenu(HMENU); BOOL SetMenuInfo(HMENU, const MENUINFO *); BOOL IsMenu(HMENU); int ExcludeClipRect(HDC, int, int, int, int); HBRUSH CreateSolidBrush(COLORREF); BOOL PeekMessageA(MSG *, HWND, UINT, UINT, UINT); LONG GetMessageTime(void); BOOL GetKeyboardLayoutNameA(LPSTR); BOOL ClientToScreen(HWND, POINT *); BOOL GetWindowRect(HWND, RECT *); HWND SetFocus(HWND); BOOL SetForegroundWindow(HWND); HWND SetCapture(HWND); BOOL ReleaseCapture(void); HWND GetForegroundWindow(void); BOOL IsIconic(HWND);
HANDLE CreateThread(void *, size_t, LPTHREAD_START_ROUTINE, LPVOID, DWORD, DWORD *); BOOL CloseHandle(HANDLE);
DWORD GetTickCount(void); DWORD GetModuleFileNameA(HMODULE, LPSTR, DWORD); BOOL CreateDirectoryA(LPCSTR, void *);
HMODULE LoadLibraryA(LPCSTR); void *GetProcAddress(HMODULE, LPCSTR);
#endif
