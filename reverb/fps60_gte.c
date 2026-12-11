/* Provenance of the batch's vertices (60 fps method 2, phase 0: recording and coverage). Included by fps60.c.
 *
 * The PC port emulates the PS1 GTE with plain functions on globals (R 0xAE9948, TR 0xAE995C, H 0xAE9C30,
 * OFX 0xAE9C40, OFY 0xAE9C3C, float SXY FIFO 0xAE9978..8C, V0/V1/V2 0xAE9910/08/18). Every projected vertex goes
 * through one of five entry points; each is hooked here (the DLL patches a jump over its first instructions, after
 * checking they are the clean exe's) and records: the caller, the source vertex (pointer and value), the GTE state
 * (deduplicated per frame), the projected point as a float (PS1 pixels) and where the result was stored.
 *  - 0x411930 RTPS(v, sxy, ...), 0x411B90 RTPT(v0..v2, sxy0..sxy2, ...), 0x411D40 RTP4(v0..v3, sxy0..sxy3, ...):
 *    store int16 sxy straight into their arguments (packet fields, or temporaries). RTPS also pushes the FIFO.
 *  - 0x4127A0 (RTPS on V0, pushes the FIFO) and 0x412870 (RTPT on V0..V2, FIFO slots 0..2): results stay in the
 *    float FIFO until a store: 0x412A40 / 0x412A70 (slot 2, int16 / float), 0x412A90 / 0x412B00 (slots 0..2 to three
 *    pointers, int16 / float), 0x412B40 (int16, consecutive), 0x412BA0 and 0x412C10 (int16 into a 3-vertex packet at
 *    +8/+0x10/+0x18). 0x412520 / 0x412550 load the FIFO from int16 (NCLIP input): those slots hold no projection.
 *    0x4125D0 / 0x4125F0 / 0x412630 load V0..V2 from pointers: the source pointers of the register-mode records.
 * DrawOTag's dispatch (0x4029FC) records each packet drawn and the batch position its vertices start at.
 * The float of RTPT/RTP4 never leaves their stack; it is recomputed here with the GTE's own maths (gte_project),
 * and checked against the int16 they stored (mismatches are counted).
 *
 * Linking a batch vertex (prov_link): the packet it was drawn from (ranges by batch position), then
 *  1. ADDR: a record stored into that packet ([packet, packet + 4 + 4 * len)) with the vertex's value;
 *  2. VALUE: a record whose float (extended packets keep floats) or truncated int16 equals the vertex's position,
 *     unique, or all candidates the same vertex (same source value and GTE state);
 *  3. AMBIG: several different records fit; NONE: nothing fits (2D, particles built without the GTE, clipped
 *     polygons). Records come from this screen pass's interval and the one before (the OT drawn may be a frame old),
 *     the one before only when none of this interval's fits; the generation that linked is counted. */

#define GTE_R    0xAE9948      /* short R[9], pad; TR at 0xAE995C */
#define GTE_TR   0xAE995C
#define GTE_ZNR  0xAE9940      /* below this view Z the projection uses the near plane's scale */
#define GTE_V0   0xAE9910
#define GTE_V1   0xAE9908
#define GTE_V2   0xAE9918
#define GTE_FIFO 0xAE9978      /* float SXY0, SXY1, SXY2 (x, y each) */
#define PRV_MAGIC 0x32565250   /* "PRV2" (packets with their anchors); "PRV1" dumps are still read */
#define PRV_MAGIC1 0x31565250

typedef struct { short R[9], pad; int T[3], H, ofx, ofy, znear; } GMat;
typedef struct {
    u32 ret, src, dst[2];      /* caller's return address; source vertex pointer (0 unknown); stores (0 none) */
    short v[3]; u8 entry, flt; /* entry point (E_*); flt: fx/fy read back from the game (1) or recomputed (0) */
    u8 bad, pad[3];            /* recomputed float disagrees with the int16 the game stored */
    int mat;                   /* index into the generation's GMat table */
    float fx, fy;              /* projected point, PS1 pixels */
} GRec;
typedef struct { u32 pkt, vtx, lc; float ax, ay; } GPkt;   /* packet address, batch pointer before it, len << 8 | code;
                                                              a sprite packet's anchor (0 for the rest) */
typedef struct { GRec *r; GMat *m; int nr, nm, cap_r, cap_m; } Gen;
enum { E_RTPS = 1, E_RTPT, E_RTP4, E_RTPS_R, E_RTPT_R };
enum { L_NONE, L_ADDR, L_VALUE, L_AMBIG };
enum { C_3D, C_SPRITE, C_FLAT, C_N };        /* vertex class: extended packet with depth, sprite (z 0.01), plain 2D */
typedef struct {
    long n[C_N][4];            /* vertices by class and link kind */
    long nopkt, gen_old, recs, bad, frames;
    long obj, obj_matched, obj_far, mid_frames, mid_prims, mid_v, mid_left, mid_anch, mid_spr;   /* method 2's in-between frames */
    double hook_ms, link_ms;
} PStats;

/* the GTE's projection (0x410E60 rotate, + TR, 0x411A70 project); x87 rounding aside, what the game computes */
static void gte_project(const GMat *m, const short *v, float *fx, float *fy) {
    int mac[3], i;
    for (i = 0; i < 3; i++) mac[i] = ((m->R[i * 3] * v[0] + m->R[i * 3 + 1] * v[1] + m->R[i * 3 + 2] * v[2]) >> 12) + m->T[i];
    if (mac[2] >= m->znear) {
        *fx = (float)((double)(int)(m->H * mac[0]) / mac[2] + m->ofx);
        *fy = (float)((double)(int)(m->H * mac[1]) / mac[2] + m->ofy);
    } else if (mac[2] > 0) {
        *fx = (float)((double)m->H * mac[0] / m->znear + m->ofx);
        *fy = (float)((double)m->H * mac[1] / m->znear + m->ofy);
    } else { *fx = (float)(2 * mac[0] + m->ofx); *fy = (float)(2 * mac[1] + m->ofy); }
}

/* ---------------------------------------------------------------- linking (in the game and in fps60_test) */
typedef struct { u32 x; int g, i; } VIdx;   /* records by floor(x) + 0x8000 (value lookups) or by store address */
static VIdx *g_vi, *g_di; static int g_cap_vi, g_cap_di;
static int cmp_vi(const void *a, const void *b) { u32 x = ((const VIdx *)a)->x, y = ((const VIdx *)b)->x; return (x > y) - (x < y); }
static int lower(const VIdx *t, int n, u32 x) {      /* first entry >= x */
    int lo = 0, hi = n, mid;
    while (lo < hi) { mid = (lo + hi) / 2; if (t[mid].x < x) lo = mid + 1; else hi = mid; }
    return lo;
}
static int same_rec(const Gen *ga, const GRec *a, const Gen *gb, const GRec *b) {
    return !memcmp(a->v, b->v, sizeof a->v) && !memcmp(&ga->m[a->mat], &gb->m[b->mat], sizeof(GMat));
}
/* does record r produce the vertex at (x, y) PS1 pixels: as a float (extended packet) or as truncated int16 */
static int rec_fits(const GRec *r, float x, float y) {
    if (fabsf(r->fx - x) < 0.01f && fabsf(r->fy - y) < 0.01f) return 1;
    return fabsf((float)(int)r->fx - x) < 0.01f && fabsf((float)(int)r->fy - y) < 0.01f;
}
static int vclass(const Vtx *v) { return v->rhw == 1.0f ? C_FLAT : v->z == FLAT_Z ? C_SPRITE : C_3D; }

/* The sprites: characters and their shadows are packets 0x96 / 0x9C around one float anchor (the actor's feet, projected by
   0x6641E0 and stored in the actor; the packet copies it): g_aref[i] = this interval's record that made the anchor of the
   packet batch vertex i belongs to, or -1 (valid when g_aref_n = nv of the batch it was made for). */
#define CODE_SPRITE_SHADOW 0x96
#define CODE_SPRITE_BODY   0x9C
#define IS_ACTOR_CALL(r) ((r) >= 0x664100u && (r) < 0x664300u)   /* 0x6641E0's call sites */
static int *g_aref, g_cap_aref, g_aref_n, *g_parec, g_cap_parec;

/* kind[i] / rec[i] (generation << 24 | record) for each of the nv batch vertices; g[0] = this interval, g[1] = before */
static void prov_link(const Gen *g, const GPkt *pk, int npk, const Vtx *v, int nv, u32 vbase, float sx, float sy,
                      u8 *kind, int *rec, PStats *st) {
    int i, j, k, n = 0, nd = 0, p = -1;
    for (k = 0; k < 2; k++) n += g[k].nr;
    if (!grow((void **)&g_vi, &g_cap_vi, n + 1, sizeof(VIdx)) || !grow((void **)&g_di, &g_cap_di, 2 * n + 1, sizeof(VIdx))) return;
    for (n = 0, k = 0; k < 2; k++) for (i = 0; i < g[k].nr; i++) {
        const GRec *r = &g[k].r[i];
        g_vi[n].x = (u32)((int)floorf(r->fx) + 0x8000); g_vi[n].g = k; g_vi[n++].i = i;
        for (j = 0; j < 2; j++) if (r->dst[j]) { g_di[nd].x = r->dst[j]; g_di[nd].g = k; g_di[nd++].i = i; }
    }
    qsort(g_vi, n, sizeof(VIdx), cmp_vi); qsort(g_di, nd, sizeof(VIdx), cmp_vi);
    g_aref_n = 0;
    if (grow((void **)&g_aref, &g_cap_aref, nv + 1, sizeof(int)) && grow((void **)&g_parec, &g_cap_parec, npk + 1, sizeof(int))) {
        for (k = 0; k < npk; k++) {                                    /* each sprite packet's anchor record */
            u32 code = pk[k].lc & 0xFF; int lo;
            g_parec[k] = -1;
            if ((code != CODE_SPRITE_SHADOW && code != CODE_SPRITE_BODY) || (pk[k].ax == 0 && pk[k].ay == 0)) continue;
            for (lo = lower(g_vi, n, (u32)((int)floorf(pk[k].ax) + 0x8000)); lo < n && g_vi[lo].x == (u32)((int)floorf(pk[k].ax) + 0x8000); lo++) {
                const GRec *r = &g[0].r[g_vi[lo].i];
                if (g_vi[lo].g == 0 && IS_ACTOR_CALL(r->ret) && r->dst[0] && r->fx == pk[k].ax && r->fy == pk[k].ay) { g_parec[k] = g_vi[lo].i; break; }
            }
        }
        g_aref_n = nv;
    }
    for (i = 0; i < nv; i++) {
        float x = v[i].x / sx, y = v[i].y / sy;
        int c = vclass(&v[i]), best = -1, bg = 0, cnt = 0, alike = 1, lo;
        kind[i] = L_NONE; rec[i] = -1;
        while (p + 1 < npk && (int)(pk[p + 1].vtx - vbase) / 32 <= i) p++;
        if (g_aref_n) g_aref[i] = p >= 0 ? g_parec[p] : -1;
        if (p >= 0) {                                                  /* 1: stored into the packet it was drawn from */
            u32 a0 = pk[p].pkt, a1 = a0 + 4 + 4 * (pk[p].lc >> 8);
            for (lo = lower(g_di, nd, a0); lo < nd && g_di[lo].x < a1; lo++) {
                const GRec *r = &g[g_di[lo].g].r[g_di[lo].i];
                if (rec_fits(r, x, y) && (best < 0 || g_di[lo].g < bg || (g_di[lo].g == bg && g_di[lo].i > best))) { best = g_di[lo].i; bg = g_di[lo].g; }
            }
            if (best >= 0) { kind[i] = L_ADDR; rec[i] = bg << 24 | best; st->n[c][L_ADDR]++; if (bg) st->gen_old++; continue; }
        } else st->nopkt++;
        for (k = 0; k < 2 && !cnt; k++)    /* 2: by value; this interval's records first (an object the camera follows
                                              sits on the same pixels in the previous one, under other GTE states) */
            for (lo = lower(g_vi, n, (u32)((int)floorf(x) - 1 + 0x8000)); lo < n && g_vi[lo].x <= (u32)((int)floorf(x) + 1 + 0x8000); lo++) {
                const GRec *r = &g[k].r[g_vi[lo].i];
                if (g_vi[lo].g != k || !rec_fits(r, x, y)) continue;
                if (cnt++ && !same_rec(&g[k], &g[k].r[best], &g[k], r)) alike = 0;
                if (best < 0) { best = g_vi[lo].i; bg = k; }
            }
        if (!cnt) { st->n[c][L_NONE]++; continue; }
        kind[i] = (u8)(alike ? L_VALUE : L_AMBIG); rec[i] = bg << 24 | best; st->n[c][kind[i]]++;
        if (bg && alike) st->gen_old++;
    }
}

static void pstats_print(FILE *o, const PStats *s, const char *pre) {
    static const char *cn[C_N] = {"3D", "sprite", "flat"};
    int c;
    fprintf(o, "%sprov: %ld frames, %.0f records/frame, recomputed!=game %ld, hooks %.2f ms/frame, link (+ method 2) %.2f ms/frame, "
               "no packet %ld, linked to the older interval %ld\n", pre, s->frames, s->frames ? (double)s->recs / s->frames : 0,
            s->bad, s->frames ? s->hook_ms / s->frames : 0, s->frames ? s->link_ms / s->frames : 0, s->nopkt, s->gen_old);
    for (c = 0; c < C_N; c++) {
        long t = s->n[c][0] + s->n[c][1] + s->n[c][2] + s->n[c][3];
        if (!t) continue;
        fprintf(o, "%s  %-6s %8ld vertices: addr %5.1f%%  value %5.1f%%  ambiguous %5.1f%%  none %5.1f%%\n", pre, cn[c], t,
                100.0 * s->n[c][L_ADDR] / t, 100.0 * s->n[c][L_VALUE] / t, 100.0 * s->n[c][L_AMBIG] / t, 100.0 * s->n[c][L_NONE] / t);
    }
    if (s->mid_frames)
        fprintf(o, "%s  method 2: %ld in-between frames, objects %.1f/frame (matched %.1f, moved too far %.1f), primitives "
                   "moved by their object %.0f/frame (%.0f vertices), left to method 1 %.0f/frame, 2D moved by an anchor %.0f/frame, sprites by their actor %.0f/frame\n", pre, s->mid_frames,
                (double)s->obj / s->mid_frames, (double)s->obj_matched / s->mid_frames, (double)s->obj_far / s->mid_frames,
                (double)s->mid_prims / s->mid_frames, (double)s->mid_v / s->mid_frames, (double)s->mid_left / s->mid_frames, (double)s->mid_anch / s->mid_frames, (double)s->mid_spr / s->mid_frames);
}

/* ---------------------------------------------------------------- method 2: objects and anchors (in the game and in fps60_test)
 * An object: the records under one GTE state, which are one run (a new state, even one seen before, gets a new
 * index): the ground, the Sand Flier, each part of a monster, a cloud of dust particles; a quad's first three corners
 * and its fourth can come from two callers. The game copies vertices to the scratchpad before projecting them, so
 * source pointers say nothing, but rigid models keep their model coordinates. Its previous position: the previous
 * interval's (g[1]) GTE state under which the same callers projected the most of its vertex values, if at least a
 * quarter (particles move); among equals (copies of one mesh: the dragon's body segments, a foot's claws) the state
 * that moves its vertices least. Else (posed on the CPU each frame: the dragon's head and claws) the previous run of
 * the same length and callers whose state moves it least. A vertex's previous value: its own if that run has it
 * (rigid), else the one in the same place of the run (posed, or a particle that moved; new particles come last),
 * unless that moves it further than anything does in a frame (another particle: then its own).
 * A vertex's in-between point: its view-space point (MAC) now and before, interpolated and projected (for a rigid
 * object = the interpolated transform applied to the vertex); H/OFX/OFY changing means a cut (method 1 skips those
 * frames). An object whose vertices mostly move further than anything does is not matched, unless every one of its
 * vertices matched (a rigid part swung fast: a monster's stomp) and the frame's largest object did not (a cut).
 * A primitive moves with its objects as a whole: vertices linked by their own record exactly, the others (ambiguous,
 * unlinked) through their depth by the rigid motion of the primitive's first object; a primitive with a vertex
 * neither way keeps method 1's result. A small 2D primitive not fully linked (the dust puffs drawn around each
 * particle) moves with its anchor: the record nearest its centre, within a quarter of its size + 1 PS1 pixel, among
 * the particle centres (CALL_PARTICLE's records not drawn as vertices; the same call also projects streaks, drawn as
 * lines). Any record would do by distance, but the ground's and the sprites' would carry text and menu pieces.
 * Characters and their shadows (packets 0x96 and 0x9C, drawn around the float anchor of the actor's feet, which the
 * game projects with 0x6641E0 and stores in the actor) move with that actor: the packet's anchor is its record, and the
 * actor's record of the previous interval is the one storing to the same address (an actor walking changes its
 * vertex value, so values and run order are no help; a camera pan moves every sprite by 15-30 pixels a frame).
 * Their own checks, none of the objects': the same address, an actor that moved less than ACTOR_JUMP, the same
 * H/OFX/OFY, in front of the near plane; else method 1's result.
 * Everything else keeps method 1's result. */
typedef struct { u32 ret; int mat, n, m1, votes, ok, s0, s1, n1, posed, all; float A[9], b[3]; } GObj;   /* A, b: view N -> view P */
typedef struct { u32 ret; short v[3]; int mat; } GKey;
#define CALL_PARTICLE 0x6644BF   /* the particle system's RTPS: one point per particle */
#define ACTOR_JUMP 192           /* world units an actor may move in a frame (a tile is 128); more: another actor in its slot */
static GObj *g_obj; static GKey *g_key; static VIdx *g_ai; static u8 *g_rused;
static int *g_oid, *g_pair, *g_run, g_nkey, g_cap_obj, g_cap_key, g_cap_oid, g_cap_pair, g_cap_run, g_cap_ai, g_cap_ru;
static int cmp_key(const void *a, const void *b) {
    const GKey *x = a, *y = b;
    if (x->ret != y->ret) return x->ret < y->ret ? -1 : 1;
    return memcmp(x->v, y->v, sizeof x->v);
}
static int cmp_pair(const void *a, const void *b) {
    const int *x = a, *y = b;
    return x[0] != y[0] ? (x[0] > y[0]) - (x[0] < y[0]) : (x[1] > y[1]) - (x[1] < y[1]);
}
static void gmac(const GMat *m, const short *v, float *o) {   /* the GTE's rotate + translate */
    int i;
    for (i = 0; i < 3; i++) o[i] = (float)(((m->R[i * 3] * v[0] + m->R[i * 3 + 1] * v[1] + m->R[i * 3 + 2] * v[2]) >> 12) + m->T[i]);
}
static int has_key(u32 ret, const short *v, int mat) {      /* the previous interval projected v under state mat */
    GKey q; int a = 0, b = g_nkey, m;
    q.ret = ret; memcpy(q.v, v, sizeof q.v);
    while (a < b) { m = (a + b) / 2; if (cmp_key(&g_key[m], &q) < 0) a = m + 1; else b = m; }
    for (; a < g_nkey && !cmp_key(&g_key[a], &q); a++) if (g_key[a].mat == mat) return 1;
    return 0;
}
static float pmove(const GMat *M, const float *mn, const float *mp) {   /* PS1 pixels between two view-space points */
    if (mn[2] <= 0 || mp[2] <= 0) return 1e30f;
    return hypotf(mp[0] / mp[2] - mn[0] / mn[2], mp[1] / mp[2] - mn[1] / mn[2]) * M->H;
}
/* record r of object o: its view-space point now (mn) and in the previous interval (mp) */
static void omac(const Gen *g, const GObj *o, int r, float *mn, float *mp) {
    const GRec *a = &g[0].r[r]; const short *pv = a->v; int i = r - o->s0;
    gmac(&g[0].m[o->mat], a->v, mn);
    if ((o->posed || !has_key(a->ret, a->v, o->m1)) && i < o->n1 && g[1].r[o->s1 + i].ret == a->ret) pv = g[1].r[o->s1 + i].v;
    gmac(&g[1].m[o->m1], pv, mp);
    if (pv != a->v && pmove(&g[0].m[o->mat], mn, mp) > TOL_MOVE) gmac(&g[1].m[o->m1], a->v, mp);
}
/* how far previous state m1 puts object o's vertices from where they are now (view space); posed: run s1's values */
static float ocost(const Gen *g, const GObj *o, int m1, int s1) {
    float a[3], b[3], d = 0; int i;
    for (i = 0; i < o->n; i++) {
        gmac(&g[0].m[o->mat], g[0].r[o->s0 + i].v, a);
        gmac(&g[1].m[m1], s1 >= 0 ? g[1].r[s1 + i].v : g[0].r[o->s0 + i].v, b);
        d += fabsf(a[0] - b[0]) + fabsf(a[1] - b[1]) + fabsf(a[2] - b[2]);
    }
    return d;
}
/* the in-between shift (PS1 pixels) of a point now (mn) and before (mp); m: the in-between point; 0: near plane */
static int mshift(const GMat *M, const float *mn, const float *mp, float t, float *m, float *dx, float *dy) {
    int j;
    for (j = 0; j < 3; j++) m[j] = mn[j] + t * (mp[j] - mn[j]);
    if (mn[2] < M->znear || m[2] < M->znear || mn[2] < NEAR_Z) return 0;   /* the near plane's scaling: not invertible */
    *dx = M->H * (m[0] / m[2] - mn[0] / mn[2]); *dy = M->H * (m[1] / m[2] - mn[1] / mn[2]);
    return 1;
}
/* out (method 1's in-between frame) gets method 2's vertices where it can: t = fraction back toward the previous frame */
static void prov_mid(const Gen *g, const u8 *kind, const int *rec, const Frame *N, float t, Vtx *out, PStats *st) {
    int n0 = g[0].nr, n1 = g[1].nr, nm1 = g[1].nm, no = 0, np = 0, na = 0, i, j, k, lo;
    st->mid_frames++;
    if (!n0 || !n1 || !grow((void **)&g_oid, &g_cap_oid, n0 + 1, sizeof(int)) || !grow((void **)&g_obj, &g_cap_obj, n0 + 1, sizeof(GObj)) ||
        !grow((void **)&g_key, &g_cap_key, n1 + 1, sizeof(GKey)) || !grow((void **)&g_run, &g_cap_run, 3 * nm1 + 3, sizeof(int)) ||
        !grow((void **)&g_rused, &g_cap_ru, n0 + 1, 1) || !grow((void **)&g_ai, &g_cap_ai, n0 + 1, sizeof(VIdx))) return;
    for (i = 0; i < n0; i++) {                                  /* objects: runs of one state */
        const GRec *r = &g[0].r[i];
        if (!no || g_obj[no - 1].mat != r->mat) {
            k = no++; memset(&g_obj[k], 0, sizeof(GObj)); g_obj[k].ret = r->ret; g_obj[k].mat = r->mat; g_obj[k].m1 = -1; g_obj[k].s0 = i;
        }
        g_oid[i] = no - 1; g_obj[no - 1].n++;
    }
    for (i = 0; i < 3 * nm1; i++) g_run[i] = 0;                 /* previous runs: start, length, taken */
    for (i = n1 - 1; i >= 0; i--) { g_run[3 * g[1].r[i].mat] = i; g_run[3 * g[1].r[i].mat + 1]++; }
    for (i = 0; i < n1; i++) { g_key[i].ret = g[1].r[i].ret; memcpy(g_key[i].v, g[1].r[i].v, sizeof g_key[i].v); g_key[i].mat = g[1].r[i].mat; }
    qsort(g_key, g_nkey = n1, sizeof(GKey), cmp_key);
    for (i = 0; i < n0; i++) {                                  /* each record's votes: the previous states with its value */
        GKey q; int last = -1, a = 0, b = n1, m;
        q.ret = g[0].r[i].ret; memcpy(q.v, g[0].r[i].v, sizeof q.v);
        while (a < b) { m = (a + b) / 2; if (cmp_key(&g_key[m], &q) < 0) a = m + 1; else b = m; }
        for (lo = a; lo < n1 && !cmp_key(&g_key[lo], &q); lo++)
            if (g_key[lo].mat != last) {
                if (!grow((void **)&g_pair, &g_cap_pair, 2 * np + 2, sizeof(int))) break;
                last = g_key[lo].mat; g_pair[2 * np] = g_oid[i]; g_pair[2 * np++ + 1] = last;
            }
    }
    qsort(g_pair, np, 2 * sizeof(int), cmp_pair);
    for (i = 0; i < np; i = j) {                                /* most votes; among equals, the least motion */
        GObj *o = &g_obj[g_pair[2 * i]]; int m1 = g_pair[2 * i + 1];
        for (j = i; j < np && g_pair[2 * j] == g_pair[2 * i] && g_pair[2 * j + 1] == m1; j++) ;
        if (j - i > o->votes || (j - i == o->votes && ocost(g, o, m1, -1) < ocost(g, o, o->m1, -1))) { o->votes = j - i; o->m1 = m1; }
    }
#ifdef FPS_TEST
    if (getenv("FPS_OBJ")) for (k = 0; k < no; k++) printf("  vote obj %2d %06X mat %2d n %4d votes %4d m1 %2d\n", k, g_obj[k].ret, g_obj[k].mat, g_obj[k].n, g_obj[k].votes, g_obj[k].m1);
#endif
    for (k = 0; k < no; k++) {
        GObj *o = &g_obj[k];
        if (o->m1 >= 0 && 4 * o->votes >= o->n) g_run[3 * o->m1 + 2] = 1; else o->m1 = -1;
    }
    for (k = 0; k < no; k++) {                                  /* the rest: posed on the CPU each frame */
        GObj *o = &g_obj[k]; float best = 1e30f, d;
        if (o->m1 >= 0) continue;
        for (j = 0; j < nm1; j++) {
            if (g_run[3 * j + 2] || g_run[3 * j + 1] != o->n) continue;
            for (i = 0; i < o->n && g[1].r[g_run[3 * j] + i].ret == g[0].r[o->s0 + i].ret; i++) ;
            if (i < o->n) continue;
            if ((d = ocost(g, o, j, g_run[3 * j])) < best) { best = d; o->m1 = j; }
        }
        if (o->m1 >= 0) { o->posed = 1; g_run[3 * o->m1 + 2] = 1; }
    }
    for (k = 0; k < no; k++) {                                  /* matched: rigid motion view N -> view P */
        GObj *o = &g_obj[k]; const GMat *a = &g[0].m[o->mat], *b;
        float Rn[9], Ri[9], Rp[9];
        st->obj++;
        if (o->m1 < 0) continue;
        o->s1 = g_run[3 * o->m1]; o->n1 = g_run[3 * o->m1 + 1];
        b = &g[1].m[o->m1];
        if (a->H != b->H || a->ofx != b->ofx || a->ofy != b->ofy) continue;   /* (method 1 skips those frames) */
        for (i = 0; i < 9; i++) { Rn[i] = a->R[i] / 4096.0f; Rp[i] = b->R[i] / 4096.0f; }
        if (!inv3(Rn, Ri)) continue;
        for (i = 0; i < 3; i++) for (j = 0; j < 3; j++)
            o->A[i * 3 + j] = Rp[i * 3] * Ri[j] + Rp[i * 3 + 1] * Ri[3 + j] + Rp[i * 3 + 2] * Ri[6 + j];
        for (i = 0; i < 3; i++) o->b[i] = b->T[i] - (o->A[i * 3] * a->T[0] + o->A[i * 3 + 1] * a->T[1] + o->A[i * 3 + 2] * a->T[2]);
        o->ok = 1; o->all = !o->posed && o->votes == o->n; o->votes = 0; st->obj_matched++;
    }
    for (i = 0; i < n0; i++) {                                  /* now votes: its vertices moving further than anything does */
        GObj *o = &g_obj[g_oid[i]]; float mn[3], mp[3];
        if (!o->ok) continue;
        omac(g, o, i, mn, mp);
        o->votes += pmove(&g[0].m[o->mat], mn, mp) > TOL_MOVE && mn[2] > 0 && mp[2] > 0;
    }
    for (k = j = 0; k < no; k++) if (g_obj[k].n > g_obj[j].n) j = k;   /* the largest object moving that far: a cut */
    lo = !g_obj[j].ok || 2 * g_obj[j].votes > g_obj[j].n;
    for (k = 0; k < no; k++)
        if (g_obj[k].ok && 2 * g_obj[k].votes > g_obj[k].n && (lo || !g_obj[k].all)) { g_obj[k].ok = 0; st->obj_far++; st->obj_matched--; }
#ifdef FPS_TEST
    if (getenv("FPS_OBJ")) for (k = 0; k < no; k++) {
        const GObj *o = &g_obj[k]; const GMat *a = &g[0].m[o->mat], *b = o->m1 >= 0 ? &g[1].m[o->m1] : a;
        printf("  obj %2d %06X mat %2d n %4d far %4d m1 %2d ok %d posed %d  T %6d %6d %6d -> %6d %6d %6d  R0 %5d %5d %5d -> %5d %5d %5d\n",
               k, o->ret, o->mat, o->n, o->votes, o->m1, o->ok, o->posed, b->T[0], b->T[1], b->T[2], a->T[0], a->T[1], a->T[2],
               b->R[0], b->R[1], b->R[2], a->R[0], a->R[1], a->R[2]);
    }
#endif
    if (g_aref_n == N->nv) {                                    /* sprites: moved by their actor, paired by its store address */
        static int ac[1024]; int nac = 0;
        for (i = 0; i < n1 && nac < 1024; i++) if (g[1].r[i].dst[0] && IS_ACTOR_CALL(g[1].r[i].ret)) ac[nac++] = i;
        for (k = 0; k < N->np; k++) {
            const Prim *q = &N->p[k]; const GRec *a, *b = 0; const GMat *ma, *mb; float mn[3], mp[3], m[3], dx, dy;
            if (q->n < 1 || g_aref[q->v0] < 0) continue;
            a = &g[0].r[g_aref[q->v0]];
            for (j = 0; j < nac && !b; j++) if (g[1].r[ac[j]].ret == a->ret && g[1].r[ac[j]].dst[0] == a->dst[0]) b = &g[1].r[ac[j]];
            if (!b || abs(a->v[0] - b->v[0]) > ACTOR_JUMP || abs(a->v[1] - b->v[1]) > ACTOR_JUMP || abs(a->v[2] - b->v[2]) > ACTOR_JUMP) continue;
            ma = &g[0].m[a->mat]; mb = &g[1].m[b->mat];
            if (ma->H != mb->H || ma->ofx != mb->ofx || ma->ofy != mb->ofy) continue;
            gmac(ma, a->v, mn); gmac(mb, b->v, mp);
            if (!mshift(ma, mn, mp, t, m, &dx, &dy)) continue;
            for (i = 0; i < q->n; i++) { out[q->v0 + i] = N->v[q->v0 + i]; out[q->v0 + i].x += dx * N->sx; out[q->v0 + i].y += dy * N->sy; }
            st->mid_spr++;
        }
    }
    memset(g_rused, 0, n0);                                     /* records drawn as vertices */
    for (i = 0; i < N->nv; i++) if ((kind[i] == L_ADDR || kind[i] == L_VALUE) && !(rec[i] >> 24)) g_rused[rec[i]] = 1;
    for (k = 0; k < N->np; k++) {
        const Prim *q = &N->p[k]; const GObj *o = 0; Vtx w[8]; int ok = 1;
        for (i = 0; i < q->n; i++) {            /* the primitive's objects: its vertices' own (a polygon joining two
                                                   parts of a model has corners under both), all matched */
            int r = rec[q->v0 + i];
            if ((kind[q->v0 + i] != L_ADDR && kind[q->v0 + i] != L_VALUE) || r >> 24) continue;
            if (!g_obj[g_oid[r]].ok) { ok = 0; break; }
            if (!o) o = &g_obj[g_oid[r]];
        }
#ifdef FPS_TEST
        if (getenv("FPS_OBJ") && vclass(&N->v[q->v0]) == C_3D) {
            int r = rec[q->v0];
            printf("    3D prim %4d n %d: %s, first vertex kind %d gen %d obj %d\n", k, q->n, !ok ? "object not matched" :
                   !o ? "no linked vertex of this interval" : "object", kind[q->v0], r < 0 ? -1 : r >> 24, r < 0 || r >> 24 ? -1 : g_oid[r]);
        }
#endif
        if (!o || !ok) continue;
        for (i = 0; i < q->n && ok; i++) {
            const Vtx *v = &N->v[q->v0 + i]; int r = rec[q->v0 + i];
            float mn[3], mp[3], m[3], dx, dy;
            const GObj *a = o;
            w[i] = *v;
            if ((kind[q->v0 + i] == L_ADDR || kind[q->v0 + i] == L_VALUE) && !(r >> 24)) omac(g, a = &g_obj[g_oid[r]], r, mn, mp);
            else if (vclass(v) == C_3D) {                       /* through its depth, with the primitive's object */
                unproject(N, v, mn);
                for (j = 0; j < 3; j++) mp[j] = o->A[j * 3] * mn[0] + o->A[j * 3 + 1] * mn[1] + o->A[j * 3 + 2] * mn[2] + o->b[j];
            } else { ok = -1; break; }                          /* a 2D vertex without one: the anchors' */
            if (!mshift(&g[0].m[a->mat], mn, mp, t, m, &dx, &dy)) { ok = 0; break; }
            w[i].x += dx * N->sx; w[i].y += dy * N->sy;
            if (vclass(v) == C_3D) { w[i].z = v->z * m[2] / mn[2]; w[i].rhw = v->rhw * mn[2] / m[2]; }
        }
        if (ok < 0) continue;
        if (!ok) {
#ifdef FPS_TEST
            if (getenv("FPS_LEFT")) printf("  left prim %d n %d vertex %d kind %d class %d obj %06X mat %d\n", k, q->n, i, kind[q->v0 + i],
                                           vclass(&N->v[q->v0 + i]), o->ret, o->mat);
#endif
            st->mid_left++; continue;
        }
        memcpy(&out[q->v0], w, q->n * sizeof(Vtx));
        st->mid_prims++; st->mid_v += q->n;
    }
    for (i = 0; i < n0; i++)                                   /* anchors: undrawn particle centres of matched objects */
        if (g[0].r[i].ret == CALL_PARTICLE && !g_rused[i] && g_obj[g_oid[i]].ok) {
            g_ai[na].x = (u32)((int)floorf(g[0].r[i].fx) + 0x8000); g_ai[na].g = 0; g_ai[na++].i = i;
        }
    if (!na) return;
    qsort(g_ai, na, sizeof(VIdx), cmp_vi);
    for (k = 0; k < N->np; k++) {
        const Prim *q = &N->p[k];
        float x0 = 1e30f, x1 = -1e30f, y0 = 1e30f, y1 = -1e30f, cx, cy, lim, bd, mn[3], mp[3], m[3], dx, dy;
        int best = -1, un = 0;
        if (g_aref_n == N->nv && g_aref[q->v0] >= 0) continue;           /* a character: its actor's (above) or method 1's */
        for (i = 0; i < q->n; i++) {
            const Vtx *v = &N->v[q->v0 + i];
            if (vclass(v) == C_3D) break;
            if ((kind[q->v0 + i] != L_ADDR && kind[q->v0 + i] != L_VALUE) || rec[q->v0 + i] >> 24) un++;
            else if (g[0].r[rec[q->v0 + i]].ret != CALL_PARTICLE) break;   /* part of a model (a corner on another
                                                                              particle is chance: puffs overlap) */
            x0 = fminf(x0, v->x / N->sx); x1 = fmaxf(x1, v->x / N->sx); y0 = fminf(y0, v->y / N->sy); y1 = fmaxf(y1, v->y / N->sy);
        }
        if (i < q->n || !un || x1 - x0 > 64 || y1 - y0 > 64) continue;   /* 3D, a model's, linked (moved above), or a layer */
        cx = (x0 + x1) * 0.5f; cy = (y0 + y1) * 0.5f; bd = lim = 0.25f * fminf(x1 - x0, y1 - y0) + 1;
        for (lo = lower(g_ai, na, (u32)((int)floorf(cx - lim) + 0x8000)); lo < na && g_ai[lo].x <= (u32)((int)floorf(cx + lim) + 0x8000); lo++) {
            const GRec *r = &g[0].r[g_ai[lo].i]; float d = hypotf(r->fx - cx, r->fy - cy);
            if (d <= bd) { bd = d; best = g_ai[lo].i; }
        }
        if (best < 0) continue;
        omac(g, &g_obj[g_oid[best]], best, mn, mp);
        if (!mshift(&g[0].m[g_obj[g_oid[best]].mat], mn, mp, t, m, &dx, &dy)) continue;
        for (i = 0; i < q->n; i++) { out[q->v0 + i] = N->v[q->v0 + i]; out[q->v0 + i].x += dx * N->sx; out[q->v0 + i].y += dy * N->sy; }
        st->mid_anch++;
#ifdef FPS_TEST
        if (getenv("FPS_ANCH")) printf("  anch %06X mat %d size %.0fx%.0f d %.2f\n", g[0].r[best].ret, g[0].r[best].mat, x1 - x0, y1 - y0, bd);
#endif
    }
}

#ifndef FPS_TEST
/* ---------------------------------------------------------------- recording (in the game) */
#include <intrin.h>
static Gen g_gen[2]; static int g_gcur;       /* g_gen[g_gcur]: this interval */
static GPkt *g_pk; static int g_npk, g_cap_pk;
static int g_fifo[3] = {-1, -1, -1};          /* record of each float FIFO slot */
static u32 g_vsrc[3];                         /* source pointers of V0, V1, V2 */
static int g_prov;                            /* recording on */
static unsigned __int64 g_hook_tsc;

static int gmat(Gen *G) {
    GMat m; int i;
    for (i = 0; i < 9; i++) m.R[i] = MEM(short, GTE_R + 2 * i);
    m.pad = 0;
    for (i = 0; i < 3; i++) m.T[i] = MEM(int, GTE_TR + 4 * i);
    m.H = MEM(int, GTE_H); m.ofx = MEM(int, GTE_OFX); m.ofy = MEM(int, GTE_OFY); m.znear = MEM(int, GTE_ZNR);
    if (G->nm && !memcmp(&G->m[G->nm - 1], &m, sizeof m)) return G->nm - 1;
    if (!grow((void **)&G->m, &G->cap_m, G->nm + 1, sizeof(GMat))) return -1;
    G->m[G->nm] = m; return G->nm++;
}
/* new record of the vertex v (value read now); fx/fy from the game if given, else recomputed */
static int grec(u32 ret, int entry, const short *v, u32 src, const float *f, u32 dst) {
    Gen *G = &g_gen[g_gcur]; GRec *r; int m;
    if (G->nr >= 1 << 18) return -1;           /* no screen pass for a long while: stop growing */
    m = gmat(G);
    if (m < 0 || !grow((void **)&G->r, &G->cap_r, G->nr + 1, sizeof(GRec))) return -1;
    r = &G->r[G->nr]; memset(r, 0, sizeof *r);
    r->ret = ret; r->src = src; r->dst[0] = dst; r->entry = (u8)entry; r->mat = m;
    memcpy(r->v, v, sizeof r->v);
    if (f) { r->fx = f[0]; r->fy = f[1]; r->flt = 1; }
    else {
        gte_project(&G->m[m], r->v, &r->fx, &r->fy);
        if (dst && ((int)r->fx != ((short *)dst)[0] || (int)r->fy != ((short *)dst)[1])) r->bad = 1;
    }
    return G->nr++;
}
static void gdst(int slot, u32 dst) {
    Gen *G = &g_gen[g_gcur]; int r = g_fifo[slot];
    if (r < 0 || r >= G->nr) return;
    if (!G->r[r].dst[0]) G->r[r].dst[0] = dst; else G->r[r].dst[1] = dst;
}
static void fifo_push(int r) { g_fifo[0] = g_fifo[1]; g_fifo[1] = g_fifo[2]; g_fifo[2] = r; }
#define HOOK_IN  unsigned __int64 t0_ = __rdtsc()
#define HOOK_OUT g_hook_tsc += __rdtsc() - t0_
#define RET ((u32)(size_t)_ReturnAddress())

typedef int (__cdecl *Fn10)(u32, u32, u32, u32, u32, u32, u32, u32, u32, u32);
static Fn10 o_rtps, o_rtpt, o_rtp4, o_rtps_r, o_rtpt_r, o_st2s, o_st2f, o_st3s, o_st3f, o_st3c, o_st3p, o_st3q,
            o_ld1, o_ld3, o_ld3c, o_lds1, o_lds3;
#define ARGS u32 a, u32 b, u32 c, u32 d, u32 e, u32 f, u32 g, u32 h, u32 i, u32 j
#define PASS a, b, c, d, e, f, g, h, i, j
static int __cdecl h_rtps(ARGS) {
    int r = o_rtps(PASS);
    if (g_prov) { HOOK_IN; fifo_push(grec(RET, E_RTPS, (short *)a, a, &MEM(float, GTE_FIFO + 16), b)); HOOK_OUT; }
    return r;
}
static int __cdecl h_rtpt(ARGS) {
    int r = o_rtpt(PASS);
    if (g_prov) { HOOK_IN; grec(RET, E_RTPT, (short *)a, a, 0, d); grec(RET, E_RTPT, (short *)b, b, 0, e); grec(RET, E_RTPT, (short *)c, c, 0, f); HOOK_OUT; }
    return r;
}
static int __cdecl h_rtp4(ARGS) {
    int r = o_rtp4(PASS);
    if (g_prov) {
        HOOK_IN;
        grec(RET, E_RTP4, (short *)a, a, 0, e); grec(RET, E_RTP4, (short *)b, b, 0, f);
        grec(RET, E_RTP4, (short *)c, c, 0, g); grec(RET, E_RTP4, (short *)d, d, 0, h);
        HOOK_OUT;
    }
    return r;
}
static int __cdecl h_rtps_r(ARGS) {
    int r = o_rtps_r(PASS);
    if (g_prov) { HOOK_IN; fifo_push(grec(RET, E_RTPS_R, &MEM(short, GTE_V0), g_vsrc[0], &MEM(float, GTE_FIFO + 16), 0)); HOOK_OUT; }
    return r;
}
static int __cdecl h_rtpt_r(ARGS) {
    int r = o_rtpt_r(PASS);
    if (g_prov) {
        HOOK_IN;
        g_fifo[0] = grec(RET, E_RTPT_R, &MEM(short, GTE_V0), g_vsrc[0], &MEM(float, GTE_FIFO), 0);
        g_fifo[1] = grec(RET, E_RTPT_R, &MEM(short, GTE_V1), g_vsrc[1], &MEM(float, GTE_FIFO + 8), 0);
        g_fifo[2] = grec(RET, E_RTPT_R, &MEM(short, GTE_V2), g_vsrc[2], &MEM(float, GTE_FIFO + 16), 0);
        HOOK_OUT;
    }
    return r;
}
static int __cdecl h_st2s(ARGS) { int r = o_st2s(PASS); if (g_prov) gdst(2, a); return r; }
static int __cdecl h_st2f(ARGS) { int r = o_st2f(PASS); if (g_prov) gdst(2, a); return r; }
static int __cdecl h_st3s(ARGS) { int r = o_st3s(PASS); if (g_prov) { gdst(0, a); gdst(1, b); gdst(2, c); } return r; }
static int __cdecl h_st3f(ARGS) { int r = o_st3f(PASS); if (g_prov) { gdst(0, a); gdst(1, b); gdst(2, c); } return r; }
static int __cdecl h_st3c(ARGS) { int r = o_st3c(PASS); if (g_prov) { gdst(0, a); gdst(1, a + 4); gdst(2, a + 8); } return r; }
static int __cdecl h_st3p(ARGS) { int r = o_st3p(PASS); if (g_prov) { gdst(0, a + 8); gdst(1, a + 16); gdst(2, a + 24); } return r; }
static int __cdecl h_st3q(ARGS) { int r = o_st3q(PASS); if (g_prov) { gdst(0, a + 8); gdst(1, a + 16); gdst(2, a + 24); } return r; }
static int __cdecl h_ld1(ARGS) { g_vsrc[0] = a; return o_ld1(PASS); }
static int __cdecl h_ld3(ARGS) { g_vsrc[0] = a; g_vsrc[1] = b; g_vsrc[2] = c; return o_ld3(PASS); }
static int __cdecl h_ld3c(ARGS) { g_vsrc[0] = a; g_vsrc[1] = a + 8; g_vsrc[2] = a + 16; return o_ld3c(PASS); }
static int __cdecl h_lds1(ARGS) { g_fifo[0] = -1; return o_lds1(PASS); }
static int __cdecl h_lds3(ARGS) { g_fifo[0] = g_fifo[1] = g_fifo[2] = -1; return o_lds3(PASS); }

/* DrawOTag's dispatch: "mov al, [esi + 7]; and eax, 0xFC" (8 bytes at 0x4029FC) -> here, back at 0x402A04 */
#define OTAG_AT 0x4029FC
static void __cdecl rec_packet(u32 p) {
    u32 vtx = MEM(u32, VTX_PTR);
    if (!g_prov) return;
    if (g_npk && vtx < g_pk[g_npk - 1].vtx) g_npk = 0;          /* a new DrawOTag */
    if (g_npk >= 1 << 17 || !grow((void **)&g_pk, &g_cap_pk, g_npk + 1, sizeof(GPkt))) return;
    g_pk[g_npk].pkt = p; g_pk[g_npk].vtx = vtx; g_pk[g_npk].lc = (u32)MEM(u8, p + 3) << 8 | MEM(u8, p + 7);
    g_pk[g_npk].ax = g_pk[g_npk].ay = 0;
    if (MEM(u8, p + 7) == CODE_SPRITE_SHADOW || MEM(u8, p + 7) == CODE_SPRITE_BODY) { g_pk[g_npk].ax = MEM(float, p + 8); g_pk[g_npk].ay = MEM(float, p + 12); }
    g_npk++;
}
static __declspec(naked) void h_otag(void) {
    __asm {
        pushad
        pushfd
        push esi
        call rec_packet
        add esp, 4
        popfd
        popad
        mov al, byte ptr [esi + 7]
        and eax, 0xFC
        push 0x402A04
        ret
    }
}

/* jump from `at` to fn over the first n bytes (whole instructions, checked against the clean exe's); returns the
   trampoline that runs those bytes and continues, or 0 (nothing patched) */
static u8 *g_tramp; static int g_tramp_n;
static int unhex(const char *h, u8 *w) {
    int n = 0;
    char b[3] = {0};
    for (; h[0] && h[1] && n < 16; h += 2) { b[0] = h[0]; b[1] = h[1]; w[n++] = (u8)strtoul(b, 0, 16); }
    return n;
}
static void *detour(u32 at, const char *hex, void *fn) {
    u8 want[16], *t; int n = unhex(hex, want), k; DWORD old;
    if (memcmp((void *)(size_t)at, want, n)) return 0;
    if (!g_tramp && !(g_tramp = VirtualAlloc(0, 4096, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE))) return 0;
    if (g_tramp_n + n + 5 > 4096) return 0;
    t = g_tramp + g_tramp_n; memcpy(t, want, n);
    t[n] = 0xE9; *(int *)(t + n + 1) = (int)(at + n) - (int)(size_t)(t + n + 5);
    g_tramp_n += n + 5;
    if (!VirtualProtect((void *)(size_t)at, n, PAGE_EXECUTE_READWRITE, &old)) return 0;
    *(u8 *)(size_t)at = 0xE9; *(int *)(size_t)(at + 1) = (int)(size_t)fn - (int)(at + 5);
    for (k = 5; k < n; k++) *(u8 *)(size_t)(at + k) = 0x90;
    VirtualProtect((void *)(size_t)at, n, old, &old);
    FlushInstructionCache(GetCurrentProcess(), (void *)(size_t)at, n);
    return t;
}
/* all or nothing per group: a projection without its stores (or the reverse) would only confuse the links */
static int prov_install(void) {
    static int done;
    struct { u32 at; const char *hex; void *fn; Fn10 *orig; } h[] = {
        {0x411930, "8b44240456", h_rtps, &o_rtps},          {0x411B90, "8b4c2404a1549cae00", h_rtpt, &o_rtpt},
        {0x411D40, "8b44240483ec20", h_rtp4, &o_rtp4},      {0x4127A0, "682899ae00", h_rtps_r, &o_rtps_r},
        {0x412870, "a1549cae00", h_rtpt_r, &o_rtpt_r},      {0x412A40, "d9058899ae00", h_st2s, &o_st2s},
        {0x412A70, "8b4424048b0d8899ae00", h_st2f, &o_st2f}, {0x412A90, "d9057899ae00", h_st3s, &o_st3s},
        {0x412B00, "8b4424048b0d7899ae00", h_st3f, &o_st3f}, {0x412B40, "d9057899ae00", h_st3c, &o_st3c},
        {0x412BA0, "d9057899ae00", h_st3p, &o_st3p},        {0x412C10, "d9057899ae00", h_st3q, &o_st3q},
        {0x4125D0, "8b4424048b08", h_ld1, &o_ld1},          {0x4125F0, "8b4424048b08", h_ld3, &o_ld3},
        {0x412630, "8b4424048b08", h_ld3c, &o_ld3c},        {0x412520, "510fbf442408", h_lds1, &o_lds1},
        {0x412550, "510fbf442408", h_lds3, &o_lds3}};
    int i, n = sizeof h / sizeof h[0];
    if (done) return done > 0;
    done = -1;
    {   /* check every site before patching any */
        u8 w[16];
        for (i = 0; i < n; i++) if (memcmp((void *)(size_t)h[i].at, w, unhex(h[i].hex, w))) return 0;
        if (memcmp((void *)OTAG_AT, "\x8a\x46\x07\x25\xfc\x00\x00\x00", 8)) return 0;
    }
    for (i = 0; i < n; i++) if (!(*h[i].orig = (Fn10)detour(h[i].at, h[i].hex, h[i].fn))) return 0;
    {
        DWORD old; u32 at = OTAG_AT;
        if (!VirtualProtect((void *)(size_t)at, 8, PAGE_EXECUTE_READWRITE, &old)) return 0;
        *(u8 *)(size_t)at = 0xE9; *(int *)(size_t)(at + 1) = (int)(size_t)h_otag - (int)(at + 5);
        memcpy((void *)(size_t)(at + 5), "\x90\x90\x90", 3);
        VirtualProtect((void *)(size_t)at, 8, old, &old);
        FlushInstructionCache(GetCurrentProcess(), (void *)(size_t)at, 8);
    }
    done = 1;
    return 1;
}

/* the screen pass: link this frame's batch, then this interval becomes the older one */
static u8 *g_lk; static int *g_lr, g_cap_lk, g_cap_lr;
static PStats g_ps;
static void prov_frame(const Frame *N, double cyc_per_ms) {
    LARGE_INTEGER a, b, q; Gen *g = g_gen;
    Gen pair[2];
    if (!g_prov) return;
    QueryPerformanceCounter(&a);
    pair[0] = g[g_gcur]; pair[1] = g[g_gcur ^ 1];
    if (N->valid && grow((void **)&g_lk, &g_cap_lk, N->nv + 1, 1) && grow((void **)&g_lr, &g_cap_lr, N->nv + 1, sizeof(int)))
        prov_link(pair, g_pk, g_npk, N->v, N->nv, VTX_BASE, N->sx, N->sy, g_lk, g_lr, &g_ps);
    { int i; for (i = 0; i < pair[0].nr; i++) g_ps.bad += pair[0].r[i].bad; }
    g_ps.recs += pair[0].nr; g_ps.frames++;
    QueryPerformanceCounter(&b); QueryPerformanceFrequency(&q);
    g_ps.link_ms += (b.QuadPart - a.QuadPart) * 1000.0 / q.QuadPart;
    if (cyc_per_ms > 0) g_ps.hook_ms += g_hook_tsc / cyc_per_ms;
    g_hook_tsc = 0;
}
static void prov_mid_frame(const Frame *N, Vtx *out) {     /* method 2 on method 1's in-between frame, before prov_next */
    LARGE_INTEGER a, b, q; Gen pair[2];
    QueryPerformanceCounter(&a);
    pair[0] = g_gen[g_gcur]; pair[1] = g_gen[g_gcur ^ 1];
    prov_mid(pair, g_lk, g_lr, N, 0.5f, out, &g_ps);
    QueryPerformanceCounter(&b); QueryPerformanceFrequency(&q);
    g_ps.link_ms += (b.QuadPart - a.QuadPart) * 1000.0 / q.QuadPart;
}
static void prov_next(void) {                 /* after the dump ring took its copy and the in-between frame */
    g_gcur ^= 1; g_gen[g_gcur].nr = g_gen[g_gcur].nm = 0; g_npk = 0;
    g_fifo[0] = g_fifo[1] = g_fifo[2] = -1;
}

/* dump: [magic, nr0, nm0, nr1, nm1, npk, vtx base, nv, cmd base, cmd bytes] records0 mats0 records1 mats1 packets
   vertices commands (the batch itself too: with widescreen it lies outside the dumped memory) */
static u8 *prov_pack(u8 *buf, size_t *cap, size_t *len) {
    u32 h[10]; Gen *a = &g_gen[g_gcur], *b = &g_gen[g_gcur ^ 1]; size_t n; u8 *o;
    h[0] = PRV_MAGIC; h[1] = a->nr; h[2] = a->nm; h[3] = b->nr; h[4] = b->nm; h[5] = g_npk; h[6] = VTX_BASE;
    h[7] = (MEM(u32, VTX_PTR) - VTX_BASE) / 32; h[8] = CMD_BASE; h[9] = MEM(u32, CMD_PTR) - CMD_BASE;
    if (h[7] > 1 << 18 || h[9] > 1 << 20) h[7] = h[9] = 0;
    n = sizeof h + (a->nr + b->nr) * sizeof(GRec) + (a->nm + b->nm) * sizeof(GMat) + g_npk * sizeof(GPkt) + h[7] * 32 + h[9];
    if (n > *cap) { if (!(o = realloc(buf, n))) { *len = 0; return buf; } buf = o; *cap = n; }
    o = buf; memcpy(o, h, sizeof h); o += sizeof h;
    memcpy(o, a->r, a->nr * sizeof(GRec)); o += a->nr * sizeof(GRec); memcpy(o, a->m, a->nm * sizeof(GMat)); o += a->nm * sizeof(GMat);
    memcpy(o, b->r, b->nr * sizeof(GRec)); o += b->nr * sizeof(GRec); memcpy(o, b->m, b->nm * sizeof(GMat)); o += b->nm * sizeof(GMat);
    memcpy(o, g_pk, g_npk * sizeof(GPkt)); o += g_npk * sizeof(GPkt);
    memcpy(o, (void *)(size_t)h[6], h[7] * 32); o += h[7] * 32;
    memcpy(o, (void *)(size_t)h[8], h[9]);
    *len = n;
    return buf;
}
#endif

/* a packed dump back into generations, packets and the batch (pointers into buf); 0 if it is not one */
typedef struct { Gen g[2]; GPkt *pk; int npk; u32 vbase, nv, cbase, nc; u8 *vtx, *cmd; } Prov;
static int prov_unpack(u8 *buf, size_t len, Prov *pv) {
    static GPkt *old; static int cap_old;
    u32 *h = (u32 *)buf; u8 *o = buf + 40; int k, v1;
    if (len < 40 || (h[0] != PRV_MAGIC && h[0] != PRV_MAGIC1)) return 0;
    v1 = h[0] == PRV_MAGIC1;
    memset(pv, 0, sizeof *pv);
    for (k = 0; k < 2; k++) {
        pv->g[k].nr = h[1 + 2 * k]; pv->g[k].nm = h[2 + 2 * k];
        pv->g[k].r = (GRec *)o; o += pv->g[k].nr * sizeof(GRec); pv->g[k].m = (GMat *)o; o += pv->g[k].nm * sizeof(GMat);
    }
    pv->npk = h[5];
    if (v1) {                                                   /* 12-byte packets */
        int i; const u32 *w = (const u32 *)o;
        if (!grow((void **)&old, &cap_old, pv->npk + 1, sizeof(GPkt))) return 0;
        for (i = 0; i < pv->npk; i++) { old[i].pkt = w[3 * i]; old[i].vtx = w[3 * i + 1]; old[i].lc = w[3 * i + 2]; old[i].ax = old[i].ay = 0; }
        pv->pk = old; o += pv->npk * 12;
    } else { pv->pk = (GPkt *)o; o += pv->npk * sizeof(GPkt); }
    pv->vbase = h[6]; pv->nv = h[7]; pv->vtx = o; o += pv->nv * 32; pv->cbase = h[8]; pv->nc = h[9]; pv->cmd = o; o += pv->nc;
    return o <= buf + len;
}
