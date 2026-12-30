// Final Fantasy V: is dialogue on the screen? All text on the field is shown by one routine at C0:83AE, and
// by two more that end in a yes/no question (C0:BB4C the inn, C0:C2B0 events). Where the main program is
// inside them can be read off its stack: a JSR leaves the address of its last byte there.
#include "snes.h"

static const u16 CALLER[] = { 0x0E5B, 0x0E76, 0x0EB4, 0x0EC3, 0xBC1C, 0xBC35, 0xC754, 0xC7C4 };   // who calls C0:83AE
static const u16 TEXT[] = { 0xBB59, 0xBB5C, 0xBB67, 0xBB6E, 0xBB71, 0xBB7F, 0xBB87,                // the questions' text
                            0xC2CF, 0xC2D2, 0xC2DD, 0xC2E4, 0xC2E7, 0xC2F5, 0xC2FD };
static const u16 ASK[] = { 0xBB9B, 0xBB9E, 0xBBA1, 0xBBA9, 0xBBE0, 0xBBE3, 0xC302, 0xC30A, 0xC341, 0xC344 };   // yes or no
static int in_list(u32 r, const u16 *l, unsigned n) { for (unsigned i = 0; i < n; i++) if (l[i] == r) return 1; return 0; }

// 0 no dialogue, 1 text is being written or closed, or an event moves people about, 2 it waits for a button, -1 a question waits for an answer
int game_talk(void) {
    u32 v = S.ram[0x1F01] | S.ram[0x1F02] << 8 | (u32)S.ram[0x1F03] << 16;      // each part of the game has its own vblank routine
    if (v == 0xC119EA || v == 0xC2FB0C) return -1;                              // battle, menus and shops, a name to enter
    for (u32 p = (C.sp & 0x1FFF) + 1, e = p + 40; v == 0xC002D1 && p < e && p < 0x1FFD; p++) {
        u32 r = S.ram[p] | S.ram[p + 1] << 8;
        if (r >= 0x83B0 && r < 0x8401 && in_list(S.ram[p + 2] | S.ram[p + 3] << 8, CALLER, sizeof CALLER / 2)) return r == 0x83E2 ? 2 : 1;
        if (r == 0xBB82 || r == 0xC2F8) return 2;
        if (r == 0x927A) return talk_skip ? 2 : 0;                              // the name of the place; any button closes it
        if (in_list(r, TEXT, sizeof TEXT / 2)) return 1;
        if (in_list(r, ASK, sizeof ASK / 2)) return -1;
    }
    return S.ram[0xB57] == 1;                                                   // an event is running
}
