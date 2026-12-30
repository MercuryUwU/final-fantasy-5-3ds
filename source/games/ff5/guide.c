// Final Fantasy V: where to go next. guide.txt has the steps of the story in our own words; tools/make_nav.py reads the
// doors, events and maps out of the player's ROM while building and writes nav.h: every way out of every map, and which of
// them can be reached from where it leads to. Here the story marks in the game's memory choose the step, and the shortest
// chain of ways out to it is looked for. Nothing in the game's memory is changed.
typedef struct { u16 map; u8 x, y; u16 to; u8 tx, ty; s16 land; u16 cond, now, group; u8 kind, who; } NavExit;   // kind: door, walk, talk, edge, link; now: with the marks that count only on the map one is on
typedef struct { u16 map, first, exits, goals; } NavLand;           // nav_link[first ...]: the exits, then the steps within reach
typedef struct { u16 map; u8 x, y, talk, who; u16 cond, group, first, count; } NavSwitch;  // what one can do that opens a way: nav_tile[2 * first ...] are
        // its effects: tile place, tile; 4096 + flag, 0 or 1; 8192, the place the party is taken to
typedef struct { u16 map, from, to, cond; } NavHop;                 // an event there takes the party along: a plank, a raft, a lift
typedef struct { u16 flag; u8 any /* 1: any order; 2: one must step on it; 4: done when the flag is off */, who; u16 map; u8 x, y; const char *what; } NavStep;
#include "nav.h"
#define LX(o) ((o)->who ? pram[0x1478 + 20 * ((o)->who - 1)] & 63 : (o)->x)         // people walk about: where they are now
#define LY(o) ((o)->who ? pram[0x147A + 20 * ((o)->who - 1)] & 63 : (o)->y)
enum { KIND_DOOR, KIND_WALK, KIND_TALK, KIND_EDGE, KIND_LINK, FAR = 9999, APART = 20, SEA = 40 };

static u8 mtile[0x2000], mprop[0x200], mquart[0x800];               // the map's two layers, how its tiles are walked on, their parts
static volatile int mmap = -1;                                      // number of the map these belong to
static struct { int step, on, leave, lever, unsure, busy, x, y; const char *say; char what[64], where[64]; } goal;
    // on: x, y is on this map, say: the words beside the dot; leave: it is a way out; unsure: do not show it; busy: still searching
static int whole = 1;                                               // 0: long searches stop after a piece, to go on when guide() is called again

static const u8 *marks = pram + 0xA14;                              // the 512 story marks (0xA14 and 0xA34 follow each other)
static int flag(int n) { return marks[n >> 3] >> (n & 7) & 1; }
static int step_done(int i) { return flag(nav_step[i].flag) != nav_step[i].any >> 2; }
static int nav_step_now(void) {                                     // the first one not done after the last one that is
    int k = 0;
    for (int i = 0; i < N_STEP - 1; i++) if (!(nav_step[i].any & 5) && step_done(i)) k = i + 1;
    while (k > 0 && (nav_step[k - 1].any & 1)) k--;                       // these may be done in any order
    while (k < N_STEP - 1 && step_done(k)) k++;
    return k;
}

// ---- the world: what can be reached on foot, and with the ships and birds that wait where one can get to them
static int wtile(int w, int i, int b) { static const u8 set[5] = { 0, 1, 0, 2, 2 }; return g_rom[0xFEA00 + 0x240 * set[w] + 3 * (map_sq[i >> 8][i & 255] % 192) + b]; }
static int wmay(int w, int i, int kind) { return wtile(w, i, 0) >> kind & 1; }                       // C0:1055
static int wland(int w, int i, int kind) { return !(wtile(w, i, 1) & g_rom[0x890 + kind]) && wmay(w, i, 0); }     // C0:07EE
static int wleave(int w, int i, int kind, int d) {                                                 // d: up, right, down, left
    static const u8 B[4] = { 8, 1, 4, 2 }; int b = wtile(w, i, 1);
    return kind < 2 ? b & B[d] : kind == 4 || kind == 5 ? (b ^ 15) & B[d] : 1;
}
static int wstep(int i, int d) { static const signed char X[4] = { 0, 1, 0, -1 }, Y[4] = { -1, 0, 1, 0 }; return ((i >> 8) + Y[d] & 255) << 8 | ((i & 255) + X[d] & 255); }
static u8 usable[N_EXIT];                                           // 1 the way out works now, 2 it can be made to work on its map
static u8 wwall[8192]; static u32 wall_key;                         // doors and event places of a world: nobody walks across them
static void world_walls(int w) {
    memset(wwall, 0, sizeof wwall);
    for (int i = 0; i < N_EXIT; i++) { const NavExit *e = &nav_exit[i]; if (e->map == w && (e->x || e->y) && e->kind < 2 && usable[i]) wwall[e->y << 5 | e->x >> 3] |= (u8)(1 << (e->x & 7)); }
}
static int wall(int i) { return wwall[i >> 3] >> (i & 7) & 1; }
static u8 wgot[65536];                                              // 0 out of reach, 1 on foot, 1 + kind: with that ship or bird
static u16 wqueue[65536];
static u8 wair[8192];                                             // only flown or sailed over so far
static int air(int i) { return wair[i >> 3] >> (i & 7) & 1; }
static void wmark(int i, int mark, int ship) { if (wgot[i] && (ship || !air(i))) return; wgot[i] = (u8)mark; wair[i >> 3] = (u8)(wair[i >> 3] & ~(1 << (i & 7)) | ship << (i & 7)); }
static void wspread(int w, int from, int kind, int mark, int ships) {
    int h = 0, t = 0; static u8 seen[8192]; memset(seen, 0, sizeof seen);
    wqueue[t++] = (u16)from; seen[from >> 3] |= (u8)(1 << (from & 7)); wmark(from, mark, kind > 1);
    while (h < t) {
        int i = wqueue[h++]; if (kind < 2 && i != from && wall(i)) continue;
        for (int d = 0; d < 4; d++) {
            int j = wstep(i, d); if (seen[j >> 3] >> (j & 7) & 1 || !wmay(w, j, kind) || !wleave(w, i, kind, d)) continue;
            seen[j >> 3] |= (u8)(1 << (j & 7)); wqueue[t++] = (u16)j; wmark(j, mark, kind > 1);
        }
    }
    if (!ships) return;
    for (int n = 0; n < t; n++) {                                   // a ship or bird: every shore and landing place it gets to
        int i = wqueue[n];
        if (kind == 4 || kind == 5) { for (int d = 0; d < 4; d++) { int j = wstep(i, d); if (wmay(w, j, 0) && (!wgot[j] || air(j))) { wgot[j] = (u8)(0x80 | mark); wair[j >> 3] |= (u8)(1 << (j & 7)); } } }
        else if (air(i) && wland(w, i, kind)) wgot[i] = (u8)(0x80 | mark);    // 0x80: walk on from here
    }
}
static int kind_at(int slot) { int k = pram[0xADD + 4 * (slot - 1)] >> 2 & 7; return k == 5 && slot == 6 ? 6 : k; }     // the airship on the water takes off again
static void world_reach(int w, int x, int y, int slot) {            // slot: 1-6 riding that one, 0 on foot, -1 on foot without any ships
    static u32 key; static int kw = -1, kslot; u32 k = world_flags() + wall_key + (u32)w; int i = y << 8 | x, used = 0;
    for (int a = 0; a < 24; a++) k = k * 31 + pram[0xADD + a];
    if (k == key && kw == w && kslot == slot && wgot[i] == 1 + (slot > 0 ? kind_at(slot) : 0)) return;
    key = k; kw = w; kslot = slot; ff5_load_world(w); world_walls(w); memset(wgot, 0, sizeof wgot); memset(wair, 0, sizeof wair);
    if (slot > 0) { int kind = kind_at(slot); used = 1 << (slot - 1); wspread(w, i, kind, 1 + kind, 1); }
    else wspread(w, i, 0, 1, 0);
    for (int more = slot >= 0; more;) {
        more = 0;
        for (int j = 0; j < 65536; j++) if (wgot[j] & 0x80) { int m = wgot[j] & 0x7F; wgot[j] = (u8)m; wspread(w, j, 0, m, 0); }
        for (int s = 0; s < 6; s++) {
            const u8 *p = pram + 0xADD + 4 * s; int kind = kind_at(s + 1), at = p[3] << 8 | p[2], got = wgot[at];
            if (used >> s & 1 || p[1] & 0x80 || !kind || kind == 7 || p[0] >> 5 != w) continue;
            for (int d = 0; d < 4 && !got; d++) got = wgot[wstep(at, d)];
            if (got) { used |= 1 << s; wspread(w, at, kind, 1 + kind, 1); more = 1; }
        }
    }
}
static int world_got(int x, int y) {
    int i = (y & 255) << 8 | (x & 255), g = wgot[i]; if (g || wtile(map_world, i, 0) & 1) return g;
    for (int d = 0; d < 4; d++) { int v = wgot[wstep(i, d)]; if (v && (!g || v < g)) g = v; }
    return g;
}
static int world_walk(int x, int y) {                                // the same for a door: one has to get off before it
    int i = (y & 255) << 8 | (x & 255), g = air(i) && wmay(map_world, i, 0) ? 0 : wgot[i]; if (g || wtile(map_world, i, 0) & 1) return g;
    for (int d = 0; d < 4; d++) { int j = wstep(i, d), v = air(j) && wmay(map_world, j, 0) ? 0 : wgot[j]; if (v && (!g || v < g)) g = v; }
    return g;
}
static int submarine(int w) {                                       // its slot, 1 to 6, when one rides it or can get to it
    for (int s = 0; s < 6; s++) {
        const u8 *p = pram + 0xADD + 4 * s; int k = p[0] >> 2 & 7; if (k != 4 && !((k == 5 || k == 6) && flag(143))) continue;      // the airship can dive too, later
        if (pram[0xADC] == s + 1) return s + 1;
        if (!(p[1] & 0x80) && p[0] >> 5 == w && world_got(p[2], p[3])) return s + 1;
    }
    return -1;
}
// Diving or coming up leaves the submarine at the same place of the other world: the nearest place that can be reached now
// (wgot is that of world w) and from which one gets to tx, ty over there. 65536: any place will do, or none is known.
static int dive_place(int w, int x, int y, int over, int tx, int ty) {
    static u32 key; static u8 here[8192], ok[8192]; u32 k = (u32)(((w * 5 + over) * 256 + tx) * 256 + ty) ^ world_flags() ^ wall_key * 31; int from = y << 8 | x;
    if (k != key || !(here[from >> 3] >> (from & 7) & 1)) {
        key = k; for (int i = 0; i < 65536; i++) { if (!(i & 7)) here[i >> 3] = 0; if (wgot[i]) here[i >> 3] |= (u8)(1 << (i & 7)); }
        static u8 save[65536], over_[8192]; memcpy(save, wgot, sizeof save); memcpy(over_, wair, sizeof over_); memset(wair, 0, sizeof wair);
        ff5_load_world(over); world_walls(over); memset(wgot, 0, sizeof wgot); memset(ok, 0, sizeof ok);
        int t = ty << 8 | tx; if (wmay(over, t, 0)) wspread(over, t, 0, 1, 0);
        for (int d = 0; d < 4; d++) { int j = wstep(t, d); if (wmay(over, j, 0) && !wgot[j]) wspread(over, j, 0, 1, 0); if (wmay(over, j, 4) && !wgot[j]) wspread(over, j, 4, 5, 0); }
        if (wmay(over, t, 4)) wspread(over, t, 4, 5, 0);
        for (int i = 0; i < 65536; i++) if (wgot[i] == 1) for (int d = 0; d < 4; d++) { int j = wstep(i, d); if (!wgot[j] && wmay(over, j, 4)) wspread(over, j, 4, 5, 0); }
        for (int i = 0; i < 65536; i++) if (here[i >> 3] >> (i & 7) & 1 && wgot[i] && wmay(over, i, 4)) ok[i >> 3] |= (u8)(1 << (i & 7));
        ff5_load_world(w); world_walls(w); memcpy(wgot, save, sizeof save); memcpy(wair, over_, sizeof over_);
        for (int i = 0; i < 65536; i++) if (ok[i >> 3] >> (i & 7) & 1 && !wmay(w, i, 4)) ok[i >> 3] &= (u8)~(1 << (i & 7));
    }
    if (ok[from >> 3] >> (from & 7) & 1) return 65536;
    int best = 1 << 30, at = 65536;
    for (int i = 0; i < 65536; i++) if (ok[i >> 3] >> (i & 7) & 1) { int dx = (signed char)((i & 255) - x), dy = (signed char)((i >> 8) - y), d = dx * dx + dy * dy; if (d < best) { best = d; at = i; } }
    return at;
}
// The parts of each world that hang together on foot, with the doors and the pins of the story in them. They change with the story.
enum { W_PART = 60, N_PART = 5 * W_PART };
typedef struct { s16 p[4]; } Parts;                                 // a door can stand between two of them
static Parts part_of[N_EXIT], part_to[N_EXIT], part_step[N_STEP], part_back; static u16 wlabel[65536];
static s16 part_id[8192]; static int parts; static u32 world_key[5];    // the usable ways out of each world
static Parts parts_at(int w, int x, int y) {
    Parts r = { { -1, -1, -1, -1 } }; int i = (y & 255) << 8 | (x & 255), n = 0; if (!x && !y) return r;
    for (int d = -1; d < 4 && n < 4; d++) {
        int l = wlabel[d < 0 ? i : wstep(i, d)]; if (!l) continue;
        if (part_id[l] < 0 && parts < W_PART) part_id[l] = (s16)(w * W_PART + parts++);
        int seen = part_id[l] < 0; for (int k = 0; k < n; k++) seen |= r.p[k] == part_id[l];
        if (!seen) r.p[n++] = part_id[l];
        if (d < 0) break;
    }
    return r;
}
static int world_parts(void) {                                      // looks at the first world that has changed; 1 when all are done
    static u32 key[5]; static u8 have[5]; int bw = (int)ram16(0xAF5), w = 0;
    if (bw > 4) memset(&part_back, 0xFF, sizeof part_back);
    for (; w < 5; w++) {
        u32 k = world_flags() * 31 + world_key[w] + (w == bw ? 1 + ram16(0xAF7) : 0); if (have[w] && key[w] == k) continue;
        key[w] = k; have[w] = 1; break;
    }
    if (w == 5) return 1;
    int n = 0; parts = 0; ff5_load_world(w); world_walls(w); memset(wlabel, 0, sizeof wlabel); memset(part_id, 0xFF, sizeof part_id);
    static u8 may[65536]; for (int i = 0; i < 65536; i++) may[i] = (u8)(wmay(w, i, 0) && !wall(i));
    for (int i = 0; i < 65536; i++) if (may[i] && !wlabel[i]) {
        int h = 0, t = 0; if (n < 8191) n++; wqueue[t++] = (u16)i; wlabel[i] = (u16)n;
        while (h < t) { int j = wqueue[h++]; for (int d = 0; d < 4; d++) { int q = wstep(j, d); if (may[q] && !wlabel[q]) { wlabel[q] = (u16)n; wqueue[t++] = (u16)q; } } }
    }
    for (int i = 0; i < N_EXIT; i++) {
        const NavExit *e = &nav_exit[i];
        if (e->map == w) part_of[i] = parts_at(w, e->x, e->y);
        if (e->to == w) part_to[i] = parts_at(w, e->tx, e->ty);
    }
    for (int i = 0; i < N_STEP; i++) if (nav_step[i].map == w) part_step[i] = parts_at(w, nav_step[i].x, nav_step[i].y);
    if (bw == w) part_back = parts_at(w, pram[0xAF7], pram[0xAF8]);          // where the party came in
    return 0;
}

static int cond_ok(int cond) { for (const u16 *c = &nav_cond[cond]; *c != 0xFFFF; c++) if (flag(*c & 0x7FFF) != *c >> 15) return 0; return 1; }
static int can_open(const NavExit *e, int here) {                   // all that is missing can be done on the same map
    static u8 can[2][64]; static int of = -1, from, to; static u8 seen[64];      // the marks that can be 0, that can be 1 after some doing
    if (of != e->map || memcmp(seen, marks, 64)) {
        of = e->map; memcpy(seen, marks, 64); for (int i = 0; i < 64; i++) { can[1][i] = marks[i]; can[0][i] = (u8)~marks[i]; }
        for (from = 0; from < N_SWITCH && nav_switch[from].map < of; from++) {}
        for (to = from; to < N_SWITCH && nav_switch[to].map == of; to++) {}
        for (int more = 1; more;) {
            more = 0;
            for (int i = from; i < to; i++) {
                const NavSwitch *s = &nav_switch[i]; int ok = 1;
                for (const u16 *c = &nav_cond[s->cond]; ok && *c != 0xFFFF; c++) ok = can[*c >> 15][(*c & 0x1FF) >> 3] >> (*c & 7) & 1;
                if (ok) for (int k = 0; k < s->count; k++) {
                    const u16 *f = &nav_tile[2 * (s->first + k)]; if (f[0] < 4096 || f[0] >= 8192) continue;
                    u8 *p = &can[f[1]][(f[0] & 511) >> 3]; int bit = 1 << (f[0] & 7); if (!(*p & bit)) { *p |= (u8)bit; more = 1; }
                }
            }
        }
    }
    for (const u16 *c = &nav_cond[e->map == here ? e->now : e->cond]; *c != 0xFFFF; c++) if (!(can[*c >> 15][(*c & 0x1FF) >> 3] >> (*c & 7) & 1)) return -1;
    return from < to ? 0 : -1;
}
static u16 dist[N_EXIT], sdist[N_LAND + 5 + N_PART]; // ways out still to take after this one
static void ways_open(int here) {                                    // which ways out can be used now
    static u8 done[N_EXIT]; memset(done, 0, sizeof done); wall_key = 0; memset(world_key, 0, sizeof world_key);
    for (int i = 0; i < N_EXIT; i++) {                              // of the entries for one place the first that fits is the one
        const NavExit *e = &nav_exit[i]; int ok = !done[e->group];
        for (const u16 *c = &nav_cond[e->map == here ? e->now : e->cond]; ok && *c != 0xFFFF; c++) ok = flag(*c & 0x7FFF) == *c >> 15;
        if (ok) done[e->group] = 1;
        usable[i] = ok && e->to < 512 && e->land != -1;
        if (!ok && e->map >= 5 && e->to < 512 && e->land != -1 && can_open(e, here) >= 0) usable[i] = 2;
        if (e->map < 5) { world_key[e->map] = world_key[e->map] * 31 + usable[i]; wall_key = wall_key * 31 + usable[i]; }
    }
}
static void nav_spread(int step) {
    int bw = (int)ram16(0xAF5); static u16 best[512]; for (int i = 0; i < N_EXIT; i++) dist[i] = FAR;
#define PART_MIN(P) ({ int m_ = FAR; for (int q_ = 0; q_ < 4; q_++) if ((P).p[q_] >= 0 && sdist[N_LAND + 5 + (P).p[q_]] < m_) m_ = sdist[N_LAND + 5 + (P).p[q_]]; m_; })
    for (int i = 0; i < N_LAND; i++) {
        const NavLand *l = &nav_land[i]; sdist[i] = l->map == nav_step[step].map ? APART : FAR;
        for (int k = 0; k < l->goals; k++) if (nav_link[l->first + l->exits + k] == step) sdist[i] = 0;
    }
    for (int i = 0; i < 5 + N_PART; i++) sdist[N_LAND + i] = i == nav_step[step].map ? SEA : i >= 5 && (i - 5) / W_PART == nav_step[step].map ? 3 * SEA : FAR;     // another part of the same world: better than nothing
    if (nav_step[step].map < 5) for (int q = 0; q < 4; q++) if (part_step[step].p[q] >= 0) sdist[N_LAND + 5 + part_step[step].p[q]] = 0;
    for (int more = 1, n = 0; more && n < 200; n++) {
        more = 0; for (int i = 0; i < 512; i++) best[i] = FAR;
        for (int i = 0; i < N_EXIT; i++) if (usable[i]) {
            const NavExit *e = &nav_exit[i]; int d = e->to >= 5 ? sdist[e->land < 0 ? 0 : e->land] : part_to[i].p[0] >= 0 ? PART_MIN(part_to[i]) : e->to == bw && part_back.p[0] >= 0 && e->kind != KIND_LINK ? PART_MIN(part_back) : sdist[N_LAND + e->to];
            d += usable[i] == 2 ? 3 : 1;
            if (d < dist[i]) { dist[i] = (u16)d; more = 1; }
            if (dist[i] < best[e->map]) best[e->map] = dist[i];
        }
        for (int i = 0; i < N_LAND; i++) {
            const NavLand *l = &nav_land[i]; int v = best[l->map] + APART;
            for (int k = 0; k < l->exits; k++) { int d = dist[nav_link[l->first + k]]; if (d < v) v = d; }
            if (v < sdist[i]) { sdist[i] = (u16)v; more = 1; }
        }
        for (int i = 0; i < N_EXIT; i++) if (nav_exit[i].map < 5 && usable[i]) for (int q = 0; q < 4 && part_of[i].p[q] >= 0; q++) {
            u16 *p = &sdist[N_LAND + 5 + part_of[i].p[q]]; int v = best[nav_exit[i].map] + SEA; if (dist[i] < v) v = dist[i];
            if (v < *p) { *p = (u16)v; more = 1; }
        }
        for (int i = 0; i < 5; i++) if (best[i] + SEA < sdist[N_LAND + i]) { sdist[N_LAND + i] = (u16)(best[i] + SEA); more = 1; }
    }
}

static void nav_distances(int step, int here) { ways_open(here); while (!world_parts()) {} nav_spread(step); }

// ---- walking inside a map, by the game's own rule (see tools/make_nav.py)
static u16 steps_to[4096], came[16384]; static int path_end;        // steps + 1 to every tile; the state each state was reached from
static int prop(int i, int b) { return mprop[2 * mtile[i] + b]; }
static int arrive(int i, int lv) { int a = prop(i, 0); return !(a & 4) && (a & 3) && (a & 3) != 3 ? a & 3 : lv; }
static u16 last_state[4096]; static u8 blocked[4096]; static int reach = 2;    // blocked, reach: only the test player changes them (people in the way)
static void flood(int map, int x, int y, int lv) {                  // a door takes one away: no way leads across it
    static u8 door[4096]; memset(door, 0, sizeof door);
    for (int k = 0; k < N_EXIT; k++) if (nav_exit[k].map == map && (nav_exit[k].kind == KIND_DOOR || nav_exit[k].kind == KIND_WALK && usable[k] == 1)) door[(nav_exit[k].y & 63) << 6 | (nav_exit[k].x & 63)] = 1;
    static u16 q[16384]; int h = 0, t = 0, i = (y & 63) << 6 | (x & 63);
    for (int k = 0, last = -1; k < N_SWITCH; k++) {                 // nor across a spot where something moves in the way (or out of it)
        const NavSwitch *s = &nav_switch[k]; if (s->map != map || s->group == last || !cond_ok(s->cond)) continue;
        last = s->group; if (s->talk) continue;
        for (int c = 0; c < s->count; c++) {
            int p = nav_tile[2 * (s->first + c)], v = nav_tile[2 * (s->first + c) + 1]; if (p >= 4096) break;
            if (mprop[2 * v] != mprop[2 * mtile[p]] || (mprop[2 * v + 1] ^ mprop[2 * mtile[p] + 1]) & 0x4F) { door[(s->y & 63) << 6 | (s->x & 63)] = 1; break; }
        }
    }
    for (const u16 *q = nav_mix; *q; q += 3) if (*q == map) door[q[1]] = 0;
    static u16 hop[N_HOP]; int hops = 0; for (int k = 0; k < N_HOP; k++) if (nav_hop[k].map == map && cond_ok(nav_hop[k].cond)) hop[hops++] = (u16)k;
    static const struct { signed char dx, dy, bit; } D[4] = { { 0, -1, 8 }, { 1, 0, 1 }, { 0, 1, 4 }, { -1, 0, 2 } };
    memset(steps_to, 0, sizeof steps_to); memset(came, 0xFF, sizeof came);
    if (lv < 1 || lv > 2) lv = 1;
    lv = arrive(i, lv); q[t++] = (u16)(i << 2 | lv); came[i << 2 | lv] = q[0]; steps_to[i] = 1; last_state[i] = q[0];
    while (h < t) {
        int s = q[h++], n = s >> 2, l = s & 3, a = prop(n, 0), b = prop(n, 1);
        if (door[n] && n != i) continue;
        for (int k = 0; k < hops; k++) if (nav_hop[hop[k]].from == n) {
            int j = nav_hop[hop[k]].to, z = j << 2 | arrive(j, l); if (came[z] != 0xFFFF) continue;
            came[z] = (u16)s; q[t++] = (u16)z; if (!steps_to[j]) { steps_to[j] = (u16)(steps_to[n] + 1); last_state[j] = (u16)z; }
        }
        for (int k = 0; k < 4; k++) {
            if (!(b & D[k].bit)) continue;
            int j = ((n >> 6) + D[k].dy & 63) << 6 | ((n & 63) + D[k].dx & 63), c = prop(j, 0);
            if (a & 4 ? !(c & 4 || c & 3 & l) : !(c & ((a & 3) | 4))) continue;
            int z = j << 2 | arrive(j, l);
            if (came[z] != 0xFFFF || blocked[j]) continue;
            came[z] = (u16)s; q[t++] = (u16)z;
            if (!steps_to[j]) { steps_to[j] = (u16)(steps_to[n] + 1); last_state[j] = (u16)z; }
        }
    }
}
static int walk_to(int x, int y, int r, int *end) {                 // steps to it or beside it, 0 = not on foot
    int best = 0; if (r > reach) r = reach;
    for (int dy = -r; dy <= r; dy++) for (int dx = -r; dx <= r; dx++) {
        int d = (dx < 0 ? -dx : dx) + (dy < 0 ? -dy : dy), i = (y + dy & 63) << 6 | (x + dx & 63);
        if (d > r || !steps_to[i]) continue;
        if (!best || steps_to[i] + 3 * d < best) { best = steps_to[i] + 3 * d; *end = i; }
    }
    return best;
}

static int edge_tile(void) {                                        // the nearest place where one walks off the map
    int e = -1; for (int j = 0; j < 4096; j++) if (steps_to[j] && (prop(j, 0) & 7) && !prop(j, 1) && (e < 0 || steps_to[j] < steps_to[e])) e = j;
    return e;
}

// No way to the dot yet: levers, hidden buttons, lifts and people in reach are tried out on copies of the map and the marks,
// the shortest chain first. Of everything that comes into reach the way out nearest to the goal counts (plan_exit; -1 the
// goal itself, -2 nothing). Returns the first thing to use, or -1 when that can be walked to already.
typedef struct { u8 tiles[4096], marks[64]; int x, y, lv, first; u32 look; } Try;
static int plan_exit;
static int way_plan(int map, int px, int py, int lv, int step) {
    enum { TRIES = 200 }; static Try t[TRIES]; static u16 list[96]; static u32 key; static int known = -2, known_exit;
    int n = 0, h = 0, m = 0, found = -1, best = FAR, least = FAR; u32 k = (u32)(map * 4 + 1) + (u32)step * 104729u;
    static u16 out[128]; int outs = 0, rim = -1;            // rim: the best way out over the edge of the map
    for (int i = 0; i < N_SWITCH && n < 96; i++) if (nav_switch[i].map == map) list[n++] = (u16)i;
    for (int i = 0; i < 64; i++) k = k * 31 + pram[0xA14 + i];
    for (int i = 0; i < 4096; i++) k = k * 31 + mtile[i] + (steps_to[i] ? 1000 : 0);
    if (known != -2 && k == key) { plan_exit = known_exit; return known; }
    for (int i = 0; i < N_EXIT && outs < 128; i++) if (nav_exit[i].map == map && usable[i] && nav_exit[i].kind != KIND_EDGE && dist[i] < FAR) { out[outs++] = (u16)i; if (dist[i] < least) least = dist[i]; }
    for (int i = 0; i < N_EXIT; i++) if (nav_exit[i].map == map && usable[i] == 1 && nav_exit[i].kind == KIND_EDGE && dist[i] < (rim < 0 ? FAR : dist[rim])) { rim = i; if (dist[i] < least) least = dist[i]; }
    if (nav_step[step].map == map) least = 0;
    plan_exit = -2;
    key = k; memcpy(t[0].tiles, mtile, 4096); memcpy(t[0].marks, pram + 0xA14, 64); t[0].x = px; t[0].y = py; t[0].lv = lv; t[0].first = -1; t[0].look = 0; m = 1;
    while (h < m && best > least) {
        Try *a = &t[h++]; int end; marks = a->marks; memcpy(mtile, a->tiles, 4096); flood(map, a->x, a->y, a->lv);
        if (nav_step[step].map == map && walk_to(LX(&nav_step[step]), LY(&nav_step[step]), nav_step[step].any & 2 ? 0 : 2, &end)) { best = 0; found = a->first; plan_exit = -1; }
        for (int i = 0; i < outs; i++) {
            const NavExit *e = &nav_exit[out[i]];
            if (dist[out[i]] < best && cond_ok(e->now) && walk_to(LX(e), LY(e), e->kind < KIND_TALK ? 0 : 1, &end)) { best = dist[out[i]]; found = a->first; plan_exit = out[i]; }
        }
        if (rim >= 0 && dist[rim] < best && edge_tile() >= 0) { best = dist[rim]; found = a->first; plan_exit = rim; }
        if (best <= least) break;
        int last = -1;
        for (int j = 0; j < n && m < TRIES; j++) {
            const NavSwitch *s = &nav_switch[list[j]]; if (s->group == last || !cond_ok(s->cond)) continue;
            last = s->group; if (!walk_to(LX(s), LY(s), s->talk == 1 ? 2 : 0, &end)) continue;
            Try *b = &t[m]; memcpy(b, a, sizeof *b); b->x = end & 63; b->y = end >> 6; b->lv = last_state[end] & 3; b->first = a->first < 0 ? list[j] : a->first;
            for (int c = 0; c < s->count; c++) {
                int p = nav_tile[2 * (s->first + c)], v = nav_tile[2 * (s->first + c) + 1];
                if (p < 4096) b->tiles[p] = (u8)v;
                else if (p < 8192) { p -= 4096; b->marks[p >> 3] = (u8)(b->marks[p >> 3] & ~(1 << (p & 7)) | v << (p & 7)); }
                else { b->x = v & 63; b->y = v >> 6; }
            }
            u32 look = 1; for (int i = 0; i < 4096; i++) look = look * 31 + b->tiles[i]; for (int i = 0; i < 64; i++) look = look * 31 + b->marks[i];
            look = look * 4099 + (u32)(b->y << 6 | b->x); b->look = look;
            int seen = 0; for (int i = 0; i < m && !seen; i++) seen = t[i].look == look;
            if (!seen) m++;
        }
    }
    marks = pram + 0xA14; memcpy(mtile, t[0].tiles, 4096); flood(map, px, py, lv);
    known_exit = plan_exit; return known = found;
}

static void place_name(char *o, int max, u32 m) {
    u32 a = m >= 5 && m < 512 ? g_rom[0xE9C00 + m * 26 + 2] : 0, p = rom16(0x107000 + a * 2), e = rom16(0x107002 + a * 2);
    o[0] = 0;
    if (a && e > p && e - p < 40) ff5_text(o, max, g_rom + 0x270000 + p, (int)(e - p));
}
static int wrap(int d) { return ((d + 128) & 255) - 128; }          // the shorter way round the world

static int starts(const char *s, const char *const *w) { for (; *w; w++) if (!strncmp(s, *w, strlen(*w))) return 1; return 0; }
static const char *step_says(const NavStep *g) {
    static const char *const bed[] = { "Sleep", "Rest", "Use a Tent", 0 }, *const talk[] = { "Find", "Talk", "Tell", "Visit", "See ", "Follow", "Ask", "Give", "Bring", 0 };
    return starts(g->what, bed) ? "SLEEP HERE" : !g->who ? "GO HERE" : starts(g->what, talk) ? "TALK HERE" : "PRESS A HERE";
}
static int outside(int map) {                                       // where one gets to from the world: a town, the mouth of a cave
    static u8 is[512]; static int have; if (!have) { have = 1; for (int i = 0; i < N_EXIT; i++) if (nav_exit[i].map < 5 && nav_exit[i].to >= 5 && nav_exit[i].to < 512) is[nav_exit[i].to] = 1; }
    return map < 512 && is[map];
}
static void guide_way(int map, int x, int y) {                          // map: the door number (0xAD4); below 5 a world
    static u32 key; static int have = 0, ready;
    u32 k = 0; int s = nav_step_now(); const NavStep *g = &nav_step[s];
    for (int i = 0; i < 64; i++) k = k * 31 + pram[0xA14 + i];
    for (int i = 0; i < 4 && map >= 5; i++) k = k * 31 + pram[0xAF5 + i];
    k = k * 31 + (u32)map;
    memset(&goal, 0, sizeof goal); goal.step = s; path_end = -1; goal.say = "GO HERE";
    snprintf(goal.what, sizeof goal.what, "%s", g->what);
    if (!have || k != key) { ways_open(map); key = k; have = 1; ready = 0; if (!whole) { goal.busy = 1; return; } }
    if (!ready) {
        while (!world_parts()) if (!whole) { goal.busy = 1; return; }
        nav_spread(s); ready = 1;
    }
    if (map < 5 && g->map == map && !g->x && !g->y) return;             // no place to go to: the words say what to do
    int inside = map >= 5, best = 1 << 30, pick = -1, end = -1;
    if (inside) { if (mmap != map) { strcpy(goal.where, "Reading the map..."); return; } flood(map, x, y, pram[0xBC3]); }
    else world_reach(map, x, y, pram[0xADC]);
    // Not on foot now, but on the way once a door opens or a bridge appears: known from the places one can land at on this
    // map from which both this and something that can be reached now are in reach.
    static u16 far_of[N_EXIT]; static s16 at_of[N_EXIT]; static u8 linked[N_EXIT]; int goal_linked = 0, goal_walk = inside || g->map != map || world_got(g->x, g->y);
    if (inside) {
        int edge = edge_tile();
        for (int i = 0; i < N_EXIT; i++) {
            const NavExit *e = &nav_exit[i]; int at = -1; linked[i] = 0;
            if (e->map != map) continue;
            far_of[i] = (u16)(e->kind != KIND_EDGE ? walk_to(LX(e), LY(e), e->kind < KIND_TALK ? 0 : 1, &at) : edge >= 0 ? steps_to[at = edge] : 0); at_of[i] = (s16)at;
        }
        goal_walk = g->map == map ? walk_to(LX(g), LY(g), g->any & 2 ? 0 : 2, &end) : 0;
        for (int l = 0; l < N_LAND; l++) {
            const NavLand *n = &nav_land[l]; const u16 *v = &nav_link[n->first]; int join = 0, has = 0;
            if (n->map != map) continue;
            for (int k = 0; k < n->exits; k++) join |= far_of[v[k]] > 0;
            for (int k = 0; k < n->goals; k++) has |= v[n->exits + k] == s;
            if (!join && !(has && goal_walk)) continue;
            for (int k = 0; k < n->exits; k++) linked[v[k]] = 1;
            goal_linked |= has;
        }
    }
    int docked = 0; for (int i = 192; i < 200; i++) docked |= flag(i);      // the ship waits below, where it was left
    if (g->map == map) { goal.on = 1; goal.x = inside ? LX(g) : g->x; goal.y = inside ? LY(g) : g->y; best = goal_walk ? 0 : (goal_linked ? 1 : inside ? APART : docked && !world_got(g->x, g->y) ? 100 : SEA) << 12; path_end = goal_walk ? end : -1; goal.say = step_says(g); }
    if (best) for (int i = 0; i < N_EXIT; i++) {
        const NavExit *e = &nav_exit[i]; int far, c, at = -1, ex = inside ? LX(e) : e->x, ey = inside ? LY(e) : e->y;
        if (e->map != map || !usable[i] || dist[i] >= FAR) continue;
        if (!inside) { int dx = wrap(ex - x), dy = wrap(ey - y); far = dx * dx + dy * dy; far = far > 65535 ? 4095 : far / 16; }
        else { far = far_of[i]; at = at_of[i]; if (e->kind == KIND_EDGE && at >= 0) ex = at & 63, ey = at >> 6; }
        c = dist[i] << 12 | (far > 4095 ? 4095 : far);
        if (inside && !far) c += (linked[i] ? 1 : APART) << 12;
        if (!inside && (ex || ey) && !(e->kind < 2 ? world_walk(ex, ey) : world_got(ex, ey))) c += SEA << 12;
        if (c < best) { best = c; pick = i; goal.on = 1; goal.x = ex; goal.y = ey; path_end = at; }
    }
    if (!inside && goal.on && (goal.x || goal.y) && !(pick >= 0 && nav_exit[pick].kind < 2 ? world_walk(goal.x, goal.y) : world_got(goal.x, goal.y)) && (pick < 0 || nav_exit[pick].kind != KIND_LINK) && submarine(map) >= 0)
        for (int i = 0; i < N_EXIT; i++) if (nav_exit[i].map == map && nav_exit[i].kind == KIND_LINK && usable[i] && !nav_exit[i].x && !nav_exit[i].y) pick = i;      // out of reach: under water, then
    if (!inside && goal.on && (goal.x || goal.y) && !pram[0xADC] && (pick < 0 || nav_exit[pick].kind != KIND_LINK)) {      // not on foot: the ship or bird that gets there
        static const char *const ride[8] = { "", "Board the chocobo", "Board the black chocobo", "Board the Hiryuu", "Board the submarine", "Board the ship", "Board the airship", "" };
        int got = pick >= 0 ? world_walk(goal.x, goal.y) : world_got(goal.x, goal.y), at = -1, kind = 0;
        for (int n = 0; n < 4 && got > 1; n++) {
            int s = 0; for (; s < 6; s++) { const u8 *p = pram + 0xADD + 4 * s; if (kind_at(s + 1) == got - 1 && !(p[1] & 0x80) && p[0] >> 5 == map) break; }
            if (s == 6) { at = -1; break; }
            kind = got - 1; at = pram[0xADD + 4 * s + 3] << 8 | pram[0xADD + 4 * s + 2]; got = world_got(at & 255, at >> 8);
            for (int d = 0; d < 4; d++) if (wgot[wstep(at, d)] == 1) got = 1;
        }
        if (at >= 0 && got == 1) { goal.x = at & 255; goal.y = at >> 8; goal.say = "BOARD HERE"; strcpy(goal.where, ride[kind & 7]); return; }
    }
    if (inside && goal.on && (path_end < 0 || pick >= 0 && usable[pick] == 2)) {
        int w = way_plan(map, x, y, pram[0xBC3], s);
        if (w >= 0) {
            goal.x = LX(&nav_switch[w]); goal.y = LY(&nav_switch[w]); goal.lever = 1; goal.say = nav_switch[w].who ? "TALK HERE" : nav_switch[w].talk & 1 ? "PRESS A HERE" : "STEP HERE"; walk_to(goal.x, goal.y, nav_switch[w].talk == 1 ? 2 : 0, &path_end);
            strcpy(goal.where, map == 243 ? "Press A as the bridge comes by" : nav_switch[w].who ? "Talk: this opens the way" : nav_switch[w].talk & 1 ? "Press A: this opens the way" : "Step on it to open the way"); return;
        }
        if (plan_exit >= 0) { pick = plan_exit; path_end = at_of[pick]; goal.x = LX(&nav_exit[pick]); goal.y = LY(&nav_exit[pick]); if (nav_exit[pick].kind == KIND_EDGE && path_end >= 0) goal.x = path_end & 63, goal.y = path_end >> 6; }
        else if (plan_exit == -2) goal.unsure = 1;
    }
    if (pick < 0) {
        if (!goal.on) strcpy(goal.where, "Look around here");
        if (goal.on) {
            if (inside) strcpy(goal.where, !strcmp(goal.say, "TALK HERE") ? "Talk at the red dot" : !strcmp(goal.say, "SLEEP HERE") ? "Sleep at the red dot" : !strcmp(goal.say, "PRESS A HERE") ? "Press A at the red dot" : !strcmp(goal.say, "STEP HERE") ? "Step on the red dot" : "At the red dot");
            else { const char *d = rpg_compass(wrap(goal.x - x), wrap(goal.y - y)); snprintf(goal.where, sizeof goal.where, "%s, at the red dot", d[0] ? d : "Here"); }
        }
        return;
    }
    const NavExit *e = &nav_exit[pick]; char to[40], here[40];
    place_name(to, sizeof to, e->to); place_name(here, sizeof here, (u32)map);
    if (!inside) {
        if (!e->x && !e->y) {
            int sub = submarine(map);
            if (sub >= 0 && sub != pram[0xADC]) { goal.on = 1; goal.x = pram[0xADD + 4 * sub - 2]; goal.y = pram[0xADD + 4 * sub - 1]; strcpy(goal.where, (pram[0xADD + 4 * sub - 4] >> 2 & 7) == 4 ? "Board the submarine" : "Board the airship"); goal.say = "BOARD HERE"; return; }
            int tx = 0, ty = 0, far = FAR, at = 65536;
            if (g->map == e->to) tx = g->x, ty = g->y;
            else for (int i = 0; i < N_EXIT; i++) if (nav_exit[i].map == e->to && usable[i] && dist[i] < far && (nav_exit[i].x || nav_exit[i].y)) { far = dist[i]; tx = nav_exit[i].x; ty = nav_exit[i].y; }
            if (tx || ty) at = dive_place(map, x, y, e->to, tx, ty);
            goal.say = e->to >= 3 ? "DIVE HERE" : "COME UP HERE"; goal.on = at < 65536; goal.x = at & 255; goal.y = at >> 8 & 255;
            int fly = sub >= 0 ? pram[0xADD + 4 * sub - 4] >> 2 & 7 : 4;
            strcpy(goal.where, at < 65536 ? e->to >= 3 ? "Dive at the red dot" : "Come up at the red dot" : e->to < 3 ? "Come up here: press A" : fly == 6 ? "Land on the water here" : fly == 5 ? "Dive: press A, then Down" : "Dive here: press A"); return;
        }
        const char *d = rpg_compass(wrap(goal.x - x), wrap(goal.y - y));
        snprintf(goal.where, sizeof goal.where, "%s%s%s", d[0] ? d : "Here", to[0] && e->kind != KIND_LINK ? ", " : ", at the red dot", e->kind != KIND_LINK ? to : "");
        if (text_w(&font_11, goal.where) > 176) snprintf(goal.where, sizeof goal.where, "%s", text_w(&font_11, to) <= 176 ? to : "At the red dot");
        return;
    }
    goal.leave = 1; goal.say = e->to < 5 || outside(e->to) && !outside(map) ? "LEAVE HERE" : e->who ? "TALK HERE" : e->kind == KIND_TALK ? "PRESS A HERE" : "GO HERE";
    if (e->to < 5) strcpy(goal.where, "Out to the world map");
    else if (to[0] && strcmp(to, here) && text_w(&font_11, to) <= 90) snprintf(goal.where, sizeof goal.where, "%s %s", e->who ? "Talk: to" : e->kind == KIND_TALK ? "Press A: to" : "To", to);
    else strcpy(goal.where, e->who ? "Talk at the red dot" : e->kind == KIND_TALK ? "Press A at the red dot" : "The way goes on there");
}
static void guide(int map, int x, int y) {                          // floors that come and go count as there
    u8 was[4096]; int mix = 0; for (const u16 *q = nav_mix; *q; q += 3) mix |= *q == map && mmap == map;
    if (mix) { memcpy(was, mtile, 4096); for (const u16 *q = nav_mix; *q; q += 3) if (*q == map) mtile[q[1]] = (u8)q[2]; }
    guide_way(map, x, y);
    if (mix) memcpy(mtile, was, 4096);
    if (map == 322 && !goal.busy && goal.on && !goal.leave && flag(256) + flag(257) + flag(258) && nav_step[goal.step].map == 322 && nav_step[goal.step].any & 4) { goal.unsure = 1; strcpy(goal.where, "Any three of them"); }     // still some to take
}
