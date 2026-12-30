// Final Fantasy V: a map of where you are with the party beside it (the enemies during a battle), where to go next, and the
// items. Names, maps, faces and tiles are read from the player's own ROM and the running game; nothing of them is in here.
#include "rpg.h"
#include <stdlib.h>
#include "info.c"
#include "guide.c"
#include "dialog.c"

const char *const panel_tabs[] = { "Map", "Items", NULL };

static volatile int reading;
static u16 vcopy[0x8000], ccopy[256];           // video memory of the last map that was on screen
static int sky_map = -1, sky_tile, glass;       // the third layer when it is what one sees far below or behind; the second one is half see-through
static volatile int vmap = -1, vserial;         // the map it shows (0-4 a world) and a count of copies
static int near_view = 1, item_page;

void panel_tick(void) {
    static int wait, seen, age; static u32 last = 0xFFFF;
    const u8 *r = S.ram; u32 v = r[0x1F01] | r[0x1F02] << 8 | (u32)r[0x1F03] << 16, m = r[0xAD6] | r[0xAD7] << 8; if (m >= 5) m = r[0xAD4] | r[0xAD5] << 8;
    int dark = P.forcedBlank || P.brightness < 8;
    if (m != last) {                                                            // the number changes before the screen gets dark and the new map is
        int other = 0; for (int i = 0; i < 4096; i++) other += mtile[i] != r[0x10000 + i];      // loaded: until then everything belongs to the old one.
        seen = dark || last == 0xFFFF || other > 1000; last = m; wait = age = 0;                // Both at once: a loaded save, nothing to wait for
    }
    if (dark) seen = 1;
    if (++age > 90) seen = 1;
    if (v != 0xC002D1 || dark || m >= 512 || (m < 5) != (P.mode == 7)) { wait = 0; return; }
    if (!seen || ++wait < 4 || wait % 48 != 4 || reading) return;
    int same = vmap == (int)m && wait > 52 && !memcmp(ccopy, P.cgram, sizeof ccopy) && (m < 5 || !memcmp(mtile, r + 0x10000, sizeof mtile)); if (same) return;       // nothing new to draw
    sky_map = P.layer[2].mainScreenEnabled && !P.mathEnabled[2] ? P.bgLayer[2].tilemapAdr : -1; sky_tile = P.bgLayer[2].tileAdr; glass = P.mathEnabled[1] && P.halfColor && P.addSubscreen;
    if (m >= 5) { memcpy(mtile, r + 0x10000, sizeof mtile); memcpy(mprop, r + 0x1186, sizeof mprop); memcpy(mquart, r + 0x16E22, sizeof mquart); mmap = (int)m; }
    memcpy(vcopy, P.vram, sizeof vcopy); memcpy(ccopy, P.cgram, sizeof ccopy); vmap = (int)m; vserial++;
}
void game_where(char *out, int size) {          // for the timings in log.txt
    u32 v = S.ram[0x1F01] | S.ram[0x1F02] << 8 | (u32)S.ram[0x1F03] << 16;
    if (v == 0xC119EA) snprintf(out, (size_t)size, "battle");
    else if (v == 0xC2FB0C) snprintf(out, (size_t)size, "menu");
    else snprintf(out, (size_t)size, "map %d", S.ram[0xAD4] | S.ram[0xAD5] << 8);
}
static void title(const char *place) { char s[20]; snprintf(s, sizeof s, "%lu gil", (unsigned long)ram24(0x947)); rpg_title(place, s); }

// ------------------------------------------------------------------ party
static const u16 *face(int who, int job) {      // the head of the battle figure, 16 x 16, twice as big
    static u16 pic[4][1024]; static int have[4] = { -1, -1, -1, -1 };
    int n = who * 22 + job, s = who > 3 ? 2 : who;                  // Krile takes Galuf's place
    if (who == 2 && job == 20) n++;
    if (have[s] == n) return pic[s];
    for (int y = 0; y < 16; y++) for (int x = 0; x < 16; x++) {
        const u8 *p = &g_rom[0x120000 + 0x600 * n + 32 * (y / 8 * 2 + x / 8) + y % 8 * 2]; int b = 7 - x % 8;
        int c = (p[0] >> b & 1) | (p[1] >> b & 1) << 1 | (p[16] >> b & 1) << 2 | (p[17] >> b & 1) << 3;
        u16 col = c ? snes_rgb((int)rom16(0x14A3C0 + 32 * (u32)n + 2 * (u32)c)) : rgb(30, 38, 78);
        for (int k = 0; k < 4; k++) pic[s][(2 * y + (k >> 1)) * 32 + 2 * x + (k & 1)] = col;
    }
    have[s] = n;
    return pic[s];
}
static void party(void) {
    static Hero h[4]; RpgMember m[4]; int n = 0;
    for (int c = 0; c < 4; c++) {
        ff5_hero(c, &h[n]);
        if (!h[n].present) continue;
        int who = pram[0x500 + c * 80] & 7, job = pram[0x501 + c * 80];
        m[n] = (RpgMember){ h[n].name, h[n].level, h[n].hp, h[n].maxhp, h[n].mp, h[n].maxmp, h[n].status, face(who > 4 ? 0 : who, job > 21 ? 21 : job), 32, 32 };
        n++;
    }
    rpg_party(m, n);
}
static void enemies(void) {
    static Foe f[8]; RpgEnemy e[8]; int n = ff5_foes(f);
    for (int i = 0; i < n; i++) e[i] = (RpgEnemy){ f[i].name, f[i].hp, f[i].maxhp };
    rpg_enemies(e, n);
}

// ------------------------------------------------------------------ the map: while the next one is loaded the last picture stays, without marks
static u16 last_map[RPG_MW * RPG_MH]; static int have_last;
static void keep_map(void) { for (int x = 0; x < RPG_MW; x++) for (int y = 0; y < RPG_MH; y++) last_map[x * RPG_MH + y] = bfb[x * 240 + 239 - RPG_MY - y]; have_last = 1; }
static void old_map(void) {
    if (!have_last) { text_c(&font_14, RPG_MW / 2, 90, "Reading the map...", RPG_GREY); return; }
    for (int x = 0; x < RPG_MW; x++) for (int y = 0; y < RPG_MH; y++) bfb[x * 240 + 239 - RPG_MY - y] = last_map[x * RPG_MH + y];
}

// ------------------------------------------------------------------ the world
static u16 quarter[192][4];                                         // colour of each quarter of a tile
static void world_colours(int w) {
    static int done = -1; if (done == vserial || vmap != w) return;
    static const u8 set[5] = { 0, 1, 0, 2, 2 }; static u16 avg[256];
    for (int t = 0; t < 256; t++) {
        int r = 0, g = 0, b = 0;
        for (int i = 0; i < 64; i += 3) { int c = ccopy[vcopy[t * 64 + i] >> 8]; r += c & 31; g += c >> 5 & 31; b += c >> 10 & 31; }
        avg[t] = rgb(r * 255 / (31 * 22), g * 255 / (31 * 22), b * 255 / (31 * 22));
    }
    for (int t = 0; t < 192; t++) for (int q = 0; q < 4; q++) quarter[t][q] = avg[g_rom[0xFF0C0 + 0x300 * set[w] + 0xC0 * q + t]];
    done = vserial;
}
static void world_map(int w, int px, int py) {
    int h = RPG_MH, gx = px, gy = py; char s[40];
    ff5_place(s, sizeof s); title(s);
    rpg_area(h);
    if (vmap != w) { old_map(); return; }
    ff5_load_world(w); world_colours(w);
    if (goal.on) { gx = px + wrap(goal.x - px); gy = py + wrap(goal.y - py); }
    static const u8 z[6][2] = { { 4, 1 }, { 3, 1 }, { 2, 1 }, { 3, 2 }, { 1, 1 }, { 3, 4 } }; int k = 0;
    RpgView v;
    if (near_view) while (k < 5 && ((abs(gx - px) + 6) * z[k][0] / z[k][1] > RPG_MW - 10 || (abs(gy - py) + 8) * z[k][0] / z[k][1] > h - 10)) k++;
    v.num = z[k][0]; v.den = z[k][1];
    if (near_view) { v.x0 = (px + gx) / 2 - RPG_MW * v.den / v.num / 2; v.y0 = (py + gy) / 2 - h * v.den / v.num / 2; }
    else { v.num = h; v.den = 256; v.x0 = -(RPG_MW * 256 / h - 256) / 2; v.y0 = 0; }
    for (int x = 0; x < RPG_MW; x++) {
        int fx = x * v.den * 2 / v.num, tx = v.x0 + (fx >> 1);
        if (!near_view && (tx < 0 || tx > 255)) continue;
        u16 *o = &bfb[x * 240 + 239 - RPG_MY];
        for (int y = 0; y < h; y++) { int fy = y * v.den * 2 / v.num; o[-y] = quarter[map_sq[(v.y0 + (fy >> 1)) & 255][tx & 255] % 192][(fy & 1) << 1 | (fx & 1)]; }
    }
    #define VX(X) (rpg_vx(v, v.x0 + (((X) - v.x0) & 255)) + half)
    #define VY(Y) (rpg_vy(v, v.y0 + (((Y) - v.y0) & 255)) + half)
    int half = v.num / v.den / 2;
    keep_map();
    rpg_you(near_view ? rpg_vx(v, px) + half : VX(px), near_view ? rpg_vy(v, py) + half : VY(py));
    if (goal.on) rpg_goal(near_view ? rpg_vx(v, gx) + half : VX(goal.x), near_view ? rpg_vy(v, gy) + half : VY(goal.y), goal.say);
}

// ------------------------------------------------------------------ inside
enum { BIG = 12 };                                                  // a tile is up to 12 points wide
static u16 mini[256][BIG * BIG]; static u8 have[256], front[256]; static int mini_size, mini_serial = -1;     // every tile, small; 0 = see-through
static int tile_point(int id, int sx, int sy) {                     // its colour there, -1 = see-through
    int q = (sy >> 3) << 1 | sx >> 3, e = mquart[0x200 * q + 2 * id] | mquart[0x200 * q + 2 * id + 1] << 8, fx = e & 0x4000 ? sx & 7 : 7 - (sx & 7), fy = e & 0x8000 ? 7 - (sy & 7) : sy & 7;
    const u16 *t = &vcopy[((e & 0x3FF) * 16 + fy) & 0x7FFF];
    int c = (t[0] >> fx & 1) | (t[0] >> (fx + 8) & 1) << 1 | (t[8] >> fx & 1) << 2 | (t[8] >> (fx + 8) & 1) << 3;
    return c ? ccopy[(e >> 10 & 7) << 4 | c] : -1;
}
static const u16 *tile_small(int id, int n) {                       // n x n points
    if (mini_serial != vserial || mini_size != n) { memset(have, 0, sizeof have); mini_size = n; mini_serial = vserial; }
    if (!have[id]) { front[id] = 0; for (int q = 0; q < 4; q++) front[id] |= (u8)((mquart[0x200 * q + 2 * id + 1] >> 5 & 1) << q); }      // which quarters are drawn over the other layer
    if (!have[id]) for (int y = 0; y < n; y++) for (int x = 0; x < n; x++) {
        int r = 0, g = 0, b = 0, m = 0; have[id] = 1;
        for (int k = 0; k < 4; k++) {
            int c = tile_point(id, (x * 32 + 16 + (k & 1 ? 8 : -8)) / (2 * n) & 15, (y * 32 + 16 + (k >> 1 ? 8 : -8)) / (2 * n) & 15);
            if (c >= 0) r += c & 31, g += c >> 5 & 31, b += c >> 10 & 31, m++;
        }
        mini[id][y * n + x] = m > 1 ? rgb(r * 8 / m, g * 8 / m, b * 8 / m) | 0x20 : 0;
    }
    return mini[id];
}
static int tone(int id) {                                           // -2 see-through, -1 a picture, else the one colour it has all over
    int first = -3;
    for (int k = 0; k < 64; k++) { int c = tile_point(id, (k & 7) * 2 + (k >> 3 & 1), (k >> 3) * 2 + (k & 1)); if (c < 0) c = -2; if (first == -3) first = c; if (c != first) return -1; }
    return first;
}
static u16 sky(void) {                                              // the middle colour of the third layer
    int r = 0, g = 0, b = 0, n = 0;
    for (int i = 0; i < 1024; i += 3) {
        int e = vcopy[(sky_map + i) & 0x7FFF], t = vcopy[(sky_tile + (e & 1023) * 8 + i % 8) & 0x7FFF]; if (e & 0x2000) continue;
        for (int x = 0; x < 8; x += 2) { int c = (t >> x & 1) | (t >> (x + 8) & 1) << 1; if (c) { c = ccopy[(e >> 10 & 7) * 4 + c]; r += c & 31; g += c >> 5 & 31; b += c >> 10 & 31; n++; } }
    }
    return n > 200 ? rgb(r * 8 / n, g * 8 / n, b * 8 / n) : 0;
}
// The place the party is in: all that is joined to the ground it stands on, without the empty filling in between, and the place
// the red dot is in. Other rooms that share the same map are left out. Returns the colour of the filling.
static u8 in[4096]; static int box[4];                              // box: x0, y0, x1, y1 around it
static u16 room(int map, int px, int py, int back) {
    static u16 q[4096], fill_c; static u8 none[4096]; static int of = -1, at_map = -1; int here = py << 6 | px, there = goal.on ? (goal.y & 63) << 6 | (goal.x & 63) : here;
    if (of == vserial && at_map == map && in[here] && in[there]) return fill_c;
    if (of != vserial || at_map != map) {
        static s16 t[256], count[256]; for (int i = 0; i < 256; i++) t[i] = (s16)tone(i);
        int most = 0; fill_c = 0; memset(count, 0, sizeof count);
        for (int i = 0; i < 4096; i++) {
            int id = mtile[i], c = t[id], hole = 0; if (c == -2) { id = mtile[0x1000 + i]; c = back ? t[id] : -2; if (c == -2) c = ccopy[0], hole = 1; }
            none[i] = c >= 0 && (hole || ((c & 31) < 7 && (c >> 5 & 31) < 7 && (c >> 10 & 31) < 7));
            if (none[i] && ++count[id] > most) { most = count[id]; fill_c = !hole ? snes_rgb(c) : sky_map >= 0 ? sky() : 0; }
        }
        of = vserial; at_map = map;
    }
    memset(in, 0, sizeof in);
    for (int from = 0; from < 2; from++) {
        int n = 0, i = from ? there : here; if (in[i]) continue;
        in[i] = 1; q[n++] = (u16)i;
        for (int h = 0; h < n; h++) for (int k = 0; k < 9; k++) {
            int x = (q[h] & 63) + k % 3 - 1, y = (q[h] >> 6) + k / 3 - 1; i = y << 6 | x;
            if ((unsigned)x > 63 || (unsigned)y > 63 || in[i] || none[i]) continue;
            in[i] = 1; q[n++] = (u16)i;
        }
    }
    box[0] = box[1] = 63; box[2] = box[3] = 0;
    for (int i = 0; i < 4096; i++) if (in[i] && (!none[i] || i == here || i == there)) {
        int x = i & 63, y = i >> 6; if (x < box[0]) box[0] = x; if (x > box[2]) box[2] = x; if (y < box[1]) box[1] = y; if (y > box[3]) box[3] = y;
    }
    return fill_c;
}
static int view_from(int lo, int hi, int me, int to, int size, int rim) {       // where the view starts: all of it in the middle, or the party, with the goal
    if (hi - lo <= size) return (lo + hi - size) / 2;
    int a = me - size / 2; if (to < a + rim) a = to - rim; if (to > a + size - rim) a = to - size + rim;
    return a < lo ? lo : a > hi - size ? hi - size : a;
}
static void inside_map(int map, int px, int py) {
    static char last[40]; static int last_world = -1; char s[40], t[88]; int w = (int)ram16(0xAF5);
    ff5_place(s, sizeof s);                                         // a floor ("2F") or no name at all: the last real name leads
    if (w != last_world) { last[0] = 0; last_world = w; }
    int small = !s[0] || (strlen(s) < 4 && strpbrk(s, "0123456789"));
    if (!small) strcpy(last, s);
    snprintf(t, sizeof t, "%s%s%s", last, small && last[0] && s[0] ? ", " : "", small ? s : "");
    title(t[0] ? t : w < 5 ? world_name[w] : "");
    rpg_area(RPG_MH);
    if (vmap != map || mmap != map) { old_map(); return; }
    int back = rom16(0xE9C00 + 26 * (u32)map + 13) >> 2 & 0x3FF; u16 empty = room(map, px, py, back);
    int bw = box[2] - box[0] + 1, bh = box[3] - box[1] + 1, n = BIG, gx = goal.on ? goal.x : px, gy = goal.on ? goal.y : py;
    while (n > 6 && (bw * n > RPG_MW || bh * n > RPG_MH)) n--;      // the whole place if that is not too small, else the party and the goal
    while (n > 4 && ((bw * n > RPG_MW && (abs(gx - px) + 4) * n > RPG_MW) || (bh * n > RPG_MH && (abs(gy - py) + 4) * n > RPG_MH))) n--;
    if (!near_view) n = 3;
    int x0 = view_from(box[0] * n, (box[2] + 1) * n, px * n + n / 2, gx * n + n / 2, RPG_MW, 2 * n), y0 = view_from(box[1] * n, (box[3] + 1) * n, py * n + n / 2, gy * n + n / 2, RPG_MH, 2 * n);
    for (int x = 0; x < RPG_MW; x++) {
        int mx = x0 + x, tx = mx < 0 ? -1 : mx / n, dx = mx - tx * n;
        u16 *o = &bfb[x * 240 + 239 - RPG_MY];
        for (int y = 0; y < RPG_MH; y++) {
            int my = y0 + y, ty = my < 0 ? -1 : my / n, i = ty << 6 | tx; u16 c = 0;
            if (tx >= 0 && ty >= 0 && tx < 64 && ty < 64 && in[i]) {
                int p = (my - ty * n) * n + dx;
                int a = mtile[i], b = mtile[0x1000 + i], q = 1 << ((my - ty * n) * 2 / n * 2 + dx * 2 / n);
                c = tile_small(a, n)[p];
                if (back && (!c || !(front[a] & q))) {              // water and the like can lie over the ground
                    u16 d = tile_small(b, n)[p];
                    if (!c) c = d; else if (d && front[b] & q) c = glass ? (u16)(((c & 0xF7DE) >> 1) + ((d & 0xF7DE) >> 1) | 0x20) : d;
                }
            }
            o[-y] = c ? c : empty;
        }
    }
    keep_map();
    #define IX(X) ((X) * n + n / 2 - x0)
    #define IY(Y) (RPG_MY + (Y) * n + n / 2 - y0)
    rpg_you(IX(px), IY(py));
    if (goal.on) rpg_goal(IX(goal.x), IY(goal.y), goal.say);
}

// ------------------------------------------------------------------ items
static void items(void) {
    static Item it[256]; static const char *nm[256], *kind[256]; static int count[256]; char s[40];
    int n = ff5_items(it, 256);
    for (int i = 0; i < n; i++) { nm[i] = it[i].name; kind[i] = strstr(it[i].name, it[i].kind) ? "" : it[i].kind; count[i] = it[i].count; }
    u32 t = (ram16(0x94A) | ram16(0x94C) << 16) / 3600;
    snprintf(s, sizeof s, "Items   (time %lu:%02lu)", (unsigned long)(t / 60), (unsigned long)(t % 60)); title(s);
    item_page %= rpg_list(nm, kind, count, n, item_page, "No items");
}

void panel_draw(int tab) {
    reading = 1; __sync_synchronize();
    int map = (int)ff5_map();
    if (!ff5_started()) text_c(&font_14, 160, 100, "Start or load a game first.", RPG_GREY);
    else if (tab == 1) items();
    else {
        party();
        if (ff5_where() == IN_BATTLE) { title("Battle"); enemies(); }
        else {
            static int shown = -1; int ready = vmap == map && (map < 5 || mmap == map), px = pram[0xAD8], py = pram[0xAD9];
            whole = 0;
            if (!ready || shown != map) {                           // the map first, then the search, a piece with every draw
                memset(&goal, 0, sizeof goal); snprintf(goal.what, sizeof goal.what, "%s", nav_step[nav_step_now()].what);
                if (ready) { shown = map; panel_again = 1; } else shown = -1;
            } else {
                typeof(goal) was = goal; guide(map, px, py);
                if (goal.busy) { panel_again = 1; if (!strcmp(was.what, goal.what)) { was.busy = 1; goal = was; } }
                if (goal.unsure) { goal.on = 0; if (strstr(goal.where, "red dot")) goal.where[0] = 0; }        // not sure: only what to do next
            }
            if (map < 5) world_map(map, px, py); else inside_map(map, px & 63, py & 63);
            rpg_next(goal.what, goal.where);
        }
    }
    __sync_synchronize(); reading = 0;
}
int panel_tap(int tab, int x, int y) {
    (void)y;
    if (tab == 0 && x < RPG_MW) near_view ^= 1;
    if (tab == 1) item_page++;
    return 1;
}
