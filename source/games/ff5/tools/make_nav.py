#!/usr/bin/env python3
"""make_nav.py ROM guide.txt nav.h: finds, in the player's own ROM, how the maps are connected, and writes that with the
lines of the guide. Run by the build; nav.h is never committed. tests/guide/ checks the way from each goal to the next.

A way out ("exit") is a door, or a place where walking starts an event that ends on another map. For each exit it is worked
out by walking (as the game does it, see walk) which exits and goals can be reached from where it lands."""
import sys, os, collections, re
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import maps
from maps import w

WORLD = 5                                       # maps below this number are the world maps
TEMP = {176, 177, 178} | set(range(192, 200)) | set(range(256, 272)) | set(range(508, 512))      # marks that only live for a moment

# ------------------------------------------------------------------ what the ROM says
class Event(int): how = 0                        # 2: only when the party faces one way, 3: only when A is pressed
def conditions(a, end):
    """a script: [(flags (n, set) or None when something else is asked for, event)]"""
    out = []; cur = []; other = False; how = 0
    size = {0xFE: 2, 0xFD: 2, 0xFC: 2, 0xFB: 2, 0xFA: 4, 0xF9: 5, 0xF8: 4, 0xF7: 2, 0xF6: 1, 0xF5: 4}
    while a < end:
        c = maps.raw[a]
        if c == 0xFF: e = Event(w(a + 1)); e.how = how; out.append((None if other else cur, e)); cur = []; other = False; how = 0; a += 3; continue
        if c not in size: break
        if c in (0xFE, 0xFD): cur.append((maps.raw[a + 1], c == 0xFE))
        elif c in (0xFC, 0xFB): cur.append((256 + maps.raw[a + 1], c == 0xFC))
        elif c not in (0xF7, 0xF6): other = True
        else: how = max(how, 3 if c == 0xF6 else 2)
        a += size[c]
    return out
def group(m): return w(0xE9C00 + 26 * m) & 0xFFF if m >= WORLD else m      # some maps share the triggers and people of another
def triggers(m):
    g = group(m); p = 0x18E080
    for a in range(0xE2400 + w(0xE2400 + 2 * g), 0xE2400 + w(0xE2402 + 2 * g), 4):
        i = w(a + 2); yield maps.raw[a], maps.raw[a + 1], conditions(p + w(p + 2 * i), p + w(p + 2 * i + 2))
def people(m):
    g = group(m); p = 0xE0000
    for a in range(0xE59C0 + w(0xE59C0 + 2 * g), 0xE59C0 + w(0xE59C2 + 2 * g) - 6, 7):
        i = w(a) & 0x3FFF; yield maps.raw[a + 3] & 63, maps.raw[a + 4] & 63, conditions(p + w(p + 2 * i), p + w(p + 2 * i + 2))
def doors(m):
    for a in range(0xE36C0 + w(0xE36C0 + 2 * m), 0xE36C0 + w(0xE36C2 + 2 * m), 6):
        yield (maps.raw[a], maps.raw[a + 1]) + place(w(a + 2) & 0x3FF, maps.raw[a + 4], maps.raw[a + 5])
def always(script):
    """stepping there takes one away whatever the story says (a hole, a lift)"""
    s = [(c, e) for c, e in script if c is not None]
    return bool(s) and s[-1][0] == [] and all(e and event_end(e)[0] and not event_end(e)[1] for c, e in s)
def place(m, x, y): return (m, x, y) if m < WORLD else (m, x & 63, y & 63)
ACTS = {}; WHEN = {}; MIX = {}; DOCK = []; HARD = set()
def act_tiles(k):
    d = {}
    for e in ACTS[k]: d.update({(ty & 63) << 6 | tx & 63: v for c, tx, ty, v in changed(e, k[0])})
    return sorted(d.items())
MARKS = {}; CLEARS = {}; TILES = {}; AFTER = {}; AWAY = {}      # AFTER: tiles an event changes on the map it leads to (AWAY)
def changed(ev, m): return TILES.get(ev, []) + (AFTER.get(ev, []) if AWAY.get(ev) == m else [])
def event_marks(n):
    if n not in MARKS: event_end(n)
    return MARKS[n]
def event_end(n, depth=0, top=None):
    """(where the event leaves the party or None, whether it asks something)"""
    a = int.from_bytes(maps.raw[0x83320 + 3 * n:0x83323 + 3 * n], 'little') & 0x3FFFFF; to = None; ask = False; top = n if top is None else top; marks = MARKS.setdefault(top, set()); clears = CLEARS.setdefault(top, set())
    if not depth: F4AT.clear(); moves(n)
    far = 0
    for _ in range(3000):
        if a > 0x27FFF0: break
        c = maps.raw[a]
        if c == 0xFF or c == 0xE7: break
        if c < 0x80: a += 1; continue
        if c == 0xCD and depth < 6:
            t, q = event_end(w(a + 1), depth + 1, top); to = t or to; ask |= q
        if c in (0xE0, 0xE1, 0xE3): to = place(w(a + 1) & 0x3FF, maps.raw[a + 3], maps.raw[a + 4]); AFTER[top] = []; AWAY[top] = to[0]; far = a + 6
        if c == 0xF0: ask = True
        if c in (0xA2, 0xA4): marks.add(maps.raw[a + 1] + (256 if c == 0xA4 else 0))
        if c in (0xA3, 0xA5): clears.add(maps.raw[a + 1] + (256 if c == 0xA5 else 0))
        if c in (0xF3, 0xF4) and maps.raw[a + 1] < 0x40:        # new tiles: x, y, size, numbers; F4 counts from the party
            r = maps.raw[a + 1:a + 4]; ox, oy = F4AT.get(a, (0, 0)) if c == 0xF4 else (0, 0); wd = (r[2] & 15) + 1
            for k in range(wd * ((r[2] >> 4) + 1)): (AFTER if top in AWAY else TILES).setdefault(top, []).append((c, r[0] + ox + k % wd, r[1] + oy + k // wd, maps.raw[a + 4 + k]))
        a += length(a)
    if far:                                     # the steps the party takes there by itself
        q = moves(n, start=far)
        if q and to[0] >= WORLD: to = (to[0], to[1] + q[0] & 63, to[2] + q[1] & 63)
    return to, ask

F4AT = {}                                       # where the party stands, from the start of the event, when it changes tiles
def moves(n, depth=0, bx=0, by=0, start=None):
    """how far the event n walks the party on the same map (None: it leaves the map): planks, rafts, lifts, holes"""
    r = maps.raw; a = int.from_bytes(r[0x83320 + 3 * n:0x83323 + 3 * n], 'little') & 0x3FFFFF; dx = dy = 0; rep = []; far = 1; a = start or a
    for _ in range(2000):
        c = r[a]
        if c == 0xFF: break
        if c == 6: far = 2; a += 1; continue                    # a jump: the next step is two tiles
        if c < 0x80:
            k = far; far = 1
            for e, t in rep:
                if a < e: k *= t
            if 1 <= c <= 4: dx += (0, 1, 0, -1)[c - 1] * k; dy += (-1, 0, 1, 0)[c - 1] * k
            a += 1; continue
        if c in (0xE0, 0xE1, 0xE3): return None
        if c == 0xF4: F4AT[a] = (bx + dx, by + dy)
        if c in (0xCE, 0xCF): rep.append((a + 3 + r[a + 2], r[a + 1]))      # CE times, bytes: again and again
        if c == 0xCD and depth < 6:
            q = moves(w(a + 1), depth + 1, bx + dx, by + dy)
            if q is None: return None
            dx += q[0]; dy += q[1]
        a += length(a)
    return dx, dy
def length(a):
    c = maps.raw[a]
    if c in (0xF3, 0xF4): return 4 + ((maps.raw[a + 3] & 15) + 1) * ((maps.raw[a + 3] >> 4) + 1)
    if c in (0xE0, 0xE1, 0xE3): return 6
    if c == 0xD2: return 5
    if c in (0xD1, 0xD3, 0xD4, 0xD5, 0xD6, 0xD7, 0xDA, 0xDD): return 4
    if c in (0xBA, 0xBB, 0xBC, 0xBD, 0xC8, 0xC9, 0xCA, 0xCB, 0xCD, 0xCE, 0xCF, 0xD0, 0xD8, 0xD9, 0xE2, 0xE8, 0xF0): return 3
    return 1 if c in (0xE4, 0xE5, 0xE6, 0xEA, 0xEB, 0xDB) else 2
HOPS = {}
def hops(m, plain=False):
    if plain: HOPS.pop(m, None)
    if m not in HOPS:
        HOPS[m] = []
        for x, y, script in triggers(m):
            for cond, ev in script:
                q = moves(ev) if ev and cond is not None else None
                if q and q != (0, 0) and not (plain and event_marks(ev) is not None and TILES.get(ev)): HOPS[m].append((x & 63, y & 63, x + q[0] & 63, y + q[1] & 63, cond))
    return HOPS[m]

# ------------------------------------------------------------------ walking
STEP = ((0, -1, 8), (1, 0, 1), (0, 1, 4), (-1, 0, 2))
def walk(m, x, y, level=1, around=False, new=()):
    """walk, and what events along the way open: their tiles are put in and it is tried again"""
    t, p = maps.tiles(m)
    if len(t) < 4096: return set()
    if m not in CHANGES:
        CHANGES[m] = []
        for it in (triggers(m), people(m)):
            for ex, ey, script in it:
                for cond, ev in script:
                    if ev: event_end(ev)
                    if ev and changed(ev, m): CHANGES[m].append((ey * 64 + ex & 4095, [((ty + (ey if c == 0xF4 else 0) & 63) << 6 | (tx + (ex if c == 0xF4 else 0) & 63), v) for c, tx, ty, v in changed(ev, m)]))
        for k in ACTS:
            if k[0] == m: CHANGES[m].append((k[2] * 64 + k[1], act_tiles(k)))
    if m in MIX:
        t = bytearray(t)
        for i, v in MIX[m].items(): t[i] = v
    if new:
        t = bytearray(t)
        for c, tx, ty, v in new: t[(ty + (y if c == 0xF4 else 0) & 63) << 6 | (tx + (x if c == 0xF4 else 0) & 63)] = v
    seen = flood(m, t, p, x, y, level, around); left = CHANGES[m]
    while left:
        now = [c for c in left if any(j in seen for j in near(c[0]))]
        if not now: break
        left = [c for c in left if c not in now]; t = bytearray(t); more = False
        for c in now:
            for i, v in c[1]: more |= t[i] != v and p[2 * v] & 7 != 0; t[i] = v if p[2 * v] & 7 else t[i]
        if more: seen |= flood(m, t, p, x, y, level, around)
    return seen
CHANGES = {}; EDGE = {}
def flood(m, t, p, x, y, level, around):
    """every place that can be reached inside map m from x, y. The game's rule (C0:1638): the tile under the party says which
    ways it may leave (bits 0-3 of the second byte), the next tile must share a level with it (bits 0-1 of the first byte;
    bit 2: a bridge over the other level, passed on the level one came with)."""
    def arrive(i, lv):
        a = p[2 * t[i]]; return a & 3 if not a & 4 and a & 3 and a & 3 != 3 else lv
    i = (y & 63) * 64 + (x & 63); start = near(i) if around else (i,)
    todo = [(k, arrive(k, level)) for k in start if k == i or p[2 * t[k]] & 7]; seen = set(todo)
    while todo:
        i, lv = todo.pop()
        if i in DOORS[m] and i not in start: continue           # a door takes one away: no way leads across it
        a, b = p[2 * t[i]], p[2 * t[i] + 1]
        for hx, hy, tx, ty, cond in hops(m):
            if hy * 64 + hx == i:
                s = (ty * 64 + tx, arrive(ty * 64 + tx, lv))
                if s not in seen: seen.add(s); todo.append(s)
        for dx, dy, bit in STEP:
            if not b & bit: continue
            j = ((i >> 6) + dy & 63) << 6 | ((i & 63) + dx & 63); c = p[2 * t[j]]
            if a & 4: ok = c & 4 or c & 3 & lv
            else: ok = c & (a & 3 | 4)
            if not ok: continue
            s = (j, arrive(j, lv))
            if s not in seen: seen.add(s); todo.append(s)
    return {i for i, lv in seen}
def near(i): return (i, (i & ~63) | (i + 1 & 63), (i & ~63) | (i - 1 & 63), i + 64 & 4095, i - 64 & 4095)

FULL = {}                                       # exit number -> its flags with those of the moment
DOORS = {}; WHO = {}                          # WHO: group of an exit -> the person to talk to, 1 = the first on the map
def main():
    a = [v for v in sys.argv[1:] if v[0] != '-']; maps.load(a[0])
    steps = []; ways = []
    for l in open(a[1]):
        l = l.split('#')[0].strip()
        if not l: continue
        if l.startswith('way'):                 # way | map x y > map x y | flags (! = not set): something the ROM's lists do not show
            _, p, c = [v.strip() for v in l.split('|')]; p = list(map(int, p.replace('>', ' ').split()))
            ways.append(tuple(p) + (tuple((int(v.strip('!')), v[0] != '!') for v in c.split()), 0, 'link')); continue
        if l.startswith('dock'): DOCK.append(tuple(map(int, l.split('|')[1].split()))); continue
        if l.startswith('mix'):                 # mix | map | events: floors that come and go; a place is good if one of the events makes it so
            _, m, c = [v.strip() for v in l.split('|')]; t, p = maps.tiles(int(m)); d = MIX[int(m)] = {}
            for e in map(int, c.split()): event_marks(e); d.update({(ty & 63) << 6 | tx & 63: v for c, tx, ty, v in changed(e, int(m)) if p[2 * v] & 1})
            continue
        if l.startswith('act'):                 # act | map x y | events | marks: doing the right thing there has the effect of these
            _, p, c, k = [v.strip() for v in (l + '|').split('|')][:4]; p = tuple(map(int, p.split())); WHEN[p] = [(int(v.strip('!')), v[0] != '!') for v in k.split()]; ACTS[p] = list(map(int, c.split())); [event_marks(e) for e in ACTS[p]]; continue
        f, at, what = [v.strip() for v in l.split('|')]
        m, x, y = map(int, at.split()); steps.append((abs(int(f.strip('!'))), (f[0] == '-') + 4 * (f[0] == '!'), m, x, y, what))
    for m in range(WORLD, 511): DOORS[m] = {(d[1] & 63) * 64 + (d[0] & 63) for d in doors(m)} | {(y & 63) * 64 + (x & 63) for x, y, s in triggers(m) if always(s)}
    for m in MIX: DOORS[m] -= set(MIX[m])
    NEW = {}; exits = []                                  # map, x, y, to map, x, y, conditions, group of the same place
    g = 0
    for m in list(range(3)) + list(range(3, 511)):
        for d in doors(m):
            if d[2] < 511 and not (d[2] < WORLD and d[2] == m) and d[2] != 13: g += 1; exits.append((m,) + d[:2] + d[2:] + ((), g, 'door'))
        for kind, it in (('walk', triggers(m)), ('talk', people(m))):
            for who, (x, y, script) in enumerate(it):
                g += 1; some = []; one = []; now = {}
                for cond, ev in script:
                    if cond is None: continue
                    to, ask = event_end(ev) if ev else (None, False)
                    if to and (to[0] == 13 or to[0] == m and (kind == 'talk' or abs(to[1] - x) + abs(to[2] - y) < 4)): to = None
                    if to and to[0] > 510: to = None
                    if to and ask and kind == 'talk': to = None
                    whole = len(cond); full = tuple(cond); cond = tuple(c for c in cond if c[0] not in TEMP or c[0] < 256)
                    before = [c[0] for c, n in one if n == 1 and len(c) == 1]      # the entries above are taken first: say so
                    one.append((cond, whole)); cond += tuple((f, not v) for f, v in before if all(f != c[0] for c in cond))
                    now[len(some)] = tuple(c for c in full + tuple(c for c in cond if c not in full) if c != (508, False))      # 508: just arrived there; a step clears it
                    g += any(c[0] in TEMP and c[1] for c in cond); NEW[len(exits) + len(some)] = tuple(AFTER.get(ev, ())) if to and ev else (); some.append((m, x, y) + (to or (-1, 0, 0)) + (cond, g, kind))
                if kind == 'talk' and any(t[:2] == (x, y) for t in triggers(m)): continue       # nobody stands there: a figure for a scene
                if any(e[3] >= 0 for e in some):
                    FULL.update({len(exits) + n: c for n, c in now.items()}); exits += some
                    if kind == 'talk': WHO.update({e[7]: who + 1 for e in some})
    for m in range(WORLD, 511):                 # the edge of a town: tiles with 0 in the second byte lead back to the world
        t, p = maps.tiles(m)
        if len(t) < 4096: continue
        edge = {i for i in range(4096) if p[2 * t[i]] & 7 and not p[2 * t[i] + 1]}
        while edge:
            todo = [edge.pop()]; one = []
            while todo:
                i = todo.pop(); one.append(i)
                for j in near(i):
                    if j in edge: edge.remove(j); todo.append(j)
            i = sorted(one)[len(one) // 2]; EDGE[m, i & 63, i >> 6] = one
            for wd, cond in enumerate((((85, False),), ((85, True), (121, False)), ((121, True),))): g += 1; exits.append((m, i & 63, i >> 6, wd, 0, 0, cond, g, 'edge'))
    for e in ways: g += 1; exits.append(e[:7] + (g, 'link'))
    for p in DOCK:                              # doors into a ship that is only there while it is docked there
        at = {(e[3], c[0]) for e in list(exits) if e[:3] == p for c in e[6] if c[1]}
        for i, e in enumerate(list(exits)):
            fl = sorted(c for m, c in at if m == e[0])
            if e[3] == p[0] and e[8] == 'door' and fl:
                exits[i] = e[:6] + (e[6] + ((fl[0], True),),) + e[7:]; HARD.add(i)
                for f in fl[1:]: HARD.add(len(exits)); exits.append(e[:6] + (e[6] + ((fl[0], False), (f, True)),) + e[7:])
        out = {c[0]: e[3:6] for e in exits if e[:3] == p for c in e[6] if c[1]}
        for m in range(3, WORLD):               # and to sail there is to get to the place the ladder leads to
            for x, y, script in triggers(m):
                f = next((f for c, ev in script if ev for f in event_marks(ev) if f in out), None)
                for i, e in enumerate(exits):
                    if f is not None and e[:3] == (m, x, y) and e[3] == p[0]: exits[i] = e[:3] + out[f] + e[6:]
    byplace = collections.defaultdict(list)
    for i, e in enumerate(exits): byplace[e[0]].append(i)
    goals = collections.defaultdict(list)
    for i, s in enumerate(steps): goals[s[2]].append(i)
    sets = {}; order = []; land = []
    def reach(m, x, y, around=False, new=()):
        if m < 0: return -1
        key = (m, x, y, around, new)
        if m < WORLD: return -2                                 # guide.c looks at the world itself: it changes with the story
        if key not in sets:
            seen = walk(m, x, y, 1, around, new); at = lambda e: any(j in seen for j in near((e[2] & 63) * 64 + (e[1] & 63))[:1 if len(e) > 8 and e[8] in ('door', 'walk') else 5])
            ex = [i for i in byplace[m] if (exits[i][8] == 'edge' and any(j in seen for j in EDGE[exits[i][:3]])) or exits[i][8] != 'edge' and at(exits[i])]; go = [i for i in goals[m] if at(steps[i][2:5] and (0, steps[i][3], steps[i][4])) or any((k in seen) for j in near(steps[i][4] * 64 + steps[i][3]) for k in near(j))]
            sets[key] = len(order); order.append((m, ex, go))
        return sets[key]
    for i, e in enumerate(exits): land.append(reach(*e[3:6], new=NEW.get(i, ()) if e[8] in ('walk', 'talk') else ()))
    print(len(exits), 'exits', len(order), 'landings', sum(len(o[1]) for o in order), 'links', len(steps), 'steps')
    switches = actions(exits, g)
    print(len(switches), 'actions', sum(len(s[7]) for s in switches), 'effects')
    write(a[2], steps, exits, land, order, switches)

def actions(exits, g):
    """what one can do on a map that opens the way there: (map, x, y, who, talk, flags, group, effects). An effect is
    (tile place, tile), (4096 + flag, 0 or 1) or (8192, place the party is taken to)"""
    out = []
    for m in range(WORLD, 511):
        need = {f for i, e in enumerate(exits) if e[0] == m for f, v in FULL.get(i, e[6])}; all_ = []
        for kind, it in ((0, triggers(m)), (1, people(m))):
            for who, (x, y, script) in enumerate(it):
                if (m, x, y) in ACTS: continue
                g += 1; before = []; x &= 63; y &= 63
                for cond, ev in script:
                    if cond is None: continue
                    if ev: event_marks(ev)
                    tl = {((ty + (y if c == 0xF4 else 0) & 63) << 6 | (tx + (x if c == 0xF4 else 0) & 63)): v for c, tx, ty, v in changed(ev, m)}
                    q = moves(ev) if ev and not kind else None
                    if ev and not kind and AWAY.get(ev) == m and event_end(ev)[0]: q = (event_end(ev)[0][1] - x, event_end(ev)[0][2] - y)
                    cond = cond + [(f, not v) for f, v in before if all(f != c[0] for c in cond)]; before += cond if len(cond) == 1 else []
                    all_.append([m, x, y, who + 1 if kind else 0, kind or ev.how, cond, g, sorted(tl.items()), q if q != (0, 0) else None, event_marks(ev) if ev else (), CLEARS.get(ev, ()) if ev else (), ev])
        used = set(); more = True
        while more:
            more = False
            for i, s in enumerate(all_):
                if i not in used and (s[7] or need & (set(s[9]) | set(s[10]))): used.add(i); need |= {f for f, v in s[5]}; more = True
        for k in ACTS:
            if k[0] == m: g += 1; out.append((m, k[1], k[2], 0, 0, WHEN[k], g, act_tiles(k)))
        for i in sorted(used):
            s = all_[i]; fx = s[7] + [(4096 + f, 1) for f in sorted(s[9]) if f in need] + [(4096 + f, 0) for f in sorted(s[10]) if f in need and f not in s[9]]
            if s[8]: fx.append((8192, (s[2] + s[8][1] & 63) << 6 | (s[1] + s[8][0] & 63)))
            if fx: out.append(tuple(s[:7]) + (fx,))
    return out

def person_at(m, x, y):
    if any(t[:2] == (x, y) for t in triggers(m)): return 0
    return next((k + 1 for k, p in enumerate(people(m)) if p[:2] == (x, y)), 0) if m >= WORLD else 0
def write(path, steps, exits, land, order, switches):
    """nav.h for guide.c. Conditions: flag, + 0x8000 when it must be set; a list ends with 0xFFFF."""
    conds = [0xFFFF]; at = {(): 0}; links = []; o = []; num = {}; fulls = []
    for e in exits:
        for c in (tuple(f | s << 15 for f, s in e[6] if f not in TEMP or len(fulls) in HARD), tuple(f | s << 15 for f, s in FULL.get(len(fulls), e[6]))):
            if c not in at: at[c] = len(conds); conds.extend(c + (0xFFFF,))
        fulls.append(at[c])
    sw = []; tl = []; sn = {}
    where = {}
    for m, x, y, who, talk, cond, g, t in switches:
        c = tuple(f | s << 15 for f, s in cond)
        if c not in at: at[c] = len(conds); conds.extend(c + (0xFFFF,))
        sw.append('{%d,%d,%d,%d,%d,%d,%d,%d,%d}' % (m, x, y, talk, who, at[c], sn.setdefault(g, len(sn)), where.setdefault(tuple(t), len(tl) // 2), len(t)))
        if len(tl) // 2 == where[tuple(t)]:
            for i, v in t: tl += [i, v]
    hp = []
    for m in range(WORLD, 511):
        for x, y, tx, ty, cond in hops(m, True):
            c = tuple(f | s << 15 for f, s in cond)
            if c not in at: at[c] = len(conds); conds.extend(c + (0xFFFF,))
            hp.append('{%d,%d,%d,%d}' % (m, y * 64 + x, ty * 64 + tx, at[c]))
    print(len(hp), 'hops')
    for m, ex, go in order: o.append('{%d,%d,%d,%d}' % (m, len(links), len(ex), len(go))); links += ex + go
    o.append('{0,%d,0,0}' % len(links))
    ex = ['{%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d}' % (e[0], e[1], e[2], e[3], e[4], e[5], land[i], at[tuple(f | s << 15 for f, s in e[6] if f not in TEMP or i in HARD)], fulls[i], num.setdefault(e[7], len(num)), 'dwtel'.index(e[8][0]), WHO.get(e[7], 0))
          for i, e in enumerate(exits)]
    def table(kind, name, v, n=12): return 'static const %s %s[%d] = {\n%s };\n' % (kind, name, len(v), ',\n'.join(','.join(map(str, v[i:i + n])) for i in range(0, len(v), n)))
    q = lambda t: '"' + t.replace('"', '\\"') + '"'
    with open(path, 'w') as f:
        f.write('// made by tools/make_nav.py from the ROM; not to be published\n')
        f.write('enum { N_EXIT = %d, N_LAND = %d, N_STEP = %d, N_SWITCH = %d, N_HOP = %d };\n' % (len(exits), len(order), len(steps), len(sw), len(hp)))
        f.write(table('NavExit', 'nav_exit', ex, 6) + table('NavLand', 'nav_land', o) + table('u16', 'nav_link', links, 20) + table('u16', 'nav_cond', conds, 20) + table('NavSwitch', 'nav_switch', sw, 6) + table('NavHop', 'nav_hop', hp, 8) + table('u16', 'nav_mix', [v for m in MIX for i, t in sorted(MIX[m].items()) for v in (m, i, t)] + [0, 0, 0], 21) + table('u16', 'nav_tile', tl, 20))
        f.write(table('NavStep', 'nav_step', ['{%d,%d,%d,%d,%d,%d,%s}' % (s[0], s[1] | 2 * any(t[:2] == (s[3], s[4]) for t in triggers(s[2])), person_at(*s[2:5]), s[2], s[3], s[4], q(s[5])) for s in steps], 1))

if __name__ == '__main__': main()
