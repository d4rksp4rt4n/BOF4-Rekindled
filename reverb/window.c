/* Display mode (installer option "display", experimental): Borderless fullscreen or Window.
 *
 * Both run GOG's ddraw wrapper in its windowed presentation (dxcfg.ini presentation=windowed, display=desktop,
 * scaling=fit; the installer sets it): the game's window is a popup covering the screen, and the wrapper draws
 * the picture letterboxed (its own aspect) into a buffer the size of the desktop, which it stretches to the
 * window's client area. So the picture keeps its shape as long as the client area has the desktop's shape.
 * Window mode gives that window a frame: resizable at the desktop's shape, its height and place kept in
 * BOF4_reverb.ini [window] (x, y, height; first start: scale x 480 lines high, centred). Maximise and Alt+Enter
 * switch to borderless fullscreen, Alt+Enter back to the window (the game and the wrapper don't use Alt+Enter).
 * The installer writes the mode to BOF4_Rekindled.ini [display] mode=borderless|window; without it (or with the
 * wrapper in exclusive fullscreen) this does nothing. */
#include <windows.h>
#include <string.h>

#define FRAMED (WS_OVERLAPPEDWINDOW | WS_VISIBLE | WS_CLIPSIBLINGS)

static HWND g_wnd; static WNDPROC g_prev; static LONG g_popup;
static int g_framed, g_have_place, g_init, g_aw, g_ah, g_shown;   /* g_aw:g_ah the desktop's shape */
static WINDOWPLACEMENT g_place = {sizeof g_place};
static char g_ini[MAX_PATH];

static SIZE frame(void) {                               /* window size minus client size */
    RECT r = {0, 0, 0, 0}; SIZE s;
    AdjustWindowRectEx(&r, FRAMED & ~WS_VISIBLE, FALSE, 0);
    s.cx = r.right - r.left; s.cy = r.bottom - r.top; return s;
}

static void save(void) {
    WINDOWPLACEMENT p = {sizeof p}; char v[16];
    if (!g_framed || !GetWindowPlacement(g_wnd, &p)) return;
    g_place = p; g_have_place = 1;
#define PUT(k, n) (wsprintfA(v, "%d", n), WritePrivateProfileStringA("window", k, v, g_ini))
    PUT("x", p.rcNormalPosition.left); PUT("y", p.rcNormalPosition.top);
    PUT("height", p.rcNormalPosition.bottom - p.rcNormalPosition.top - frame().cy);
}

/* first time framed: the ini's height and place, or scale x 480 lines, centred; fitted to the work area of the
   monitor it lands on */
static void load_place(void) {
    MONITORINFO mi = {sizeof mi}; RECT r; HMONITOR mon; SIZE f = frame();
    int scale = GetPrivateProfileIntA("window", "scale", 2, g_ini), w, h, x, y;
    h = GetPrivateProfileIntA("window", "height", 480 * (scale > 0 ? scale : 2), g_ini);
    if (h < 240) h = 240;
    w = MulDiv(h, g_aw, g_ah);
    x = GetPrivateProfileIntA("window", "x", MAXLONG, g_ini); y = GetPrivateProfileIntA("window", "y", MAXLONG, g_ini);
    SetRect(&r, x, y, x + w, y + h);
    if (x == MAXLONG || !(mon = MonitorFromRect(&r, MONITOR_DEFAULTTONULL))) {   /* none saved, or that monitor is gone */
        x = MAXLONG; mon = MonitorFromWindow(g_wnd, MONITOR_DEFAULTTONEAREST);
    }
    GetMonitorInfoA(mon, &mi);
    if (w > mi.rcWork.right - mi.rcWork.left - f.cx) { w = mi.rcWork.right - mi.rcWork.left - f.cx; h = MulDiv(w, g_ah, g_aw); }
    if (h > mi.rcWork.bottom - mi.rcWork.top - f.cy) { h = mi.rcWork.bottom - mi.rcWork.top - f.cy; w = MulDiv(h, g_aw, g_ah); }
    if (x == MAXLONG) {                                 /* centred; placement counts from the work area */
        x = (mi.rcWork.right - mi.rcWork.left - w - f.cx) / 2 + mi.rcWork.left - mi.rcMonitor.left;
        y = (mi.rcWork.bottom - mi.rcWork.top - h - f.cy) / 2 + mi.rcWork.top - mi.rcMonitor.top;
    }
    SetRect(&g_place.rcNormalPosition, x, y, x + w + f.cx, y + h + f.cy);
    g_have_place = 1;
}

static void set_framed(int on) {
    g_framed = on;
    if (on) {
        if (!g_have_place) load_place();
        g_place.showCmd = SW_SHOWNORMAL;
        SetWindowLongA(g_wnd, GWL_STYLE, FRAMED);
        SetWindowPos(g_wnd, HWND_NOTOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_FRAMECHANGED);
        SetWindowPlacement(g_wnd, &g_place);
    } else {                                            /* borderless: the monitor the window is on */
        MONITORINFO mi = {sizeof mi};
        if (g_shown) { g_shown = 0; while (ShowCursor(FALSE) >= 0); }   /* hidden again, as the game has it */
        GetMonitorInfoA(MonitorFromWindow(g_wnd, MONITOR_DEFAULTTONEAREST), &mi);
        SetWindowLongA(g_wnd, GWL_STYLE, g_popup);
        SetWindowPos(g_wnd, HWND_TOP, mi.rcMonitor.left, mi.rcMonitor.top, mi.rcMonitor.right - mi.rcMonitor.left,
                     mi.rcMonitor.bottom - mi.rcMonitor.top, SWP_FRAMECHANGED | SWP_SHOWWINDOW);
    }
}

static void fullscreen(int on) { if (on == g_framed) { save(); set_framed(!on); } }

static LRESULT CALLBACK proc(HWND h, UINT m, WPARAM w, LPARAM l) {
    switch (m) {
    case WM_SYSKEYDOWN:
        if (w == VK_RETURN && l & (1 << 29)) {         /* Alt+Enter (repeats ignored) */
            if (!(l & (1 << 30))) fullscreen(g_framed);
            return 0;
        }
        break;
    case WM_SYSCOMMAND:
        if ((w & 0xFFF0) == SC_KEYMENU) return 0;       /* Alt alone would open the window menu and pause the game */
        if ((w & 0xFFF0) == SC_MAXIMIZE) { fullscreen(1); return 0; }
        break;
    case WM_SIZE:
        if (w == SIZE_MAXIMIZED && g_framed) fullscreen(1);   /* maximised some other way (Win+Up, snap) */
        break;
    case WM_SIZING: {                                   /* keep the desktop's shape */
        RECT *r = (RECT *)l; SIZE f = frame();
        int cw = r->right - r->left - f.cx, ch = r->bottom - r->top - f.cy;
        if (w == WMSZ_TOP || w == WMSZ_BOTTOM) r->right = r->left + MulDiv(ch, g_aw, g_ah) + f.cx;
        else if (w == WMSZ_TOPLEFT || w == WMSZ_TOPRIGHT) r->top = r->bottom - MulDiv(cw, g_ah, g_aw) - f.cy;
        else r->bottom = r->top + MulDiv(cw, g_ah, g_aw) + f.cy;
        return TRUE;
    }
    case WM_GETMINMAXINFO:
        if (g_framed) {
            SIZE f = frame();
            ((MINMAXINFO *)l)->ptMinTrackSize.x = MulDiv(240, g_aw, g_ah) + f.cx;
            ((MINMAXINFO *)l)->ptMinTrackSize.y = 240 + f.cy;
        }
        break;
    case WM_EXITSIZEMOVE: save(); break;
    case WM_SETCURSOR:                                  /* the game hides the cursor: show it on the frame */
        if (g_framed && (LOWORD(l) == HTCLIENT) == g_shown) {
            g_shown = !g_shown;
            if (g_shown) while (ShowCursor(TRUE) < 0); else while (ShowCursor(FALSE) >= 0);
        }
        break;
    }
    return CallWindowProcA(g_prev, h, m, w, l);
}

/* The game reads the keyboard through DirectInput: Alt+Enter would also be an Enter (confirm). Its keyboard
   device's GetDeviceState hides Enter while Alt is down. */
#define KEYBOARD (*(void ***)0x00ABC56C)                /* IDirectInputDevice* */
typedef HRESULT (__stdcall *get_state_t)(void *, DWORD, void *);
static get_state_t g_get_state;
static HRESULT __stdcall get_state(void *dev, DWORD n, void *buf) {
    HRESULT r = g_get_state(dev, n, buf); unsigned char *k = buf;
    if (r == 0 && n == 256 && (k[0x38] | k[0xB8]) & 0x80) k[0x1C] = k[0x9C] = 0;   /* Alt: no Enter, numpad Enter */
    return r;
}
static void hook_keyboard(void) {
    void **vt; DWORD old;
    if (!KEYBOARD) return;
    vt = *(void ***)KEYBOARD;
    if (!VirtualProtect(&vt[9], sizeof vt[9], PAGE_READWRITE, &old)) return;
    g_get_state = (get_state_t)vt[9]; vt[9] = (void *)get_state;
    VirtualProtect(&vt[9], sizeof vt[9], old, &old);
}

static BOOL CALLBACK find(HWND h, LPARAM l) {
    char c[16];
    if (GetClassNameA(h, c, sizeof c) && !lstrcmpA(c, "Bof4")) { g_wnd = h; return FALSE; }
    return TRUE;
}

/* every presented frame (fps60.c), on the game's thread: the first one sets things up */
void window_tick(void) {
    char ini[MAX_PATH], mode[16], pres[16], *p;
    if (g_wnd && !g_get_state) hook_keyboard();      /* once the game has its keyboard */
    if (g_framed && !(GetWindowLongA(g_wnd, GWL_STYLE) & WS_CAPTION))
        set_framed(1);                                  /* a resolution change (Screen adjust) made it a popup again */
    if (g_framed && GetForegroundWindow() == g_wnd) {  /* the wrapper keeps the mouse in the picture: free it */
        RECT c, s;
        GetClipCursor(&c);
        SetRect(&s, GetSystemMetrics(SM_XVIRTUALSCREEN), GetSystemMetrics(SM_YVIRTUALSCREEN),
                GetSystemMetrics(SM_XVIRTUALSCREEN) + GetSystemMetrics(SM_CXVIRTUALSCREEN),
                GetSystemMetrics(SM_YVIRTUALSCREEN) + GetSystemMetrics(SM_CYVIRTUALSCREEN));
        if (!EqualRect(&c, &s)) ClipCursor(NULL);
        if (GetCapture() == g_wnd) ReleaseCapture();    /* and captures it: the frame would get no clicks */
    }
    if (g_init) return;
    g_init = 1;
    GetModuleFileNameA(NULL, ini, MAX_PATH);
    if (!(p = strrchr(ini, '\\'))) return;
    lstrcpyA(p + 1, "BOF4_Rekindled.ini");
    GetPrivateProfileStringA("display", "mode", "", mode, sizeof mode, ini);
    lstrcpyA(p + 1, "dxcfg.ini");
    GetPrivateProfileStringA("general", "presentation", "", pres, sizeof pres, ini);
    if (lstrcmpiA(pres, "windowed")) return;          /* exclusive fullscreen: leave it to the wrapper */
    lstrcpyA(p + 1, "BOF4_reverb.ini"); lstrcpyA(g_ini, ini);
    if (lstrcmpA(mode, "window") && lstrcmpA(mode, "borderless")) return;
    EnumThreadWindows(GetCurrentThreadId(), find, 0);
    if (!g_wnd) return;
    g_aw = GetSystemMetrics(SM_CXSCREEN); g_ah = GetSystemMetrics(SM_CYSCREEN);   /* display=desktop: the primary's */
    g_popup = GetWindowLongA(g_wnd, GWL_STYLE);
    g_prev = (WNDPROC)SetWindowLongPtrA(g_wnd, GWLP_WNDPROC, (LONG_PTR)proc);
    if (!lstrcmpA(mode, "window")) set_framed(1);
}
