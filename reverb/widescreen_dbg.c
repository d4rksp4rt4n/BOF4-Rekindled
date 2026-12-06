/* Widescreen (option "widescreen", experimental).
 *
 * The game draws the PS1's 320x240 picture stretched to the render size from bof4.cfg (SetScale: x * W / 320,
 * y * H / 240), so at 16:9 everything is a third too wide. Every frame is one batch of screen-space D3DTLVERTEX
 * (0xA7C1D0) and a command list (0xA758B8); right before the screen pass replays it, every x is squeezed toward
 * the centre by (4/3) / (W/H). The 3D scene then has correct proportions and fills the sides (the exe's culls are
 * widened so the polygons there exist); 2D (menus, text, HUD) stays in the centred 4:3 area.
 * Exceptions, so the picture has no 4:3 frame:
 *  - 2D primitives covering the whole width (fades, flashes, letterbox bars) are not squeezed, nor are runs of
 *    textured 2D tiles that together span exactly the 4:3 width (backdrops such as the Sand Flier
 *    race's, summon skies, cloud layers drawn for the 4:3 frame): they are stretched with the screen;
 *  - nor is a full-screen picture on the sprite layer (rhw 0.1: the Camp menu's background);
 *  - nor are full-height 2D primitives flagged 0x2000: the previous screen redrawn from a capture texture (the battle
 *    swirl, two half-screen quads; the forest's heat haze, strips), which holds the full widescreen picture: the
 *    frame buffer copy it comes from is drawn again from the finished screen batch (wide_page);
 *  - untextured 2D keeps the corners it has at or beyond the left/right edge: masks reach the screen edges (the world
 *    map's vignette, the battle target scope, wipes, a spell's dark fade). Semi-transparent untextured 2D is
 *    squeezed whole unless it is that wide fade (a quarter of the screen, a corner on the edge): the Shrine's laser
 *    beams and lamp glows, drawn in 2D, would bend or flicker there (their corners land on the edge now and then);
 *  - textured plain 2D (rhw 1, z 0.01) is cut to the 4:3 area, as a 4:3 screen would: menus sliding off past its
 *    edge would otherwise show up in the side bars; except runs of tiles reaching past both edges (sky panoramas such
 *    as the plains', spell effects such as Gigaflare, Blizzard's backdrop) and single-pass semi-transparent pictures
 *    (effects such as Blizzard's snow), which only get squeezed;
 *  - a big backdrop in pieces (big opaque tiles in one row covering the 4:3 width, such as the Breath attacks' skies
 *    and Kaiser Breath's Earth) is fitted: squeezed only as far as it still covers the screen, and slid to close a
 *    gap, so a panning or zooming picture never jumps between squeezed and stretched;
 *  - HUD panels (with their text and icons) move to the screen edges: all of them in the fishing minigame (but its
 *    depth gauge, whose marker is drawn apart from it, at the bottom right), the
 *    bottom ones on maps (the world map's Menu panel and road box), top-left ones (the compass in towns and
 *    fields), the Enemy(s) box in battle;
 *  - viewports (the command list can switch to a sub-rectangle) are squeezed with their contents, unless they
 *    span the whole width.
 * At 4:3 (or narrower) nothing changes. The batch is restored after the replay.
 * With 60 fps the in-between frame is the real one's batch with moved vertices: it gets the real frame's decisions
 * (wide_hold), as judging it anew could flip a picture between squeezed and stretched for that one frame where a
 * tile moved half a pixel off an edge (the opening's sky and far ground cracking while the camera pans). */
#include <windows.h>
#include <string.h>
#include <stdlib.h>
#include <stdio.h>
static FILE *g_dbg; static int g_dk, g_bad;
int g_dbg_one, g_dbg_shot = -1, g_dbg_w, g_dbg_h;   /* shared with the debug fps60.c: one-frame dump, screenshot */

static volatile long g_frames, g_exc, g_busy;
static HANDLE g_log = INVALID_HANDLE_VALUE;
static void log_raw(const char *s) {
    DWORD w;
    if (g_log != INVALID_HANDLE_VALUE) { WriteFile(g_log, s, lstrlenA(s), &w, 0); FlushFileBuffers(g_log); }
}
void crash_log(const char *s) {                              /* (the debug fps60.c logs through it too) */
    static char h[64]; SYSTEMTIME t;
    GetLocalTime(&t);
    wsprintfA(h, "%02d:%02d:%02d frame %ld: ", t.wHour, t.wMinute, t.wSecond, g_frames);
    log_raw(h); log_raw(s); log_raw("\r\n");
}
static LONG CALLBACK crash_veh(EXCEPTION_POINTERS *e) {
    static char b[600];
    DWORD c = e->ExceptionRecord->ExceptionCode;
    CONTEXT *x = e->ContextRecord;
    DWORD *sp = (DWORD *)(size_t)x->Esp;
    char *q; int i;
    if (c < 0x80000000) return EXCEPTION_CONTINUE_SEARCH;            /* warnings and errors, not notices */
    if (InterlockedExchange(&g_busy, 1)) return EXCEPTION_CONTINUE_SEARCH;
    if (InterlockedIncrement(&g_exc) <= 20) {
        wsprintfA(b, "exception %08lX at %08lX info %08lX %08lX", c, (DWORD)(size_t)e->ExceptionRecord->ExceptionAddress,
                  (DWORD)e->ExceptionRecord->ExceptionInformation[0], (DWORD)e->ExceptionRecord->ExceptionInformation[1]);
        crash_log(b);
        wsprintfA(b, "  eax %08lX ebx %08lX ecx %08lX edx %08lX esi %08lX edi %08lX ebp %08lX esp %08lX",
                  x->Eax, x->Ebx, x->Ecx, x->Edx, x->Esi, x->Edi, x->Ebp, x->Esp);
        crash_log(b);
        q = b; q += wsprintfA(q, "  stack");
        if (!IsBadReadPtr(sp, 48 * 4)) for (i = 0; i < 48; i++) q += wsprintfA(q, " %08lX", sp[i]);
        crash_log(b);
    }
    g_busy = 0;
    return EXCEPTION_CONTINUE_SEARCH;
}
static void crash_exit(void) { crash_log("process exit (DLL unloading)"); }
#include <math.h>

typedef unsigned char u8; typedef unsigned int u32;
struct Patch { u32 va; int n; u8 own[16], wide[16]; };
static const struct Patch g_cull[] = {
    {0x417F7F, 1, {16}, {112}},
    {0x417F83, 2, {96,1}, {240,2}},
    {0x417F9A, 1, {16}, {112}},
    {0x417F9E, 2, {96,1}, {240,2}},
    {0x417FB5, 1, {16}, {112}},
    {0x417FB9, 2, {96,1}, {240,2}},
    {0x417FD7, 1, {16}, {112}},
    {0x417FDB, 2, {96,1}, {240,2}},
    {0x4266F9, 1, {16}, {112}},
    {0x4266FD, 2, {96,1}, {240,2}},
    {0x426714, 1, {16}, {112}},
    {0x426718, 2, {96,1}, {240,2}},
    {0x426736, 1, {16}, {112}},
    {0x42673A, 2, {96,1}, {240,2}},
    {0x426758, 1, {16}, {112}},
    {0x42675C, 2, {96,1}, {240,2}},
    {0x439982, 1, {16}, {112}},
    {0x439986, 2, {96,1}, {240,2}},
    {0x4399A4, 1, {16}, {112}},
    {0x4399A8, 2, {96,1}, {240,2}},
    {0x4399C6, 1, {16}, {112}},
    {0x4399CA, 2, {96,1}, {240,2}},
    {0x4399E8, 1, {16}, {112}},
    {0x4399EC, 2, {96,1}, {240,2}},
    {0x449FAB, 1, {16}, {112}},
    {0x449FAF, 2, {96,1}, {240,2}},
    {0x46E6E0, 1, {16}, {112}},
    {0x46E6E3, 2, {96,1}, {240,2}},
    {0x46E701, 1, {16}, {112}},
    {0x46E705, 2, {96,1}, {240,2}},
    {0x46E721, 1, {16}, {112}},
    {0x46E725, 2, {96,1}, {240,2}},
    {0x46E742, 1, {16}, {112}},
    {0x46E745, 2, {96,1}, {240,2}},
    {0x5F31B0, 1, {16}, {112}},
    {0x5F31B4, 2, {96,1}, {240,2}},
    {0x5F31CB, 1, {16}, {112}},
    {0x5F31CF, 2, {96,1}, {240,2}},
    {0x5F31ED, 1, {16}, {112}},
    {0x5F31F1, 2, {96,1}, {240,2}},
    {0x5F320F, 1, {16}, {112}},
    {0x5F3213, 2, {96,1}, {240,2}},
    {0x65F248, 1, {16}, {112}},
    {0x65F24C, 2, {96,1}, {240,2}},
    {0x65F268, 1, {16}, {112}},
    {0x65F26C, 2, {96,1}, {240,2}},
    {0x65F289, 1, {16}, {112}},
    {0x65F28C, 2, {96,1}, {240,2}},
    {0x65F2AA, 1, {16}, {112}},
    {0x65F2AE, 2, {96,1}, {240,2}},
    {0x65FEE5, 1, {16}, {112}},
    {0x65FEE9, 2, {96,1}, {240,2}},
    {0x65FF06, 1, {16}, {112}},
    {0x65FF09, 2, {96,1}, {240,2}},
    {0x65FF27, 1, {16}, {112}},
    {0x65FF2B, 2, {96,1}, {240,2}},
    {0x65FF47, 1, {16}, {112}},
    {0x65FF4B, 2, {96,1}, {240,2}},
    {0x661154, 1, {16}, {112}},
    {0x661157, 2, {96,1}, {240,2}},
    {0x661175, 1, {16}, {112}},
    {0x661179, 2, {96,1}, {240,2}},
    {0x661195, 1, {16}, {112}},
    {0x661199, 2, {96,1}, {240,2}},
    {0x6611B6, 1, {16}, {112}},
    {0x6611B9, 2, {96,1}, {240,2}},
    {0x6625A6, 1, {16}, {112}},
    {0x6625AA, 2, {96,1}, {240,2}},
    {0x6625C1, 1, {16}, {112}},
    {0x6625C5, 2, {96,1}, {240,2}},
    {0x6625E3, 1, {16}, {112}},
    {0x6625E7, 2, {96,1}, {240,2}},
    {0x662605, 1, {16}, {112}},
    {0x662609, 2, {96,1}, {240,2}},
    {0x66317E, 1, {16}, {112}},
    {0x663182, 2, {96,1}, {240,2}},
    {0x663199, 1, {16}, {112}},
    {0x66319D, 2, {96,1}, {240,2}},
    {0x6631BB, 1, {16}, {112}},
    {0x6631BF, 2, {96,1}, {240,2}},
    {0x6631DD, 1, {16}, {112}},
    {0x6631E1, 2, {96,1}, {240,2}},
    {0x66365D, 1, {16}, {112}},
    {0x663660, 2, {96,1}, {240,2}},
    {0x66367E, 1, {16}, {112}},
    {0x663682, 2, {96,1}, {240,2}},
    {0x66369E, 1, {16}, {112}},
    {0x6636A2, 2, {96,1}, {240,2}},
    {0x6636BF, 1, {16}, {112}},
    {0x6636C2, 2, {96,1}, {240,2}},
    {0x6660EF, 1, {16}, {112}},
    {0x6660F3, 2, {96,1}, {240,2}},
    {0x66610A, 1, {16}, {112}},
    {0x66610E, 2, {96,1}, {240,2}},
    {0x66612C, 1, {16}, {112}},
    {0x666130, 2, {96,1}, {240,2}},
    {0x66614E, 1, {16}, {112}},
    {0x666152, 2, {96,1}, {240,2}},
    {0x66733F, 1, {16}, {112}},
    {0x667343, 2, {96,1}, {240,2}},
    {0x667361, 1, {16}, {112}},
    {0x667365, 2, {96,1}, {240,2}},
    {0x667383, 1, {16}, {112}},
    {0x667387, 2, {96,1}, {240,2}},
    {0x6673A5, 1, {16}, {112}},
    {0x6673A9, 2, {96,1}, {240,2}},
    {0x417F8A, 1, {16}, {112}},
    {0x417F8E, 2, {16,1}, {80,2}},
    {0x417FA5, 1, {16}, {112}},
    {0x417FA9, 2, {16,1}, {80,2}},
    {0x417FC7, 1, {16}, {112}},
    {0x417FCB, 2, {16,1}, {80,2}},
    {0x417FE5, 1, {16}, {112}},
    {0x417FE9, 2, {16,1}, {80,2}},
    {0x426704, 1, {16}, {112}},
    {0x426708, 2, {16,1}, {80,2}},
    {0x426726, 1, {16}, {112}},
    {0x42672A, 2, {16,1}, {80,2}},
    {0x426748, 1, {16}, {112}},
    {0x42674C, 2, {16,1}, {80,2}},
    {0x426766, 1, {16}, {112}},
    {0x42676A, 2, {16,1}, {80,2}},
    {0x439994, 1, {16}, {112}},
    {0x439998, 2, {16,1}, {80,2}},
    {0x4399B6, 1, {16}, {112}},
    {0x4399BA, 2, {16,1}, {80,2}},
    {0x4399D8, 1, {16}, {112}},
    {0x4399DC, 2, {16,1}, {80,2}},
    {0x4399FE, 1, {16}, {112}},
    {0x439A02, 2, {16,1}, {80,2}},
    {0x449FBA, 1, {16}, {112}},
    {0x449FBE, 2, {16,1}, {80,2}},
    {0x46E6F1, 1, {16}, {112}},
    {0x46E6F5, 2, {16,1}, {80,2}},
    {0x46E711, 1, {16}, {112}},
    {0x46E715, 2, {16,1}, {80,2}},
    {0x46E733, 1, {16}, {112}},
    {0x46E737, 2, {16,1}, {80,2}},
    {0x46E757, 1, {16}, {112}},
    {0x46E75B, 2, {16,1}, {80,2}},
    {0x5F31BB, 1, {16}, {112}},
    {0x5F31BF, 2, {16,1}, {80,2}},
    {0x5F31DD, 1, {16}, {112}},
    {0x5F31E1, 2, {16,1}, {80,2}},
    {0x5F31FF, 1, {16}, {112}},
    {0x5F3203, 2, {16,1}, {80,2}},
    {0x5F321D, 1, {16}, {112}},
    {0x5F3221, 2, {16,1}, {80,2}},
    {0x65F258, 1, {16}, {112}},
    {0x65F25C, 2, {16,1}, {80,2}},
    {0x65F27A, 1, {16}, {112}},
    {0x65F27E, 2, {16,1}, {80,2}},
    {0x65F29A, 1, {16}, {112}},
    {0x65F29E, 2, {16,1}, {80,2}},
    {0x65F2BE, 1, {16}, {112}},
    {0x65F2C2, 2, {16,1}, {80,2}},
    {0x65FEF7, 1, {16}, {112}},
    {0x65FEFB, 2, {16,1}, {80,2}},
    {0x65FF17, 1, {16}, {112}},
    {0x65FF1B, 2, {16,1}, {80,2}},
    {0x65FF37, 1, {16}, {112}},
    {0x65FF3B, 2, {16,1}, {80,2}},
    {0x65FF5D, 1, {16}, {112}},
    {0x65FF61, 2, {16,1}, {80,2}},
    {0x661165, 1, {16}, {112}},
    {0x661169, 2, {16,1}, {80,2}},
    {0x661185, 1, {16}, {112}},
    {0x661189, 2, {16,1}, {80,2}},
    {0x6611A7, 1, {16}, {112}},
    {0x6611AB, 2, {16,1}, {80,2}},
    {0x6611CB, 1, {16}, {112}},
    {0x6611CF, 2, {16,1}, {80,2}},
    {0x6625B1, 1, {16}, {112}},
    {0x6625B5, 2, {16,1}, {80,2}},
    {0x6625D3, 1, {16}, {112}},
    {0x6625D7, 2, {16,1}, {80,2}},
    {0x6625F5, 1, {16}, {112}},
    {0x6625F9, 2, {16,1}, {80,2}},
    {0x662613, 1, {16}, {112}},
    {0x662617, 2, {16,1}, {80,2}},
    {0x663189, 1, {16}, {112}},
    {0x66318D, 2, {16,1}, {80,2}},
    {0x6631AB, 1, {16}, {112}},
    {0x6631AF, 2, {16,1}, {80,2}},
    {0x6631CD, 1, {16}, {112}},
    {0x6631D1, 2, {16,1}, {80,2}},
    {0x6631EB, 1, {16}, {112}},
    {0x6631EF, 2, {16,1}, {80,2}},
    {0x66366E, 1, {16}, {112}},
    {0x663672, 2, {16,1}, {80,2}},
    {0x66368E, 1, {16}, {112}},
    {0x663692, 2, {16,1}, {80,2}},
    {0x6636B0, 1, {16}, {112}},
    {0x6636B4, 2, {16,1}, {80,2}},
    {0x6636D4, 1, {16}, {112}},
    {0x6636D8, 2, {16,1}, {80,2}},
    {0x6660FA, 1, {16}, {112}},
    {0x6660FE, 2, {16,1}, {80,2}},
    {0x66611C, 1, {16}, {112}},
    {0x666120, 2, {16,1}, {80,2}},
    {0x66613E, 1, {16}, {112}},
    {0x666142, 2, {16,1}, {80,2}},
    {0x66615C, 1, {16}, {112}},
    {0x666160, 2, {16,1}, {80,2}},
    {0x667351, 1, {16}, {112}},
    {0x667355, 2, {16,1}, {80,2}},
    {0x667373, 1, {16}, {112}},
    {0x667377, 2, {16,1}, {80,2}},
    {0x667395, 1, {16}, {112}},
    {0x667399, 2, {16,1}, {80,2}},
    {0x6673B3, 1, {16}, {112}},
    {0x6673B7, 2, {16,1}, {80,2}},
    {0x50C835, 4, {102,61,96,1}, {102,61,176,1}},
    {0x50C83B, 4, {102,61,224,255}, {102,61,144,255}},
    {0x555E10, 3, {131,192,16}, {131,192,112}},
    {0x555E15, 5, {61,96,1,0,0}, {61,32,2,0,0}},
    {0x555E66, 3, {131,193,16}, {131,193,112}},
    {0x555E69, 6, {129,249,96,1,0,0}, {129,249,32,2,0,0}},
    {0x555EAF, 3, {131,194,16}, {131,194,112}},
    {0x555EB2, 6, {129,250,96,1,0,0}, {129,250,32,2,0,0}},
    {0x555EF2, 3, {131,198,16}, {131,198,112}},
    {0x555EF5, 6, {129,254,96,1,0,0}, {129,254,32,2,0,0}},
    {0x42685A, 9, {102,129,61,232,47,181,0,0,4}, {232,181,22,40,0,144,144,144,144}},
    {0x5F3311, 9, {102,129,61,232,47,181,0,0,4}, {232,254,75,11,0,144,144,144,144}},
    {0x65F47B, 9, {102,129,61,232,47,181,0,0,4}, {232,148,138,4,0,144,144,144,144}},
    {0x660122, 9, {102,129,61,232,47,181,0,0,4}, {232,237,125,4,0,144,144,144,144}},
    {0x66134C, 9, {102,129,61,232,47,181,0,0,4}, {232,195,107,4,0,144,144,144,144}},
    {0x662707, 9, {102,129,61,232,47,181,0,0,4}, {232,8,88,4,0,144,144,144,144}},
    {0x6632DF, 9, {102,129,61,232,47,181,0,0,4}, {232,48,76,4,0,144,144,144,144}},
    {0x666250, 9, {102,129,61,232,47,181,0,0,4}, {232,191,28,4,0,144,144,144,144}},
    {0x6674A7, 9, {102,129,61,232,47,181,0,0,4}, {232,104,10,4,0,144,144,144,144}}};
static const struct Patch g_window[] = {
    {0x6A7F05, 14, {144,144,144,144,144,144,144,144,144,144,144,144,144,144}, {102,209,37,8,48,181,0,102,209,37,10,48,181,0}},
    {0x65ECF9, 13, {102,161,28,216,186,0,102,139,13,30,216,186,0}, {232,56,146,4,0,144,144,144,144,144,144,144,144}},
    {0x65ED47, 5, {232,68,2,0,0}, {232,35,146,4,0}}};

static int dbg_swap(const struct Patch *t, int n, int own) {    /* all to the game's own bytes or all to widescreen */
    int i; DWORD o;
    for (i = 0; i < n; i++)
        if (memcmp((void *)(size_t)t[i].va, own ? t[i].wide : t[i].own, t[i].n)) return 0;   /* not the expected state */
    for (i = 0; i < n; i++) {
        void *f = (void *)(size_t)t[i].va;
        if (!VirtualProtect(f, t[i].n, PAGE_EXECUTE_READWRITE, &o)) return 0;
        memcpy(f, own ? t[i].own : t[i].wide, t[i].n);
        VirtualProtect(f, t[i].n, o, &o); FlushInstructionCache(GetCurrentProcess(), f, t[i].n);
    }
    return 1;
}
/* which parts are the game's own (shared with the debug fps60.c): the exe's screen-bounds checks and depth clamp
   (F2), its block window (F3), and this pass (g_dbg_43: the whole picture squeezed into the centre, as on 4:3) */
int g_own2, g_own3, g_dbg_43;
void dbg_set_wide(int own2, int own3, int own43) {
    if (own2 != g_own2 && dbg_swap(g_cull, sizeof g_cull / sizeof *g_cull, own2)) g_own2 = own2;
    if (own3 != g_own3 && dbg_swap(g_window, sizeof g_window / sizeof *g_window, own3)) g_own3 = own3;
    g_dbg_43 = own43;
}
#define MEM(t, a) (*(t *)(size_t)(a))
/* the frame's vertex buffer and command list: the exe (widescreen part) reads their addresses from its variables
   [vertex base][command base][pending vertex][pending command], switching to the pending ones at a frame start */
#define BUF_VARS 0x6A7C60
#define VTX_BASE MEM(u32, BUF_VARS)
#define VTX_PTR  0x96DA70
#define CMD_BASE MEM(u32, BUF_VARS + 4)
#define CMD_PTR  0x96DA7C
#define BIG_VTX  65536         /* the game's own: 8192 vertices and 2048 commands, too few once the sides are drawn */
#define BIG_CMD  16384         /* (a busy town such as Synesta overflowed both into the game's variables) */
#define POOL_VARS (BUF_VARS + 16) /* [pool 0][pool 1]: the map's polygon packets, 2048 of 84 bytes each by frame parity */
#define BIG_POLY 8192          /* (Synesta overflowed them too, into the program number at 0xBAB408) */
#define GAME_VTX 0xA7C1D0u     /* the game's own vertex buffer */
#define EXEC     0x40A8A0      /* replays the batch: (surface, rect, flag) */
#define MAX_VP   64
#define UI_Z     0.01f         /* z of plain 2D (menus, text, HUD); 2D sorted into the 3D scene (map dots) has its own */

typedef struct { float x, y, z, rhw; u32 col, spec; float u, v; } Vtx;

static Vtx *g_bak; static int g_cap;
static struct { u32 *r, x, w; } g_vp[MAX_VP];

static void exec(void *surf, int *rect, int flag) { ((void (__cdecl *)(void *, int *, int))EXEC)(surf, rect, flag); }

/* cut a (squeezed) 2D primitive to [cl, cr]: gone if outside; an axis-aligned quad partly outside gets its x and
   texture coordinates clamped (others are left as they are) */
static void clip(Vtx *p, int n, float cl, float cr) {
    float x0 = 1e30f, x1 = -1e30f, du, dv;
    int i, a = -1, b = -1;
    for (i = 0; i < n; i++) { if (p[i].x < x0) x0 = p[i].x; if (p[i].x > x1) x1 = p[i].x; }
    if (x1 <= cl || x0 >= cr) { for (i = 0; i < n; i++) p[i].x = cl; return; }
    if (x0 >= cl && x1 <= cr) return;
    for (i = 0; i < n; i++) {
        if (fabsf(p[i].x - x0) > 0.01f && fabsf(p[i].x - x1) > 0.01f) return;     /* not axis-aligned */
        if (fabsf(p[i].x - x0) <= 0.01f) a = i;
    }
    for (i = 0; i < n; i++) if (fabsf(p[i].x - x1) <= 0.01f && fabsf(p[i].y - p[a].y) < 0.01f) b = i;
    if (b < 0) return;
    du = (p[b].u - p[a].u) / (x1 - x0); dv = (p[b].v - p[a].v) / (x1 - x0);
    for (i = 0; i < n; i++) {
        float x = p[i].x < cl ? cl : p[i].x > cr ? cr : p[i].x;
        p[i].u += (x - p[i].x) * du; p[i].v += (x - p[i].x) * dv; p[i].x = x;
    }
}

typedef struct { u32 w, tex; int v0, n; float x0, x1, y0, y1, fk, fs, push, sh; u8 flat, keep, pair, onw, clipui; } Prim;
static Prim *g_p; static int g_cap_p;
static u8 *g_kx; static int g_cap_kx;                          /* per vertex: an untextured corner kept on the edge */

/* per frame: texture -> x range of its 2D primitives (open addressing; a full table just means "not found") */
#define TEX_SLOTS 2048
typedef struct { u32 tex; float x0, x1, gap; int n, edge; } TexSpan;  /* gap: widest one between pieces (-1: not yet) */
static TexSpan g_tex[TEX_SLOTS];
static TexSpan *tex_span(u32 tex) {
    u32 h = (tex * 2654435761u) >> 21, i;                       /* 11 bits */
    for (i = 0; i < TEX_SLOTS; i++, h = (h + 1) & (TEX_SLOTS - 1)) {
        TexSpan *s = &g_tex[h];
        if (s->tex == tex + 1) return s;                         /* stored + 1: 0 marks an empty slot */
        if (!s->tex) { s->tex = tex + 1; s->x0 = 1e30f; s->x1 = -1e30f; s->gap = -1; return s; }
    }
    return NULL;
}

/* the widest gap between x ranges (pieces of one picture lie side by side: no gap wider than a seam) */
typedef struct { float x0, x1; int i; } Span;
static Span *g_sp; static int g_sp_cap, *g_win, g_win_cap;     /* g_win: menu windows of the frame */
static int span_cmp(const void *a, const void *b) { float d = ((const Span *)a)->x0 - ((const Span *)b)->x0; return (d > 0) - (d < 0); }
static float max_gap(Span *sp, int n) {
    float e, g = 0;
    int i;
    if (n < 2) return 0;
    qsort(sp, n, sizeof *sp, span_cmp);
    for (e = sp[0].x1, i = 1; i < n; i++) { if (sp[i].x0 - e > g) g = sp[i].x0 - e; e = fmaxf(e, sp[i].x1); }
    return g;
}

/* a tile of a sky picture: a quarter of the screen wide and high, on screen vertically (a ground mesh drawn with the
   same command word has huge pieces below the screen), and a plain rectangle (Mudflow's ground is a grid of skewed
   2D quads, some as big: fitting a few rows of it opened square holes between them) */
static int big_tile(const Prim *p, const Vtx *v, float l, float r, float t, float bt) {
    int i;
    if (!(p->x1 - p->x0 >= 0.25f * (r - l) && p->y1 - p->y0 >= 0.25f * (bt - t) && p->y0 < bt && p->y1 > t)) return 0;
    for (i = p->v0; i < p->v0 + p->n; i++)
        if ((fabsf(v[i].x - p->x0) > 0.5f && fabsf(v[i].x - p->x1) > 0.5f) ||
            (fabsf(v[i].y - p->y0) > 0.5f && fabsf(v[i].y - p->y1) > 0.5f)) return 0;
    return 1;
}

/* The fishing minigame's HUD (compass, location name, the Cast/Menu/Help panel) sits at the edges of the 4:3 frame;
   on a wide screen it moves to the screen edges. The PS1 game loads each mode's data at 0x6B0000; the fishing
   minigame's starts with this table (the same at every fishing spot, never on a map, in battle or in menus). */
#define FISH_DATA 0x6B0000
static const u8 FISH_SIG[16] = { 0x20, 0x03, 0x20, 0x03, 0x43, 0x03, 0x60, 0x03, 0x71, 0x03, 0x92, 0x03, 0xAC, 0x03, 0xC8, 0x03 };
static int fishing(void) { return !memcmp((const void *)(size_t)FISH_DATA, FISH_SIG, sizeof FISH_SIG); }

/* Which HUD panels move, by screen. The main program number is 2 on maps (towns, fields, the world map, fishing
   spots), 1 while a map is entered, 6 while the camera turns, 4 during a talk or event on a map, 3 in the Camp menu
   (whose first and last frames still show the map, before its full-screen background is drawn), 5 in battle, 7 in
   a shop's menu (its first and last frames still show the compass), 8 in an inn's save menu, 10 in a Manillo
   shop's menu (whose fades still show the compass too). */
#define PROG_ID    0xBAB408
enum { HUD_ALL = 1, HUD_BOTTOM = 2, HUD_TOPLEFT = 4, HUD_TOPRIGHT = 8 };
static int hud_mode(int menu_bg) {
    int prog = MEM(u8, PROG_ID);
    if (fishing()) return HUD_ALL;                               /* compass, location name, Cast/Menu/Help panel */
    if (prog == 5) return HUD_TOPRIGHT | HUD_TOPLEFT;            /* battle: the Enemy(s) box; the map's compass */
    if ((prog == 1 || prog == 2 || prog == 6 || prog == 3) && !menu_bg)   /* not behind the Camp background */
        return HUD_TOPLEFT | HUD_BOTTOM;     /* maps: the compass of towns and fields, the world map's bottom panels */
    if (prog == 4 || prog == 7 || prog == 8 || prog == 10)  /* talking, shops, inns: the compass */
        return HUD_TOPLEFT;                                  /* (dialogue, choices, the shop stay) */
    return 0;
}

/* a piece of the UI layer: plain 2D, or a two-pass frame on the sprite layer (rhw 0.1: the fishing panel's and the
   Enemy(s) box's backdrops; single sprites there are characters and NPCs, which stay where they stand; on maps only
   opaque boxes of some size, the Menu box of map travel behind its key labels: a chimney's smoke, two-pass tiles a
   few percent of the screen wide, would join the compass and be pushed near the bottom, as in Chedo), not taken by a
   backdrop rule (single-pass translucent labels, such as battle's "Enemy(s)", are squeezed but not cut: keep 2) */
static int g_spr;                                             /* sprite-layer frames count (fishing, battle) */
static float g_box;                                           /* the width of such a box on maps (15% of the screen) */
static int ui_piece(const Prim *p, const Vtx *v) {
    return (!p->keep || p->keep == 2) && fabsf(v[p->v0].z - UI_Z) < 1e-6f &&
           (p->flat || (p->pair && (g_spr || (!(p->w & 0x20) && p->x1 - p->x0 >= g_box)) &&
                        fabsf(v[p->v0].rhw - 0.1f) < 1e-6f));
}

/* HUD panels to the screen edges: windows (two-pass frames, or tiles flagged 0x4000) that touch or overlap are one
   panel (neighbouring panels a few pixels apart, such as battle's Enemy(s) and turn boxes, stay separate; a dialogue
   box of 0x4000 tiles covers the windows drawn before it, the fishing spot's Menu panel, rather than joining them); a panel
   left of the centre moves left by the width of the side bar, one right of it moves right, one across the centre (a
   message box) stays. Every UI piece lying within a panel (its text and icons) moves with it, as does a sprite lying
   wholly inside one and drawn after it (the world map's road arrows, on the map's sprite layer, unlike the roads
   drawn before the HUD); untextured pieces only when they
   are rectangles (a box's dark fill). Anything else stays: the hero's sprite, the fishing line, the black shapes of a
   screen wipe or of the world map's vignette that happen to lie over a panel.
   Outside the fishing minigame only the panels of some regions move (sel: bottom, top-left, top-right), and any
   textured box of some size counts as a window too (the world map's empty road boxes). A UI piece follows the
   panel of the smallest window it lies in (text overlaps its box, so it is part of the box's panel), not the
   outline of a merged panel: battle's submenu joins the command menu and turn box into one L-shaped panel whose
   outline covers the Enemy(s) box. A sprite (the road arrows, between the road boxes) uses the outline.
   Spell sparkles and screen captures (flagged 0x2000) are never windows, nor are sprites on the UI layer by size
   alone (the party running past the compass in a field), and a top-left panel only moves when it has
   a two-pass window frame (the compass), not for a cloud of a summon drawn there. */
static int in_box(const Prim *p, const float *b, float m) {
    return p->x0 >= b[0] - m && p->x1 <= b[1] + m && p->y0 >= b[2] - m && p->y1 <= b[3] + m;
}
static int upright(const Vtx *q, int n) {                  /* every corner on its bounding box's sides */
    float x0 = q[0].x, x1 = q[0].x, y0 = q[0].y, y1 = q[0].y;
    int i;
    for (i = 1; i < n; i++) { x0 = fminf(x0, q[i].x); x1 = fmaxf(x1, q[i].x); y0 = fminf(y0, q[i].y); y1 = fmaxf(y1, q[i].y); }
    for (i = 0; i < n; i++)
        if ((fabsf(q[i].x - x0) > 0.5f && fabsf(q[i].x - x1) > 0.5f) || (fabsf(q[i].y - y0) > 0.5f && fabsf(q[i].y - y1) > 0.5f))
            return 0;
    return 1;
}
static int member(const Prim *p, const Vtx *v, const float *b, float m, int after) {
    if (!ui_piece(p, v))                                         /* a sprite of another layer: wholly inside */
        return after && p->flat && p->w & 4 && (!p->keep || p->keep == 2) && in_box(p, b, 0);
    if (!(p->w & 4) && p->w & 0x20 && p->x1 - p->x0 < 0.5f * m)   /* (m: 2% of the width) a see-through speck: */
        return 0;                                                 /* spray (the waterfall's, over the compass) */
    if ((!(p->w & 4) || p->keep == 2) && !upright(v + p->v0, p->n))  /* untextured or translucent: only a rectangle
                                              (not the vignette, nor North Chamba's fog of diamond tiles over the water) */
        return 0;
    if (!after && !upright(v + p->v0, p->n))    /* slanted and drawn before the panel: the scene (the Tomb's ghost */
        return 0;                               /* blocks); the compass needle comes after its box */
    return in_box(p, b, m);
}
#define MAX_PANEL 2048                                       /* windows per frame (the Settings screen has 600) */
static int g_par[MAX_PANEL], g_pi[MAX_PANEL];
static float g_bx[MAX_PANEL][4];
static int g_first[MAX_PANEL];                                /* first container of each panel, in drawing order */
static u8 g_frame[MAX_PANEL];                                 /* the panel has a two-pass window frame */
static u8 g_plain[MAX_PANEL];                                 /* the panel has a plain 2D window (not only sprites) */
static int g_cnt[MAX_PANEL], *g_gi, g_gi_cap;                 /* plain 2D pieces per panel; panel of each piece */
static int grow(void **p, int *cap, int n, int size);
static int root(int a) { while (g_par[a] != a) a = g_par[a] = g_par[g_par[a]]; return a; }
static void hud_push(Prim *pw, int np, const Vtx *v, float l, float r, float t, float bt, float cx, float k, int sel) {
    float m = (g_spr = (sel & (HUD_ALL | HUD_TOPRIGHT)) != 0, g_box = 0.15f * (r - l), 0.02f * (r - l)), mj = 0.005f * (r - l), dl = cx - (cx - l) * k - l, dr = r - (cx + (r - cx) * k), h = bt - t;
    int n = 0, i, j, ci;
    for (j = 0; j < np && n < MAX_PANEL; j++)
        if (ui_piece(&pw[j], v) && !(pw[j].w & 0x2000) && pw[j].w & 4 &&
            !(pw[j].pair && pw[j].w & 0x20 && (pw[j].x1 - pw[j].x0 > 0.1f * (r - l) || pw[j].x0 < l ||  /* not a */
                pw[j].x1 > r || pw[j].y0 < t || pw[j].y1 > bt)) &&      /* two-pass puff of mist (the waterfall's) */
            (pw[j].pair || pw[j].w & 0x4000 ||
            (sel != HUD_ALL && pw[j].flat && pw[j].x1 - pw[j].x0 >= 0.03f * (r - l) && pw[j].y1 - pw[j].y0 >= 0.03f * h &&
             pw[j].x0 >= l && pw[j].x1 <= r && pw[j].y0 >= t && pw[j].y1 <= bt &&    /* on screen: not a sky tile, */
             upright(v + pw[j].v0, pw[j].n) &&                   /* upright: not the Tomb's ghost blocks, */
             (g_spr || !(pw[j].w & 0x20))))) {      /* on maps solid: not a glow (chapter 1's column of light); in
                                                   battle the Enemy(s) box is drawn see-through */
            g_pi[n] = j; g_par[n] = n; n++;
        }
    for (i = 0; i < n; i++)
        for (j = i + 1; j < n; j++) {
            const Prim *a = &pw[g_pi[i]], *b = &pw[g_pi[j]];
            float ab[4] = { a->x0, a->x1, a->y0, a->y1 }, bb[4] = { b->x0, b->x1, b->y0, b->y1 };
            if (a->x0 - mj <= b->x1 && b->x0 - mj <= a->x1 && a->y0 - mj <= b->y1 && b->y0 - mj <= a->y1 &&
                (a->w & 0x4000 || !(b->w & 0x4000)) &&  /* a box of tiles drawn over an earlier window covers it */
                (a->flat == b->flat || (a->flat ? b->x1 - b->x0 >= g_box && in_box(a, bb, mj) :
                                                  a->x1 - a->x0 >= g_box && in_box(b, ab, mj))))
                /* the sprite layer and plain 2D: a panel's backdrop (15% of the width or more) and what lies on it,
                   not a dragonfly over the fishing spot's name */
                g_par[root(i)] = root(j);
        }
    for (i = 0; i < n; i++) { g_bx[i][0] = g_bx[i][2] = 1e30f; g_bx[i][1] = g_bx[i][3] = -1e30f; g_first[i] = np; g_frame[i] = g_plain[i] = 0; }
    for (i = 0; i < n; i++) {
        const Prim *a = &pw[g_pi[i]];
        float *b = g_bx[root(i)];
        b[0] = fminf(b[0], a->x0); b[1] = fmaxf(b[1], a->x1); b[2] = fminf(b[2], a->y0); b[3] = fmaxf(b[3], a->y1);
        if (g_pi[i] < g_first[root(i)]) g_first[root(i)] = g_pi[i];
        if (a->pair && !a->keep) g_frame[root(i)] = 1;
        if (a->flat) g_plain[root(i)] = 1;
    }
    if (!grow((void **)&g_gi, &g_gi_cap, np, sizeof(int))) return;
    for (i = 0; i < n; i++) g_cnt[i] = 0;
    for (j = 0, ci = 0; j < np; j++) {                        /* the panel of each piece */
        Prim *p = &pw[j];
        const float *b = NULL;
        float best = 1e30f;
        while (ci < n && g_pi[ci] < j) ci++;
        if (ci < n && g_pi[ci] == j) b = g_bx[root(ci)];       /* a window: its own panel (not a key icon its size */
        else if (ui_piece(p, v)) {                              /* that the dialogue box's corner lies near) */
            for (i = 0; i < n; i++) {                            /* the smallest window it lies in */
                const Prim *c = &pw[g_pi[i]];
                float cb[4] = { c->x0, c->x1, c->y0, c->y1 }, a = (c->x1 - c->x0) * (c->y1 - c->y0);
                if (a < best && member(p, v, cb, m, j > g_first[root(i)])) { best = a; b = g_bx[root(i)]; }
            }
            for (i = 0; i < n && !b && upright(v + p->v0, p->n); i++) /* else the smallest panel outline (a box's dark */
                if (root(i) == i && member(p, v, g_bx[i], m, 1)) {   /* fill, across its tiles) */
                    float a = (g_bx[i][1] - g_bx[i][0]) * (g_bx[i][3] - g_bx[i][2]);
                    int k2;
                    const float *c = g_bx[i];
                    for (k2 = i + 1; k2 < n; k2++)
                        if (root(k2) == k2 && member(p, v, g_bx[k2], m, 1) &&
                            (g_bx[k2][1] - g_bx[k2][0]) * (g_bx[k2][3] - g_bx[k2][2]) < a) {
                            a = (g_bx[k2][1] - g_bx[k2][0]) * (g_bx[k2][3] - g_bx[k2][2]); c = g_bx[k2];
                        }
                    b = c;
                }
        } else
            for (i = 0; i < n && !b; i++)                        /* a sprite: inside a panel's outline */
                if (root(i) == i && member(p, v, g_bx[i], m, j > g_first[i])) b = g_bx[i];
        g_gi[j] = b ? (int)((b - g_bx[0]) / 4) : -1;
        if (b && p->flat && p->w & 4) g_cnt[g_gi[j]]++;       /* textured plain 2D pieces per panel */
    }
    for (j = 0; j < np; j++) {
        int g = g_gi[j];
        const float *b;
        if (g < 0) continue;
        b = g_bx[g];
        /* fishing: all panels but the depth gauge (bottom right; its marker is drawn apart from it) and those with
           at most two textured plain 2D pieces: a bare frame (the box around the hero while reeling, drawn around his
           spot in the scene) and the scene's sprites on the sprite layer (dragonflies, splashes and their untextured
           droplets), even when they touch, and a sprite's alone (the cast's dotted line passing over a dragonfly) */
        if ((sel & HUD_ALL && !(b[2] >= t + 0.6f * h && b[0] >= cx) && g_cnt[g] > 2 && g_plain[g]) ||
            (sel & HUD_BOTTOM && b[2] >= t + 0.6f * h) ||
            (sel & HUD_TOPLEFT && b[3] <= t + 0.25f * h && b[1] <= cx && g_frame[g]) ||
            (sel & HUD_TOPRIGHT && b[3] <= t + 0.25f * h && b[0] >= cx))
            pw[j].push = b[1] <= cx ? -dl : b[0] >= cx ? dr : 0;
    }
}

static int grow(void **p, int *cap, int n, int size) {
    void *q;
    if (n <= *cap) return 1;
    if (!(q = realloc(*p, (size_t)n * size))) return 0;
    *p = q; *cap = n; return 1;
}

static void *low_alloc(u32 n) {                     /* memory below 16 MB, where the game's 24-bit packet links reach */
    MEMORY_BASIC_INFORMATION m;
    u32 a = 0x10000;
    while (a < 0x1000000 && VirtualQuery((void *)(size_t)a, &m, sizeof m)) {
        u32 b = ((u32)(size_t)m.BaseAddress + 0xFFFF) & ~0xFFFFu, e = (u32)(size_t)m.BaseAddress + (u32)m.RegionSize;
        void *p;
        if (m.State == MEM_FREE && b + n <= e && b + n <= 0x1000000 &&
            (p = VirtualAlloc((void *)(size_t)b, n, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE))) return p;
        a = e;
    }
    return 0;
}

/* The map's block rows (exe stub at 0x65ECF9, through [ROWS_VARS], before the rows are listed around the camera
   focus, [0xB53004] x and edx (z << 8)): the game's radii in blocks (0xBAD81C to [0xB53008], 0xBAD81E to [0xB5300A])
   keep out the blocks between the camera and its focus (the opening crater's near rim, which otherwise covers the
   view). Doubled in every direction they came back; here each axis widens by its old radius to the sides and away
   from the camera, not towards it: the centre moves away from the camera by half the growth on the camera's side.
   The camera's forward direction is row 2 of its matrix (0xBAD7F4) on the ground plane, scaled so its larger
   component is 1; a near top-down view (ground part under half) also widens on every side, up to doubled straight
   down (the world map's swirl into an area, its view turning under a camera looking straight down). Rectangles
   (0x65EF90) scale the radii by 181/256 and swap them with mode bit 2 ([0xB5300D]); their rows run along z by
   [0xB53008], each across x by [0xB5300A]. Diamonds (0x65ED60, mode bit 1) widen by the centre's shift. */
#define ROWS_VARS 0x6A7FF0     /* [fn][radius a u16][radius b u16][z shift x 256]: the exe's stub (widescreen part) */
static void __cdecl wide_rows(void) {
    int mode = MEM(u8, 0xB5300D), ra = MEM(short, 0xBAD81C), rb = MEM(short, 0xBAD81E);
    float fx = MEM(short, 0xBAD800) / 4096.f, fz = MEM(short, 0xBAD804) / 4096.f, h = fmaxf(fabsf(fx), fabsf(fz)), m = fmaxf(h, 0.5f);
    float gx = fx / m, gz = fz / m, sx, sz;
    if (mode & 1) {                                              /* diamond |dx| + |dz| <= r */
        float s = 0.5f * (fabsf(gx) + fabsf(gz)) + 1 - fminf(2 * h, 1);   /* (straight down: doubled, the world map's swirl) */
        sx = 0.5f * ra * gx; sz = 0.5f * ra * gz;
        MEM(short, ROWS_VARS + 4) = (short)ceilf(ra * (1 + s)); MEM(short, ROWS_VARS + 6) = (short)ceilf(rb * (1 + s));
    } else {                                                     /* rectangle: doubled, cut by wide_rect_rows */
        sx = sz = 0;
        MEM(short, ROWS_VARS + 4) = (short)(2 * ra); MEM(short, ROWS_VARS + 6) = (short)(2 * rb);
    }
    MEM(short, 0xB53004) += (short)lroundf(sx);
    MEM(int, ROWS_VARS + 8) = (int)lroundf(sz) * 256;
}

/* A rectangle's rows (instead of 0x65EF90, through [ROWS_VARS + 12]): the doubled rectangle around the centre
   ([0xB53004] x, [0xB53006] z, in blocks) cut by the line across the view through the game's own rectangle's corner
   nearest the camera. Blocks between the camera and its focus stay out as in the game; a turned camera's bottom
   corners, at the same depth as that corner or further, keep their ground (moving the rectangle away from the
   camera instead left one of them bare). Rows go out from the centre like the game's (0, +1, -1, +2, ... up to but
   not including -Z), each listed by 0x65EE70 (x from, x to, z, x from, z). */
#define ROW_FN 0x65EE70
static void __cdecl wide_rect_rows(void) {
    int mode = MEM(u8, 0xB5300D), ra = MEM(short, 0xBAD81C), rb = MEM(short, 0xBAD81E);
    int px = mode & 2 ? ra : rb, pz = mode & 2 ? rb : ra;
    int x0 = (px * 181 + 128) >> 8, z0 = (pz * 181 + 128) >> 8, X = 2 * x0, Z = 2 * z0, cx = MEM(short, 0xB53004), cz = MEM(short, 0xB53006);
    int dz, step, n;
    float fx = MEM(short, 0xBAD800), fz = MEM(short, 0xBAD804), h = sqrtf(fx * fx + fz * fz), nr;
    if (h < 0.25f * 4096) fx = fz = 0, nr = 0;                   /* near top-down: no side towards the camera */
    else fx /= h, fz /= h, nr = -(fabsf(fx) * x0 + fabsf(fz) * z0) - 0.01f;   /* the game's nearest corner */
    MEM(short, 0xB53008) = (short)Z; MEM(short, 0xB5300A) = (short)X;          /* as the game's builder leaves them */
    for (dz = 0, step = 1, n = 1; dz != -Z; dz += step * n, step = -step, n++) {
        float lo = (float)-X, hi = (float)X;                      /* fx * dx + fz * dz >= near */
        if (fx > 1e-4f) lo = fmaxf(lo, ceilf((nr - fz * dz) / fx));
        else if (fx < -1e-4f) hi = fminf(hi, floorf((nr - fz * dz) / fx));
        else if (fz * dz < nr) continue;
        if (lo > hi) continue;
        ((void (__cdecl *)(int, int, int, int, int))ROW_FN)(cx + (int)lo, cx + (int)hi, cz + dz, cx + (int)lo, cz + dz);
    }
}

/* the decisions of a frame (wide_classify), applied to its batch, or to the in-between frame's (wide_apply) */
static int g_np, g_nv, g_nvp, g_hold;
static float g_l, g_r, g_cx, g_k;
static int wide_classify(const int *rect) {
    static int bufs;
    float l = (float)rect[0], r = (float)rect[2], t = (float)rect[1], bt = (float)rect[3], cx = (l + r) * 0.5f, k;
    int nv = (int)(MEM(u32, VTX_PTR) - VTX_BASE) / 32, vi = 0, nvp = 0, np = 0, i, j, m, menu_bg = 0, nw;
    u32 c = CMD_BASE, end = MEM(u32, CMD_PTR);
    Vtx *v = (Vtx *)VTX_BASE;
    k = r > l ? 4.0f / 3 * (bt - t) / (r - l) : 1;
    if (!bufs) {                                                /* bigger frame buffers from the next frame on */
        void *vb = VirtualAlloc(0, BIG_VTX * sizeof(Vtx), MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
        void *cb = VirtualAlloc(0, BIG_CMD * 8, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
        bufs = 1;
        if (vb && cb) { MEM(u32, BUF_VARS + 12) = (u32)(size_t)cb; MEM(u32, BUF_VARS + 8) = (u32)(size_t)vb; }
        MEM(u32, ROWS_VARS) = (u32)(size_t)wide_rows;           /* block rows from the next frame on */
        MEM(u32, ROWS_VARS + 12) = (u32)(size_t)wide_rect_rows;
    }
    if (bufs == 1 && VTX_BASE != GAME_VTX) {                   /* bigger polygon pools once the game's vertex buffer is free */
        void *p0 = low_alloc(BIG_POLY * 0x54), *p1 = low_alloc(BIG_POLY * 0x54);
        bufs = 2;     /* else: the game's vertex buffer (3120 polygons) and both old pools as one (4096) */
        MEM(u32, POOL_VARS) = p0 ? (u32)(size_t)p0 : GAME_VTX;
        MEM(u32, POOL_VARS + 4) = p1 ? (u32)(size_t)p1 : 0xB57400;
    }
    if (k > 0.999f || nv <= 0 || nv > 1 << 18 || end < CMD_BASE || end - CMD_BASE > 1 << 20 ||
        !grow((void **)&g_bak, &g_cap, nv, sizeof(Vtx)) || !grow((void **)&g_p, &g_cap_p, (end - CMD_BASE) / 8 + 1, sizeof(Prim)) ||
        !grow((void **)&g_sp, &g_sp_cap, (end - CMD_BASE) / 8 + 1, sizeof(Span)) ||
        !grow((void **)&g_win, &g_win_cap, (end - CMD_BASE) / 8 + 1, sizeof(int)) || !grow((void **)&g_kx, &g_cap_kx, nv, 1))
        return 0;
    { static int init;
      if (!init) {
          init = 1;
          g_log = CreateFileA("ws_crash.txt", FILE_APPEND_DATA, FILE_SHARE_READ, 0, OPEN_ALWAYS, 0, 0);
          AddVectoredExceptionHandler(1, crash_veh); atexit(crash_exit);
          crash_log("started");
      }
      InterlockedIncrement(&g_frames);
      /* testing aid: F7 toggles random encounters (off at start). The step countdown check (0x637A20: counts
         [0xBB65A0] down per step and flags a battle at 0) returns "no encounter"; scripted battles still happen. */
      { static int noenc = 1, k7; int k = GetAsyncKeyState(VK_F7) & 0x8000; u8 *f = (u8 *)(size_t)0x637A20; DWORD o;
        if (k && !k7) noenc ^= 1;
        k7 = k;
        if ((noenc ? f[0] == 0xA1 && f[1] == 0xE4 && f[2] == 0x57 : f[0] == 0x31 && f[1] == 0xC0 && f[2] == 0xC3) &&
            VirtualProtect(f, 3, PAGE_EXECUTE_READWRITE, &o)) {
            if (noenc) { f[0] = 0x31; f[1] = 0xC0; f[2] = 0xC3; } else { f[0] = 0xA1; f[1] = 0xE4; f[2] = 0x57; }
            VirtualProtect(f, 3, o, &o); FlushInstructionCache(GetCurrentProcess(), f, 3);
            crash_log(noenc ? "random encounters off (F7)" : "random encounters on (F7)");
        } }
      /* testing aids: F2 switches the widescreen exe's screen-bounds checks and depth clamp, F3 its map block window
         (radii and block rows), between widescreen and the game's own, to tell what each brings into view */
      /* F11 switches all of it (and this pass) at once: widescreen, or the game's own 4:3 picture */
      { static int k2, k3, k11; int k;
        k = GetAsyncKeyState(VK_F2) & 0x8000;
        if (k && !k2) { dbg_set_wide(!g_own2, g_own3, g_dbg_43);
            crash_log(g_own2 ? "screen-bounds checks and depth clamp: the game's own (F2)" : "screen-bounds checks and depth clamp: widescreen (F2)"); }
        k2 = k;
        k = GetAsyncKeyState(VK_F3) & 0x8000;
        if (k && !k3) { dbg_set_wide(g_own2, !g_own3, g_dbg_43);
            crash_log(g_own3 ? "map block window: the game's own (F3)" : "map block window: doubled (F3)"); }
        k3 = k;
        k = GetAsyncKeyState(VK_F11) & 0x8000;
        if (k && !k11) { int o = !g_dbg_43; dbg_set_wide(o, o, o); crash_log(o ? "all 4:3, the game's own (F11)" : "all widescreen (F11)"); }
        k11 = k; }
      /* testing aid: F6 opens the save screen on a map, as an inn's save point does (its script command at 0x522A08:
         request 7 = the save screen, program 8; 0x520290(4) starts the fade out, unless one is running), to save
         right before a cutscene. Only on a map (program 2) with no request or fade pending. */
      { static int k6; int k = GetAsyncKeyState(VK_F6) & 0x8000;
        if (k && !k6 && MEM(unsigned short, 0xBAB408) == 2 && !MEM(u8, 0xBAB428) && !MEM(unsigned short, 0xBAB480)) {
            MEM(u8, 0xB50A2C) = 0; MEM(u8, 0xBAB428) = 7;
            if (((char (__cdecl *)(int))0x520290)(4)) { MEM(u8, 0xBAB428) = 0; crash_log("save screen busy (F6)"); }
            else crash_log("save screen requested (F6)");
        }
        k6 = k; }
      { static int mv = 6000, mc = 1500; static char m[256]; int cb = (int)(MEM(u32, CMD_PTR) - CMD_BASE) / 8;
        if (nv > mv || cb > mc) {
            if (nv > mv) mv = nv;
            if (cb > mc) mc = cb;
            wsprintfA(m, "record: %d vertices, %d command slots (buffers at %08lX / %08lX: %s), %d map polygons (pools at %08lX / %08lX)",
                      nv, cb, VTX_BASE, CMD_BASE,
                      VTX_BASE == 0xA7C1D0 ? (nv > 8192 || cb > 2048 ? "the game's, OVERFLOW" : "the game's") : "bigger",
                      MEM(unsigned short, 0xB52FE4), MEM(u32, POOL_VARS), MEM(u32, POOL_VARS + 4));
            crash_log(m);
        } } }
    g_dbg_w = rect[2] - rect[0]; g_dbg_h = rect[3] - rect[1];   /* the screenshots' size */
    { int k = GetAsyncKeyState(VK_F8) & 0x8000, press = (k && !g_dk) || g_dbg_one; static int set, on, snap, ses, cnt; char p[64];
      if (k && !g_dk && (on ^= 1)) ses++, cnt = 0;      /* each F8 on..off: its own set ws_dumpSS_NNNN, the last 3000 frames */
      if (on) sprintf(p, "ws_dump%02d_%04d.txt", ses, cnt++ % 3000);
      else if (g_dbg_one || GetFileAttributesA("ws_dump.on") != INVALID_FILE_ATTRIBUTES) sprintf(p, "ws_dump%04d.txt", set++ % 10000);
      else p[0] = 0;
      if (p[0]) { g_dbg = fopen(p, "w");
        if (g_dbg) fprintf(g_dbg, "rect %d %d %d %d nv %d bad %d\n", rect[0], rect[1], rect[2], rect[3], nv, g_bad);
        if (g_dbg) fprintf(g_dbg, "fishing %d\nstate %d %d %d\n", fishing(),
          MEM(u8, PROG_ID), MEM(u8, 0xB5300D), MEM(u8, 0xB56667)); }
      if (press) { FILE *m; char b[160]; sprintf(p, "ws_mem%02d.bin", snap);
        if ((m = fopen(p, "wb"))) { fwrite((void *)0x6A8000, 1, 0x8BE000 - 0x6A8000, m);
          fwrite((void *)0x8D4000, 1, 0xC78000 - 0x8D4000, m); fclose(m); }
        g_dbg_shot = snap; g_dbg_w = rect[2] - rect[0]; g_dbg_h = rect[3] - rect[1];   /* saved at the next present */
        if (on) wsprintfA(b, "F8: dumps on, set ws_dump%02d_NNNN.txt; ws_mem%02d.bin, ws_shot%02d.bmp", ses, snap, snap);
        else if (g_dbg_one) wsprintfA(b, "F8: one frame at ws_dump%04d.txt, ws_mem%02d.bin, ws_shot%02d.bmp", (set - 1) % 10000, snap, snap);
        else wsprintfA(b, "F8: dumps off, set %02d: %d frames (%s); ws_mem%02d.bin, ws_shot%02d.bmp", ses, cnt,
                       cnt > 3000 ? "kept the last 3000, oldest is the one after the last written" : "all kept", snap, snap);
        crash_log(b); snap++; }
      g_dk = k; g_dbg_one = 0; }
    while (c < end && vi < nv) {                                /* collect the primitives and viewports */
        u32 w = MEM(u32, c);
        int n = (w >> 8) & 7, draws = w & 0x800 ? 2 : 1, d;
        if (w & 0x1000) {                                       /* viewport: x, y, w, h at +8 */
            u32 *vp = (u32 *)(size_t)(c + 8);
            if (g_dbg) fprintf(g_dbg, "VP %u %u %u %u\n", vp[0], vp[1], vp[2], vp[3]);
            if (nvp < MAX_VP && !(vp[0] <= l && vp[0] + vp[2] >= r)) { g_vp[nvp].r = vp; g_vp[nvp].x = vp[0]; g_vp[nvp++].w = vp[2]; }
            c += 0x18; vi += n; continue;
        }
        if (vi + n * draws > nv) { g_bad++; if (g_dbg) fprintf(g_dbg, "BAD vi %d n %d\n", vi, n); break; }                          /* inconsistent batch: leave the rest */
        for (d = 0; d < draws; d++, vi += n, c += 8) {           /* a second draw has its own entry and vertices */
            Prim *p = &g_p[np++];
            p->w = MEM(u32, c); p->tex = MEM(u32, c + 4); p->v0 = vi; p->n = n; p->flat = 1; p->pair = draws == 2; p->push = p->sh = 0;
            if (draws == 2 && (w >> 5 & 3) == 2) { p->w |= 2; p->pair = 0; }   /* option "blend": a subtractive effect's
                                                    two passes, judged like the single semi-transparent draw it was */
            p->x0 = p->y0 = 1e30f; p->x1 = p->y1 = -1e30f;
            for (i = vi; i < vi + n; i++) {
                if (v[i].x < p->x0) p->x0 = v[i].x; if (v[i].x > p->x1) p->x1 = v[i].x;
                if (v[i].y < p->y0) p->y0 = v[i].y; if (v[i].y > p->y1) p->y1 = v[i].y;
                if (v[i].rhw != 1.0f) p->flat = 0;
            }
            if (g_dbg) {
                fprintf(g_dbg, "P %08X tex %08X n %d rhw %g z %g x %.1f..%.1f y %.1f..%.1f col %08X uv %.3f,%.3f\n",
                        p->w, p->tex, n, v[vi].rhw, v[vi].z, p->x0, p->x1, p->y0, p->y1, v[vi].col, v[vi].u, v[vi].v);
                fprintf(g_dbg, "V"); for (i = vi; i < vi + n; i++) fprintf(g_dbg, " %.1f %.1f %08X", v[i].x, v[i].y, v[i].col); fprintf(g_dbg, "\n"); }
            p->keep = p->flat && ((p->x0 <= l + 0.5f && p->x1 >= r - (r - l) / 320 - 0.5f) ||   /* full width (to a
                                     PS1 pixel: the plains' haze over the far ground is 319 wide) */
                                  (p->w & 0x2000 && p->y0 <= t + 0.05f * (bt - t) && p->y1 >= bt - 0.05f * (bt - t)));
                                  /* 0x2000 at full height: the screen redrawn from a capture (the battle swirl, the
                                     forest's heat haze), which holds the widescreen picture (wide_page);
                                     small 0x2000 quads are sparkles and get squeezed like the rest */
            /* a picture on the sprite layer (rhw 0.1) covering the whole screen: the Camp menu's background */
            if (!p->flat && p->w & 4 && fabsf(v[vi].rhw - 0.1f) < 1e-6f && p->x0 <= l + 0.5f && p->x1 >= r - 0.5f &&
                p->y0 <= t + 0.5f && p->y1 >= bt - 0.5f) p->keep = 1, menu_bg = 1;
        }
    }
    /* the screen redrawn from a capture in strips across the whole width, not the whole height (the desert's heat
       shimmer over the sky, two strips shifted a little sideways): stretched like a full-height one */
    for (j = 0; j < np; j++) {
        Prim *p = &g_p[j];
        float x0 = 1e30f, x1 = -1e30f;
        if (p->keep || !p->flat || !(p->w & 0x2000) || p->x1 - p->x0 < 0.25f * (r - l)) continue;
        for (i = 0; i < np; i++)                                 /* its strips: same top and bottom */
            if (g_p[i].flat && g_p[i].w & 0x2000 && fabsf(g_p[i].y0 - p->y0) <= 0.5f && fabsf(g_p[i].y1 - p->y1) <= 0.5f) {
                x0 = fminf(x0, g_p[i].x0); x1 = fmaxf(x1, g_p[i].x1);
            }
        if (x0 <= l + 0.02f * (r - l) && x1 >= r - 0.02f * (r - l)) p->keep = 1;
    }
    /* a layer made for the 4:3 frame: a run of consecutive textured 2D tiles (one command word) covering the 4:3 width
       and starting or ending exactly at its edge (backdrops, summon skies, cloud layers whose art ends at the edges, a
       sky scrolled from the left edge such as Meteor Strike's), like a single full-width quad:
       keep = 1, stretched with the screen. Full-width quads in the run don't count (they are kept already): the title
       screen draws its logo and text in one run with its full-screen background, and they stay 4:3. No menu draws
       such a layer (checked on the title, Camp and Settings screens).
       Also a run whose tiles are all exactly one 4:3 width wide: a strip scrolled by copies placed side by side, which
       always covers the 4:3 screen but leaves gaps at the 16:9 edges when squeezed (the dark-sky summon's clouds). */
    for (i = 0; i < np; i = j > i ? j : i + 1) {
        float x0 = 1e30f, x1 = -1e30f;
        int tiles = 0, strips = 0;
        for (j = i; j < np && g_p[j].flat && g_p[j].w & 4 && g_p[j].w == g_p[i].w; j++) {
            if (g_p[j].keep) continue;
            x0 = fminf(x0, g_p[j].x0); x1 = fmaxf(x1, g_p[j].x1); tiles++;
            strips += fabsf(g_p[j].x1 - g_p[j].x0 - (r - l)) <= 0.5f;
        }
        if (tiles > 1 && ((fabsf(x0 - l) <= 0.5f && fabsf(x1 - r) <= 0.5f) || strips == tiles))
            for (m = i; m < j; m++) g_p[m].keep = 1;
    }
    /* a big picture in pieces: big opaque tiles (a quarter of the screen each way, on screen) in one row (same top and
       bottom) that join without gaps and cover the 4:3 width, wherever they are in the command list (other layers can
       be drawn between them: Kaiser Breath's Earth has a translucent copy after each half; MetaStrike's sky follows the
       ground's small pieces). Fitted (keep = 3): squeezed as far as it can be while still as wide as the screen, then
       moved just enough to cover it. A wide panorama (the plains) is simply squeezed; a picture made for the 4:3 view,
       scrolled or zoomed (Meteor Strike's and MetaStrike's skies, Kaiser Breath's Earth), is squeezed less and slid
       to the edge it would leave bare. Both amounts change smoothly while the picture pans or zooms, so it never jumps
       between squeezed and stretched. Other 2D in the same row inside the picture (the Earth's translucent copies)
       moves with it. An effect's mesh of small pieces that touches an edge (Gigaflare's shock wave) has no big
       tiles. */
    for (i = 0; i < np; i++) {
        Prim *p = &g_p[i];
        float bx0 = 1e30f, bx1 = -1e30f, sum = 0;
        float fk, fa, fb, fs;
        int n = 0;
        if (p->keep || !p->flat || !(p->w & 4) || p->w & 0x20 || !big_tile(p, v, l, r, t, bt)) continue;
        for (j = 0; j < np; j++) {
            Prim *q = &g_p[j];
            if (q->keep || !q->flat || !(q->w & 4) || q->w & 0x20 || !big_tile(q, v, l, r, t, bt) ||
                fabsf(q->y0 - p->y0) > 0.5f || fabsf(q->y1 - p->y1) > 0.5f) continue;
            bx0 = fminf(bx0, q->x0); bx1 = fmaxf(bx1, q->x1); sum += q->x1 - q->x0; n++;
        }
        if (n < 2 || sum < bx1 - bx0 - 1 || bx0 > l + 0.5f || bx1 < r - 0.5f) continue;
        fk = fmaxf(k, (r - l) / (bx1 - bx0));
        fa = cx + (bx0 - cx) * fk; fb = cx + (bx1 - cx) * fk;
        fs = fa > l ? l - fa : fb < r ? r - fb : 0;
        for (j = 0; j < np; j++) {
            Prim *q = &g_p[j];
            if (!q->keep && q->flat && q->w & 4 && fabsf(q->y0 - p->y0) <= 0.5f && fabsf(q->y1 - p->y1) <= 0.5f &&
                q->x0 >= bx0 - 0.5f && q->x1 <= bx1 + 0.5f) { q->keep = 3; q->fk = fk; q->fs = fs; }
        }
    }
    /* runs of consecutive textured 2D tiles (one command word) reaching past both 4:3 edges belong to the scene, even
       when each tile has its own texture (a summon's sky in two halves): squeezed but not cut (keep = 2). A run is
       taken apart into groups of tiles lying side by side (no gap over 5% of the width), each judged on its own: a
       battle's party boxes sliding in from both sides, with the screen between them, are menus, cut like others;
       the opening's far ground still counts when a tile of the sky beside it shares its command word. Except a floor
       drawn in 2D in perspective (the plains' far ground below the sky: a fan of trapezoids whose top edge, at the
       horizon, spans exactly the 4:3 width): squeezed, its top would leave the 16:9 corners bare, so it is stretched
       with the screen (keep = 1). */
    for (i = 0; i < np; i = j > i ? j : i + 1) {
        int q, o, ns, c0, c;
        for (j = i; j < np && g_p[j].flat && g_p[j].w & 4 && g_p[j].w == g_p[i].w; j++) {
            g_sp[j - i].x0 = g_p[j].x0; g_sp[j - i].x1 = g_p[j].x1; g_sp[j - i].i = j;
        }
        if ((ns = j - i) < 2) continue;
        qsort(g_sp, ns, sizeof *g_sp, span_cmp);
        for (c0 = 0; c0 < ns; c0 = c) {                         /* the groups, left to right */
            float e = g_sp[c0].x1;
            for (c = c0 + 1; c < ns && g_sp[c].x0 - e <= 0.05f * (r - l); c++) e = fmaxf(e, g_sp[c].x1);
            if (g_sp[c0].x0 >= l - 0.5f || e <= r + 0.5f) continue;
            for (m = c0; m < c; m++) {                           /* row by row (same top and bottom) */
                float tx0 = 1e30f, tx1 = -1e30f, y0 = g_p[g_sp[m].i].y0, y1 = g_p[g_sp[m].i].y1;
                if (g_p[g_sp[m].i].keep) continue;
                for (o = m; o < c; o++) {
                    const Prim *po = &g_p[g_sp[o].i];
                    if (!po->keep && fabsf(po->y0 - y0) <= 0.5f && fabsf(po->y1 - y1) <= 0.5f)
                        for (q = po->v0; q < po->v0 + po->n; q++)
                            if (fabsf(v[q].y - y0) <= 0.5f) { tx0 = fminf(tx0, v[q].x); tx1 = fmaxf(tx1, v[q].x); }
                }
                for (o = m; o < c; o++) {
                    Prim *po = &g_p[g_sp[o].i];
                    if (!po->keep && fabsf(po->y0 - y0) <= 0.5f && fabsf(po->y1 - y1) <= 0.5f)
                        po->keep = fabsf(tx0 - l) <= 0.5f && fabsf(tx1 - r) <= 0.5f ? 1 : 2;
                }
            }
        }
    }
    /* a fan of untextured 2D triangles round one point reaching past both 4:3 edges (a battle's darkening ring, sized
       for the 4:3 frame): stretched with the screen as one picture. As edge masks, its points past an edge would stay
       while those just inside moved in, and the dark rim would cut wedges into the picture. */
    for (i = 0; i < np; i = j > i ? j : i + 1) {
        float x0 = 1e30f, x1 = -1e30f;
        for (j = i; j < np && g_p[j].flat && !(g_p[j].w & 4) && g_p[j].w == g_p[i].w && g_p[j].n == 3 &&
             v[g_p[j].v0].x == v[g_p[i].v0].x && v[g_p[j].v0].y == v[g_p[i].v0].y; j++) {
            x0 = fminf(x0, g_p[j].x0); x1 = fmaxf(x1, g_p[j].x1);
        }
        if (j - i >= 8 && x0 < l - 0.5f && x1 > r + 0.5f)
            for (m = i; m < j; m++) g_p[m].keep = 1;
    }
    /* likewise all 2D primitives of a texture that together reach past both 4:3 edges (sky panoramas, spell
       effects and their backdrops): squeezed but not cut (keep = 2), when they lie side by side across that span (no
       gap over 5% of the width). Menus sliding off reach past one edge only; a menu parked off screen on both sides
       (the Manillo shop's boxes, a battle's party boxes) shares its window textures across the span, in separate
       boxes with wide gaps between them. */
    memset(g_tex, 0, sizeof g_tex);
    for (j = 0; j < np; j++) if (g_p[j].flat && g_p[j].w & 4) {
        TexSpan *s = tex_span(g_p[j].tex);
        if (s) { s->x0 = fminf(s->x0, g_p[j].x0); s->x1 = fmaxf(s->x1, g_p[j].x1); s->n++;
                 s->edge += fabsf(g_p[j].x0 - l) <= 0.5f || fabsf(g_p[j].x1 - r) <= 0.5f; }
    }
    for (j = 0; j < np; j++) if (g_p[j].flat && g_p[j].w & 4 && !g_p[j].keep) {
        TexSpan *s = tex_span(g_p[j].tex);
        if (s && s->x0 < l - 0.5f && s->x1 > r + 0.5f) {
            if (s->gap < 0) {                                    /* once per texture: its pieces' widest gap */
                int ns = 0;
                for (i = 0; i < np; i++)
                    if (g_p[i].flat && g_p[i].w & 4 && g_p[i].tex == g_p[j].tex) { g_sp[ns].x0 = g_p[i].x0; g_sp[ns++].x1 = g_p[i].x1; }
                s->gap = max_gap(g_sp, ns);
            }
            if (s->gap <= 0.05f * (r - l)) g_p[j].keep = 2;
        }
    }
    /* a single large picture drawn to an edge of the 4:3 frame (a summon's first cloud, before the rest of its layer
       is on screen): stretched too, when every piece of its texture touches an edge (a picture drifting across the
       edge, such as Flood Tide's light, ends on it for a few frames while its other copy does not). UI windows are
       drawn as two-pass pairs (the world map's corner frames touch the edges the same way) and are left alone. */
    for (j = 0; j < np; j++) {
        Prim *p = &g_p[j];
        TexSpan *s;
        if (!p->keep && p->flat && p->w & 4 && !p->pair && (fabsf(p->x0 - l) <= 0.5f || fabsf(p->x1 - r) <= 0.5f) &&
            p->x1 - p->x0 >= 0.25f * (r - l) && p->y1 - p->y0 >= 0.1f * (bt - t) &&
            (s = tex_span(p->tex)) && s->edge == s->n) p->keep = 1;
        /* single-pass semi-transparent pictures are effects (Blizzard's snow puffs drifting past one edge; the
           opening's sand dust, half see-through like a pair's second pass, 0x2): squeezed but not cut. Menu windows and their text
           are drawn opaque or as pairs. */
        else if (!p->keep && p->flat && p->w & 4 && p->w & 0x22 && !p->pair) p->keep = 2;
    }
    /* a sky drawn as a ring: four equal 2D tiles side by side in one row (within 1%: rounding makes one 1539 wide
       next to 1536; not Mudflow's slanted mesh), wider than two screens (the opening's: 256 PS1 pixels each, laid
       out from the tile under the left edge to far past the right one). The panorama is three tiles: the fourth
       only fills the rest and shows anything (another sky's tile, or black later in the same shot). The 4:3 frame
       is always covered, the 16:9 sides not: when the left end would show, the third tile (off screen, the left
       neighbour of the first) moves to the front. All its tiles are the sky: squeezed, not cut. */
    for (j = 0; j < np; j++) {
        const Prim *a = &g_p[j];
        float w = a->x1 - a->x0, xl = cx - (cx - l) / k, xr = cx + (r - cx) / k, d;
        int ns = 0, q, o;
        if (!a->flat || !(a->w & 4) || a->keep == 1 || a->keep == 3 || w < 0.5f * (r - l) || a->n != 4 ||
            fabsf(v[a->v0].z - UI_Z) > 1e-6f || a->x0 > l || a->x1 < l || !upright(v + a->v0, 4)) continue;
                                                                /* an upright tile across the left 4:3 edge */
        for (o = 0; o < np; o++) {                               /* its row: same top, bottom and width */
            const Prim *b = &g_p[o];
            if (b->flat && b->w & 4 && b->keep != 1 && b->keep != 3 && b->n == 4 && upright(v + b->v0, 4) && fabsf(b->y0 - a->y0) <= 0.5f &&
                fabsf(b->y1 - a->y1) <= 0.5f && fabsf(b->x1 - b->x0 - w) <= 0.01f * w) { g_sp[ns].x0 = b->x0; g_sp[ns].x1 = b->x1; g_sp[ns++].i = o; }
        }
        if (ns != 4) continue;
        qsort(g_sp, ns, sizeof *g_sp, span_cmp);
        for (q = 1; q < ns && fabsf(g_sp[q].x0 - g_sp[q - 1].x1) <= 0.01f * w; q++) ;
        if (q < ns || g_sp[ns - 1].x1 - g_sp[0].x0 < 2 * (r - l)) continue;   /* side by side, wider than two screens */
        d = g_sp[0].x0 - g_sp[3].x0;                             /* three tiles back */
        if (g_sp[0].x0 > xl + 0.5f && g_sp[2].x0 >= xr) {
            Prim *b = &g_p[g_sp[2].i];
            b->sh = d; b->x0 += d; b->x1 += d;               /* (moved when applied) */
        }
        for (q = 0; q < ns; q++) g_p[g_sp[q].i].keep = 2;
        break;                                                   /* one sky per frame */
    }
    if ((m = hud_mode(menu_bg)) != 0) hud_push(g_p, np, v, l, r, t, bt, cx, k, m);
    /* menu windows cut at the 4:3 edge (solid two-pass frames, tiles flagged 0x4000; not HUD panels at the screen
       edges, nor see-through two-pass puffs of mist, the waterfall's):
       what lies on them while they slide past it goes too, whatever it is (a shop's item icons, see-through or on
       the sprite layer, its separator lines, the boxes' gradients and black shadows, which as untextured pieces
       would otherwise keep their corners past the edge). Only upright ones (not the world map's slanted vignette
       over its panels), not over half the screen wide (fades, wipes). */
    for (j = nw = 0; j < np; j++)
        if (g_p[j].flat && g_p[j].w & 4 && !g_p[j].keep && !g_p[j].push && (g_p[j].pair || g_p[j].w & 0x4000) &&
            !(g_p[j].w & 0x2020) && fabsf(v[g_p[j].v0].z - UI_Z) < 1e-6f) g_win[nw++] = j;
    for (j = 0; j < np; j++) {                                   /* what happens to each primitive */
        Prim *p = &g_p[j];
        int untex = !(p->w & 4), onw = 0;
        p->onw = p->clipui = 0;
        for (i = p->v0; i < p->v0 + p->n; i++) g_kx[i] = 0;
        if (p->keep == 1) continue;
        if (nw && p->push == 0 && (p->x0 < l - 0.5f || p->x1 > r + 0.5f) && p->x1 - p->x0 <= 0.5f * (r - l) &&
            fabsf(v[p->v0].z - UI_Z) < 1e-6f && (p->flat || fabsf(v[p->v0].rhw - 0.1f) < 1e-6f) && upright(v + p->v0, p->n)) {
            float mx = (p->x0 + p->x1) * 0.5f, my = (p->y0 + p->y1) * 0.5f;
            for (i = 0; i < nw && !onw; i++)
                onw = mx >= g_p[g_win[i]].x0 && mx <= g_p[g_win[i]].x1 && my >= g_p[g_win[i]].y0 && my <= g_p[g_win[i]].y1;
            if (onw) { p->onw = 1; continue; }                   /* squeezed and cut */
        }
        if (p->keep == 3) continue;
        if (p->x1 - p->x0 < 0.02f * (r - l) && p->y1 - p->y0 < 0.02f * (r - l))  /* a speck is never a mask (the */
            untex = 0;                                  /* Wind Shrine's dust across the edge: whole, not a line) */
        if (p->flat && untex && p->w & 0x20)    /* see-through: a mask only when wide with a corner on the edge (a */
            for (i = p->v0, untex = 0; i < p->v0 + p->n; i++)  /* fade; a beam's or a glow's corner lands there too) */
                untex |= p->x1 - p->x0 >= 0.25f * (r - l) && (fabsf(v[i].x - l) <= 0.5f || fabsf(v[i].x - r) <= 0.5f);
        for (i = p->v0; i < p->v0 + p->n; i++) g_kx[i] = p->flat && untex && (v[i].x <= l + 0.5f || v[i].x >= r - 0.5f);
        untex = !(p->w & 4);
        if (p->push != 0) continue;                             /* HUD at the screen edges: cut there instead */
        p->clipui = p->flat && !untex && !p->keep && fabsf(v[p->v0].z - UI_Z) < 1e-6f && upright(v + p->v0, p->n);
                                                                /* (a slanted face is the scene: the Tomb's ghost
                                                                   blocks, drawn in 2D) */
    }
    g_np = np; g_nv = nv; g_nvp = nvp; g_l = l; g_r = r; g_cx = cx; g_k = k;
    return 1;
}

/* The frame flush draws the batch twice: first (0x40ABC2) into a copy of the PS1 frame buffer's page being drawn
   (320 x 240, PS1 coordinates: the screen's divided by [0xA73FF8] and [0xA73FF4]), which effects read back as a
   texture the next frame (the heat haze of Fou-Lu's forest and of the desert lays the last frame over this one; the
   battle swirl turns it; the crater dragon's see-through body shows what lies behind it), then onto the screen. The
   first pass gets none of the widescreen changes, so the copy is drawn again here from the finished screen batch,
   scaled down: it then holds the screen's picture (the 3D at the sides, the HUD where it moved), and a copy laid
   over the whole screen lines up with it (stretched, keep 1). A piece reading the copy where the squeezed scene lies
   (keep 0 or 2: the dragon's body) reads it squeezed toward the centre too (the copy's 320 pixels are u 0 to 0.625). */
#define PAGE_REDO   1          /* (0 in ws_replay.py, which has no game to draw into) */
#define FLUSH_FLAGS 0x96DA78   /* bit 3 set: no first pass this frame */
#define PAGE_NO     0xABC1D0
#define PAGE_SURF   0x96DFE0   /* + page * 0x3000: the page's surface, also the texture handle effects read it by */
#define PAGE_RECT   0x8D40E0
#define PAGE_U      0.3125f    /* the copy's centre: 160 of its 512 texels */
static Vtx *g_pg; static int g_pg_cap;
static void wide_page(Vtx *v) {
    void *s = MEM(void *, PAGE_SURF + MEM(u32, PAGE_NO) * 0x3000);
    float sx = MEM(float, 0xA73FF8) * (MEM(u32, 0xA7C164) == 0x100 ? MEM(float, 0x8BE518) : 1), sy = MEM(float, 0xA73FF4);
    int i;
    if (!s || !(sx > 0) || !(sy > 0) || !grow((void **)&g_pg, &g_pg_cap, g_nv, sizeof(Vtx))) return;
    memcpy(g_pg, v, (size_t)g_nv * sizeof(Vtx));
    for (i = 0; i < g_nv; i++) { v[i].x /= sx; v[i].y /= sy; }
    if (MEM(u8, 0xBBFB18)) ((void (__cdecl *)(void *, int))0x4096A0)(s, 0);   /* the first pass's clear */
    ((void (__cdecl *)(void *, int *, int))EXEC)(s, (int *)PAGE_RECT, 0);
    memcpy(v, g_pg, (size_t)g_nv * sizeof(Vtx));
}

static void wide_apply(Vtx *v) {
    float l = g_l, r = g_r, cx = g_cx, k = g_k;
    int i, j;
#if PAGE_REDO
    u32 pg0 = MEM(u32, PAGE_SURF), pg1 = MEM(u32, PAGE_SURF + 0x3000);
#endif
    for (i = 0; i < g_nvp; i++) { u32 *vp = g_vp[i].r; vp[0] = (u32)(cx + (vp[0] - cx) * k + 0.5f); vp[2] = (u32)(vp[2] * k + 0.5f); }
    for (j = 0; j < g_np; j++) {
        const Prim *p = &g_p[j];
#if PAGE_REDO
        if ((p->keep == 0 || p->keep == 2) && !p->push && (p->tex == pg0 || p->tex == pg1))
            for (i = p->v0; i < p->v0 + p->n; i++) v[i].u = PAGE_U + (v[i].u - PAGE_U) * k;
#endif
        if (p->sh != 0) for (i = p->v0; i < p->v0 + p->n; i++) v[i].x += p->sh;
        if (p->keep == 1) continue;
        if (p->onw) {
            for (i = p->v0; i < p->v0 + p->n; i++) v[i].x = cx + (v[i].x - cx) * k;
            clip(v + p->v0, p->n, cx - (cx - l) * k, cx + (r - cx) * k);
            continue;
        }
        if (p->keep == 3) { for (i = p->v0; i < p->v0 + p->n; i++) v[i].x = cx + (v[i].x - cx) * p->fk + p->fs; continue; }
        for (i = p->v0; i < p->v0 + p->n; i++) if (!g_kx[i]) v[i].x = cx + (v[i].x - cx) * k;
        if (p->push != 0) {
            for (i = p->v0; i < p->v0 + p->n; i++) v[i].x += p->push;
            if (p->flat && p->w & 4) clip(v + p->v0, p->n, l, r);
            continue;
        }
        if (p->clipui) clip(v + p->v0, p->n, cx - (cx - l) * k, cx + (r - cx) * k);
    }
}

/* 60 fps: judge the batch now (the real frame), and replay the next two (the in-between frame, then this one) by it */
void wide_hold(int *rect) { g_hold = wide_classify(rect) ? 2 : 0; }

void wide_exec(void *surf, int *rect, int flag) {
    Vtx *v = (Vtx *)VTX_BASE;
    int i;
    if (g_hold > 0) g_hold--;
    else if (!wide_classify(rect)) { exec(surf, rect, flag); return; }
    if ((int)(MEM(u32, VTX_PTR) - VTX_BASE) / 32 != g_nv) { g_hold = 0; exec(surf, rect, flag); return; }   /* (not its batch) */
    memcpy(g_bak, v, (size_t)g_nv * sizeof(Vtx));
    if (g_dbg_43) { int nv = g_nv, j; float l = g_l, r = g_r, t = (float)rect[1], bt = (float)rect[3], cx = g_cx, k = g_k;
    if (g_dbg_43) {                                    /* the game's own 4:3: everything squeezed, nothing else */
        u32 ce = MEM(u32, CMD_PTR), ve = MEM(u32, VTX_PTR); int bars = VTX_BASE != GAME_VTX && nv + 8 < BIG_VTX &&
            (ce - CMD_BASE) / 8 + 2 < BIG_CMD;          /* (black side bars over what reaches past the edges, last) */
        if (g_dbg) { fclose(g_dbg); g_dbg = 0; }
        for (i = 0; i < nv; i++) v[i].x = cx + (v[i].x - cx) * k;
        if (bars) for (j = 0; j < 2; j++) {           /* untextured opaque quads (0x480, a strip of 4) */
            float x0 = j ? cx + (r - cx) * k : l, x1 = j ? r : cx - (cx - l) * k;
            Vtx *q = v + nv + 4 * j;
            MEM(u32, ce + 8 * j) = 0x480; MEM(u32, ce + 8 * j + 4) = 0;
            for (i = 0; i < 4; i++) { memset(&q[i], 0, sizeof *q); q[i].x = i & 1 ? x1 : x0; q[i].y = i & 2 ? bt : t;
                                       q[i].rhw = 1; q[i].col = 0xFF000000; }
        }
        if (bars) { MEM(u32, CMD_PTR) = ce + 16; MEM(u32, VTX_PTR) = ve + 8 * sizeof(Vtx); }
        exec(surf, rect, flag);
        if (bars) { MEM(u32, CMD_PTR) = ce; MEM(u32, VTX_PTR) = ve; }
        memcpy(v, g_bak, (size_t)nv * sizeof(Vtx)); return;
    } }
    wide_apply(v);
#if PAGE_REDO
    if (!(MEM(u8, FLUSH_FLAGS) & 8)) wide_page(v);              /* (the in-between frame too: its own picture) */
#endif
    if (g_dbg) { fclose(g_dbg); g_dbg = 0; }
    exec(surf, rect, flag);
    memcpy(v, g_bak, (size_t)g_nv * sizeof(Vtx));
    for (i = 0; i < g_nvp; i++) { g_vp[i].r[0] = g_vp[i].x; g_vp[i].r[2] = g_vp[i].w; }
}

/* Movies (0x40DDF0) are drawn outside the frame batch, by their own DrawPrimitive from one or two quads at 0x8D4198,
 * placed with the video's pixel size taken as PS1 pixels (320 x 240 fills the screen; a larger video runs off it).
 * The exe calls this instead of that routine's BeginScene: the quads are fitted to the largest centred rectangle with
 * the video's own aspect (a 4:3 movie is pillarboxed at 16:9, a 16:9 one fills the screen, at any resolution), and
 * the screen is cleared so the bars are black. The fit maps the quads onto themselves once done, so the routine
 * setting them up only on a movie's first frame is fine. */
#define MOVIE_VTX  0x8D4198
#define MOVIE_W    0xA798C8    /* the video's size in pixels */
#define MOVIE_H    0xA798CC
#define MOVIE_TEX2 0xA798DC    /* second texture: set when the video is split into two quads */
#define DEVICE     0xABC200    /* IDirect3DDevice7* */
#define RENDER_W   0x8D40D8
#define RENDER_H   0x8D40DC

__declspec(dllexport) void __cdecl bof4_movie(void) {
    Vtx *v = (Vtx *)MOVIE_VTX;
    void **dev = MEM(void **, DEVICE), **vt = *(void ***)dev;
    int n = MEM(u32, MOVIE_TEX2) ? 8 : 4, i;
    float W = (float)MEM(int, RENDER_W), H = (float)MEM(int, RENDER_H);
    float vw = (float)MEM(int, MOVIE_W), vh = (float)MEM(int, MOVIE_H);
    float x0 = 1e30f, x1 = -1e30f, y0 = 1e30f, y1 = -1e30f, tw, th;
    for (i = 0; i < n; i++) {
        x0 = fminf(x0, v[i].x); x1 = fmaxf(x1, v[i].x); y0 = fminf(y0, v[i].y); y1 = fmaxf(y1, v[i].y);
    }
    if (vw > 0 && vh > 0 && W > 0 && H > 0 && x1 > x0 && y1 > y0) {
        tw = H * vw / vh; th = H;
        if (tw > W) { tw = W; th = W * vh / vw; }
        for (i = 0; i < n; i++) {
            v[i].x = (W - tw) / 2 + (v[i].x - x0) * tw / (x1 - x0);
            v[i].y = (H - th) / 2 + (v[i].y - y0) * th / (y1 - y0);
        }
    }
    ((long (__stdcall *)(void *))vt[5])(dev);                                     /* BeginScene */
    ((long (__stdcall *)(void *, u32, void *, u32, u32, float, u32))vt[10])(dev, 0, NULL, 1, 0, 1.0f, 0);   /* Clear */
}
