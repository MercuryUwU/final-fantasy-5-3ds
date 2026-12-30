"""Reads the maps out of the player's ROM: tile layouts and how each tile can be walked on."""
def load(path):
    global raw; raw = open(path, 'rb').read()
def w(a): return raw[a] | raw[a + 1] << 8
def unpack(a):
    """The game's compression: a size, then groups of 8 (bit set: one byte, clear: a copy from the last 2 KB)."""
    size = w(a); a += 2; out = bytearray(); win = bytearray(2048); p = 0x7DE
    while len(out) < size:
        f = raw[a]; a += 1
        for i in range(8):
            if len(out) >= size: break
            if f >> i & 1: n = [raw[a]]; a += 1; win[p] = n[0]; p = p + 1 & 2047; out += bytes(n)
            else:
                s = raw[a] | (raw[a + 1] >> 5) << 8; l = (raw[a + 1] & 31) + 3; a += 2
                for k in range(l):
                    if len(out) >= size: break
                    c = win[s + k & 2047]; out.append(c); win[p] = c; p = p + 1 & 2047
    return bytes(out)
_lay = {}
def layout(n):
    if n not in _lay:
        bank = 0xB0000; q = 0
        for i in range(n + 1):
            v = w(0xB0000 + 2 * i)
            if i and v < q: bank += 0x10000
            q = v
        _lay[n] = unpack(bank + q)
    return _lay[n]
_prop = {}
def props(n):
    if n not in _prop: _prop[n] = unpack(0xFC540 + w(0xFC540 + 2 * n))
    return _prop[n]
def header(m): return raw[0xE9C00 + 26 * m:0xE9C00 + 26 * m + 26]
def tiles(m):
    """64 x 64 tile numbers of the front layer, and the two bytes for each tile number"""
    h = header(m); return layout((h[12] | h[13] << 8 & 0x300) - 1), props(h[5])
