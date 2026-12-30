// Final Fantasy V: what the bottom screen shows about the game. It only reads the game's memory and
// ROM and never changes either. The memory is pram[], the copy panel.h hands to a page.
typedef struct { char name[8], job[10], status[28]; int level, hp, maxhp, mp, maxmp, next, present; } Hero;
typedef struct { char name[14]; const char *kind; int count; } Item;

static u32 ram16(u32 a) { return pram[a] | pram[a + 1] << 8; }
static u32 ram24(u32 a) { return ram16(a) | (u32)pram[a + 2] << 16; }
static u32 rom16(u32 a) { return g_rom[a] | g_rom[a + 1] << 8; }

// ---- the translation's letters; some codes are two letters drawn close together
static int ff5_text(char *o, int max, const u8 *s, int len) {
    int n = 0;
    for (int i = 0; i < len; i++) {
        int c = s[i]; const char *t = ""; char one[2] = { 0, 0 };
        if (c >= 0x60 && c < 0x7A) one[0] = (char)('A' + c - 0x60);
        else if (c >= 0x7A && c < 0x94) one[0] = (char)('a' + c - 0x7A);
        else if (c >= 0x53 && c <= 0x5C) one[0] = (char)('0' + c - 0x53);
        else switch (c) {
            case 0xFF: case 0x96: t = " "; break;
            case 0x94: t = "il"; break;
            case 0x97: t = "li"; break;
            case 0x95: t = "it"; break;
            case 0x98: t = "ll"; break;
            case 0x99: t = "'"; break;
            case 0xA0: t = "/"; break;
            case 0xA2: t = "?"; break;
            case 0xA4: t = "ti"; break;
            case 0xA6: t = "Bl"; break;
            case 0xA7: t = "a"; break;
            case 0xAD: t = n ? "lt" : "It"; break;
            case 0xAE: t = "tl"; break;
            case 0xB0: t = "tt"; break;
            case 0xAF: t = "ir"; break;
            case 0xC5: t = "-"; break;
        }
        for (const char *p = one[0] ? one : t; *p && n < max - 1; p++) o[n++] = *p;
    }
    while (n && o[n - 1] == ' ') n--;
    o[n] = 0;
    return n;
}

// ---- which part of the game is running: each has its own vblank routine
enum { IN_OTHER, IN_FIELD, IN_MENU, IN_BATTLE };
static int ff5_where(void) {
    u32 v = ram24(0x1F01);
    return v == 0xC002D1 ? IN_FIELD : v == 0xC2FB0C ? IN_MENU : v == 0xC119EA ? IN_BATTLE : IN_OTHER;
}
static int ff5_started(void) {                      // a game is running (not the title or the opening)
    int n = 0;
    for (int c = 0; c < 4; c++) if (pram[0x502 + c * 80] && pram[0x502 + c * 80] < 100 && ram16(0x508 + c * 80)) n++;
    return n && ff5_where() != IN_OTHER;
}

static void ff5_hero(int c, Hero *h) {
    const u8 *p = pram + 0x500 + c * 80, *b = ff5_where() == IN_BATTLE ? pram + 0x2000 + c * 128 : p;
    memset(h, 0, sizeof *h);
    h->present = !(p[0] & 0x40) && (p[8] | p[9]);
    if (!h->present) return;
    int who = p[0] & 7;
    if (who) ff5_text(h->name, sizeof h->name, g_rom + 0x115500 + (who < 5 ? who : 0) * 6, 6);
    else { ff5_text(h->name, sizeof h->name, pram + 0x990, 6); if (!h->name[0]) strcpy(h->name, "?"); }
    ff5_text(h->job, sizeof h->job, g_rom + 0x115600 + (p[1] < 22 ? p[1] : 21) * 8, 8);
    h->level = p[2]; h->hp = b[6] | b[7] << 8; h->maxhp = b[8] | b[9] << 8; h->mp = b[10] | b[11] << 8; h->maxmp = b[12] | b[13] << 8;
    if (h->level < 99) { u32 a = 0x115000 + (u32)h->level * 3, need = rom16(a) | (u32)g_rom[a + 2] << 16, have = p[3] | p[4] << 8 | (u32)p[5] << 16; h->next = need > have ? (int)(need - have) : 0; }
    static const char *const ST[8] = { "Blind", "Zombie", "Poison", "Float", "Mini", "Toad", "Stone", "KO" };
    for (int k = 7, n = 0; k >= 0 && n < 3; k--) if (b[0x1A] >> k & 1) { if (n++) strcat(h->status, " "); strcat(h->status, ST[k]); if (k >= 6) break; }
    if (!h->status[0] && !h->hp) strcpy(h->status, "KO");
}
typedef struct { char name[16]; int hp, maxhp; } Foe;
static int ff5_foes(Foe *f) {                       // the enemies that can be seen now (0x4048: one bit each, the first on top)
    int n = 0;
    for (int k = 0; k < 8; k++) {
        const u8 *b = pram + 0x2200 + k * 128; u32 id = ram16(0x4008 + k * 2);
        if (!(pram[0x4048] & 0x80 >> k) || id >= 0x180) continue;
        ff5_text(f[n].name, sizeof f[n].name, g_rom + 0x200050 + id * 10, 10);
        f[n].hp = b[6] | b[7] << 8; f[n++].maxhp = b[8] | b[9] << 8;
    }
    return n;
}
// many weapons share a name (three kinds of "Mythril"); in the game a small picture before it tells them apart
static const char *ff5_kind(int c) {
    static const struct { u8 c; const char *n; } K[] = { {0xE3,"Sword"},{0xE7,"Knife"},{0xE8,"Spear"},{0xE9,"Axe"},{0xEA,"Katana"},{0xEB,"Rod"},{0xEC,"Staff"},
        {0xED,"Bow"},{0xEE,"Harp"},{0xEF,"Whip"},{0xF0,"Bell"},{0xF1,"Shield"},{0xF2,"Helmet"},{0xF3,"Armor"},{0xF4,"Relic"},{0xBD,"Shoes"},{0xBF,"Hammer"},
        {0xC2,"Drink"},{0xC3,"Clothes"},{0xC6,"Throw"},{0xC8,"Scroll"},{0xCC,"Gloves"} };
    for (unsigned i = 0; i < sizeof K / sizeof *K; i++) if (K[i].c == c) return K[i].n;
    return "";
}
static int ff5_items(Item *it, int max) {           // everything in the bag, in the game's order
    int n = 0;
    for (int i = 0; i < 256 && n < max; i++) {
        int id = pram[0x640 + i], k = pram[0x740 + i];
        if (!id || id == 0x80 || !k) continue;
        ff5_text(it[n].name, sizeof it[n].name, g_rom + 0x111380 + id * 9, 9);
        it[n].kind = ff5_kind(g_rom[0x111380 + id * 9]); it[n++].count = k;
    }
    return n;
}

// ---- place and map
static const char *const world_name[5] = { "Bartz's World", "Galuf's World", "Combined World", "Under the sea", "Under the sea" };
static u32 ff5_map(void) { u32 w = ram16(0xAD6); return w < 5 ? w : ram16(0xAD4); }      // C0:0683: on a world the other word can still name the last town
static void ff5_place(char *o, int max) {
    u32 m = ff5_map();
    if (m < 5) { snprintf(o, (size_t)max, "%s", world_name[m]); return; }
    u32 a = m < 512 ? g_rom[0xE9C00 + m * 26 + 2] : 0, p = rom16(0x107000 + a * 2), e = rom16(0x107002 + a * 2);
    o[0] = 0;
    if (a && e > p && e - p < 40) ff5_text(o, max, g_rom + 0x270000 + p, (int)(e - p));
}
static u8 map_sq[256][256]; static int map_world = -1;
static u32 world_flags(void) { u32 k = 7; for (int i = 24; i < 32; i++) k = k * 31 + pram[0xA34 + i]; return k; }    // the flags that change the worlds
static void ff5_load_world(int w) {                 // the ROM keeps each row packed: C0 and up repeat, 0C 1C 2C are three in a row
    static u32 key; u32 now = world_flags();
    if (w == map_world && key == now) return;
    map_world = w; key = now;
    for (int y = 0; y < 256; y++) {
        u32 x = (u32)w * 512 + (u32)y * 2, p = rom16(0xFE000 + x), o = (x < 0x800 || p >= 0x8000 ? 0x70000 : 0x80000) + p;
        for (int n = 0; n < 256;) {
            int c = g_rom[o++];
            if (c >= 0xC0) { int v = g_rom[o++]; for (int k = c - 0xBF; k > 0 && n < 256; k--) map_sq[y][n++] = (u8)v; }
            else { map_sq[y][n++] = (u8)c; if (c == 0x0C || c == 0x1C || c == 0x2C) for (int k = 1; k < 3 && n < 256; k++) map_sq[y][n++] = (u8)(c + k); }
        }
    }
    for (u32 a = rom16(0x6ABD + 2 * (u32)w); a < rom16(0x6ABF + 2 * (u32)w); a += 6) {       // C0:6A51: row, column, length, flag, tiles
        int f = g_rom[a + 3] + 0xD0 & 255; if (!(pram[0xA34 + (f >> 3)] >> (f & 7) & 1)) continue;
        for (int i = 0; i < g_rom[a + 2]; i++) map_sq[g_rom[a]][g_rom[a + 1] + i & 255] = g_rom[rom16(a + 4) + (u32)i];
    }
}
