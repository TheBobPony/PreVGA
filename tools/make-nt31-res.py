"""Generate the resources that NT 3.x loads from the display driver.

NT 3.1: the system cursors, the message-box icons, the default system colours
(tail of RCDATA 1), the Color dialog's basic colours (RCDATA 2), and window parts
(bitmaps). NT 3.5/3.51: the metrics in RCDATA 1, and window parts if the driver
offers them. Everything here is drawn by this script and nt3parts.py; nothing is
copied from Windows.

Output: src/display3x/res/nt3res.h, packed (LZSS); src/display3x/res3.c unpacks it
when the driver starts. The file is kept in the tree, so Python is only needed to
change it. Usage: python make-nt31-res.py [preview.bmp]
"""
import colorsys, math, os, struct, sys
import nt3parts

OUT = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'src', 'display3x', 'res')
N = 32

# ---- drawing helpers: shapes are sets of (x, y) ----
def poly(*pts):
    s = set()
    for y in range(N):
        for x in range(N):
            c, j, on = False, len(pts) - 1, False
            for i in range(len(pts)):
                (x1, y1), (x2, y2) = pts[i], pts[j]
                cr = (x - x1) * (y2 - y1) - (y - y1) * (x2 - x1)
                if cr == 0 and min(x1, x2) <= x <= max(x1, x2) and min(y1, y2) <= y <= max(y1, y2): on = True
                if (y1 > y) != (y2 > y) and x < (x2 - x1) * (y - y1) / (y2 - y1) + x1: c = not c
                j = i
            if c or on: s.add((x, y))
    return s
def rect(x1, y1, x2, y2): return {(x, y) for x in range(x1, x2 + 1) for y in range(y1, y2 + 1)}
def disc(cx, cy, r): return {(x, y) for x in range(N) for y in range(N) if (x - cx) ** 2 + (y - cy) ** 2 <= r * r}
def grow(s): return {(x + i, y + j) for x, y in s for i in (-1, 0, 1) for j in (-1, 0, 1) if 0 <= x + i < N and 0 <= y + j < N}
def flip(s): return {(N - 1 - x, y) for x, y in s}
def turn(s): return {(y, x) for x, y in s}
def glyph(rows, x0, y0, k=1):
    return {(x0 + k * c + i, y0 + k * r + j) for r, row in enumerate(rows) for c, ch in enumerate(row) if ch == '#' for i in range(k) for j in range(k)}

# ---- cursors: name -> (id, hot spot, white, black, inverted) ----
def outlined(white): return white, grow(white) - white, set()
EW = poly((3, 15), (9, 9), (9, 21)) | poly((27, 15), (21, 9), (21, 21)) | rect(9, 14, 21, 16)
NS = turn(EW)
NWSE = poly((6, 6), (14, 6), (6, 14)) | poly((24, 24), (16, 24), (24, 16)) | {(x + d, x) for x in range(8, 23) for d in (-1, 0, 1)}
ALL = rect(5, 14, 25, 16) | rect(14, 5, 16, 25)
for _p in (poly((2, 15), (7, 11), (7, 19)), poly((28, 15), (23, 11), (23, 19))): ALL |= _p | turn(_p)
ARROW = poly((1, 1), (1, 17), (5, 13), (12, 12)) | poly((4, 13), (7, 12), (11, 20), (8, 21))
UP = poly((15, 2), (9, 9), (21, 9)) | rect(14, 9, 16, 24)
GLASS_B = rect(8, 3, 22, 5) | rect(8, 25, 22, 27) | (grow(poly((10, 6), (20, 6), (15, 15), (20, 24), (10, 24), (15, 15))) & rect(8, 6, 22, 24))
GLASS_W = (poly((10, 6), (20, 6), (15, 14)) | poly((15, 16), (20, 24), (10, 24))) - poly((12, 24), (18, 24), (15, 20)) - poly((13, 10), (17, 10), (15, 14))
IBEAM = rect(15, 6, 15, 25) | rect(11, 5, 14, 5) | rect(16, 5, 19, 5) | rect(11, 26, 14, 26) | rect(16, 26, 19, 26)
CROSS = (rect(4, 15, 26, 15) | rect(15, 4, 15, 26)) - {(15, 15)}
FRAME = rect(6, 6, 25, 25) - rect(8, 8, 23, 23)
NO = (disc(15, 15, 11) - disc(15, 15, 8)) | {(x + d, x) for x in range(9, 22) for d in (-1, 0, 1)}
CURSORS = {
    'arrow': (32512, (0, 0)) + outlined(ARROW),
    'ibeam': (32513, (15, 15), set(), set(), IBEAM),
    'wait':  (32514, (15, 15), GLASS_W, GLASS_B - GLASS_W, set()),
    'cross': (32515, (15, 15), set(), set(), CROSS),
    'up':    (32516, (15, 1)) + outlined(UP),
    'size':  (32640, (15, 15)) + outlined(ALL),
    'icon':  (32641, (15, 15)) + outlined(FRAME),
    'nwse':  (32642, (15, 15)) + outlined(NWSE),
    'nesw':  (32643, (16, 15)) + outlined(flip(NWSE)),
    'ew':    (32644, (15, 15)) + outlined(EW),
    'ns':    (32645, (15, 15)) + outlined(NS),
    'all':   (32646, (15, 15)) + outlined(ALL),
    'no':    (32648, (15, 15)) + outlined(NO),
}
CURSORS = {k: v if len(v) == 5 else v for k, v in CURSORS.items()}

def bits(s):
    out = bytearray()
    for y in range(N - 1, -1, -1):
        v = 0
        for x in range(N): v = v << 1 | ((x, y) in s)
        out += struct.pack('>I', v)
    return bytes(out)
ALLPIX = rect(0, 0, N - 1, N - 1)
def dib(bpp, pal, xor, mask):
    return struct.pack('<IiiHHIIiiII', 40, N, 2 * N, 1, bpp, 0, len(xor) + len(mask), 0, 0, 0, 0) + b''.join(struct.pack('<BBBB', b, g, r, 0) for r, g, b in pal) + xor + mask
def container(kind, images):
    head, off, body = struct.pack('<HHH', 0, kind, len(images)), 6 + 16 * len(images), b''
    for colors, a, b, d in images:
        head += struct.pack('<BBBBHHII', N, N, colors, 0, a, b, len(d), off + len(body)); body += d
    return head + body
BW = [(0, 0, 0), (255, 255, 255)]
def cursor(hot, white, black, inv):
    return container(2, [(2, hot[0], hot[1], dib(1, BW, bits(white | inv), bits(ALLPIX - white - black)))])

# ---- icons: layers of (colour index, shape), later ones on top ----
VGA = [(0, 0, 0), (128, 0, 0), (0, 128, 0), (128, 128, 0), (0, 0, 128), (128, 0, 128), (0, 128, 128), (192, 192, 192),
       (128, 128, 128), (255, 0, 0), (0, 255, 0), (255, 255, 0), (0, 0, 255), (255, 0, 255), (0, 255, 255), (255, 255, 255)]
QMARK = ['.####.', '##..##', '....##', '...##.', '..##..', '..##..', '......', '..##..', '..##..']
OCT = poly((10, 2), (21, 2), (29, 10), (29, 21), (21, 29), (10, 29), (2, 21), (2, 10))
OCTI = poly((11, 4), (20, 4), (27, 11), (27, 20), (20, 27), (11, 27), (4, 20), (4, 11))
XMARK = {(x + d, x) for x in range(10, 22) for d in (-1, 0, 1)}; XMARK |= flip(XMARK)
TRI, TRII = poly((15, 1), (30, 29), (1, 29)), poly((15, 5), (27, 27), (4, 27))
ICONS = {
    'app':      (32512, [(0, rect(3, 5, 28, 26)), (15, rect(4, 6, 27, 25)), (4, rect(4, 6, 27, 10)), (0, rect(4, 11, 27, 11)), (7, rect(5, 7, 8, 9))]),
    'stop':     (32513, [(0, OCT), (9, OCTI), (15, XMARK)]),
    'question': (32514, [(0, disc(15, 15, 14)), (12, disc(15, 15, 13)), (15, glyph(QMARK, 10, 6, 2))]),
    'warning':  (32515, [(0, TRI), (11, TRII), (0, rect(14, 11, 16, 20) | rect(14, 23, 16, 25))]),
    'info':     (32516, [(0, disc(15, 15, 14)), (4, disc(15, 15, 13)), (15, rect(14, 6, 17, 9) | rect(12, 12, 17, 13) | rect(14, 12, 17, 22) | rect(12, 22, 19, 23))]),
}
def raster(layers):
    px = {}
    for c, s in layers:
        for p in s: px[p] = c
    return px
def icon(layers):
    px = raster(layers); mask = bits(ALLPIX - set(px))
    x4 = b''.join(bytes(px.get((x, y), 0) << 4 | px.get((x + 1, y), 0) for x in range(0, N, 2)) for y in range(N - 1, -1, -1))
    return container(1, [(16, 1, 4, dib(4, VGA, x4, mask)), (2, 1, 1, dib(1, BW, bits({p for p, c in px.items() if c in (7, 11, 15)}), mask))])

# ---- tables ----
METRICS = [17, 17, 2, 2, 1, 1, 0, 1, 1]      # same as RCDATA 1 on later versions
SYSCOLORS = ['C0C0C0', '008080', '000080', '808080', 'FFFFFF', 'FFFFFF', '000000', '000000', '000000', 'FFFFFF',
             'C0C0C0', 'C0C0C0', 'FFFFFF', '000080', 'FFFFFF', 'C0C0C0', '808080', '808080', '000000']   # COLOR_SCROLLBAR..COLOR_BTNTEXT
def basic_colors():
    rows = [(l, s) for l, s in ((.8, 1), (.65, 1), (.5, 1), (.35, 1), (.2, 1))]
    out = [tuple(round(255 * v) for v in colorsys.hls_to_rgb(h / 8, l, s)) for l, s in rows for h in range(8)]
    return out + [(round(255 * g / 7),) * 3 for g in range(8)]
def words(w, n):
    w = w + [0] * (n - len(w))
    return struct.pack('<%dH' % n, *w)

RT_CURSOR, RT_BITMAP, RT_ICON, RT_RCDATA, RT_GROUP_CURSOR, RT_GROUP_ICON = 1, 2, 3, 10, 12, 14
BIG, SMALL = 0x4000, 0x8000             # only for desktops of 480 lines, or of less

def bitmap(bpp, g):
    w, h = len(g[0]), len(g)
    pal = [(0, 0, 0), (255, 255, 255)] if bpp == 1 else VGA_DIB
    out = struct.pack('<IiiHHIIiiII', 40, w, h, 1, bpp, 0, 0, 0, 0, 0, 0) + b''.join(struct.pack('<BBBB', b, g_, r, 0) for r, g_, b in pal)
    for row in reversed(g):
        v = 0
        for c in row: v = v << bpp | c
        n = w * bpp
        out += (v << (-n % 32)).to_bytes((n + 31) // 32 * 4, 'big')
    return out

# In bitmaps 7 is dark gray and 8 light gray, the other way round than on the screen.
VGA_DIB = VGA[:7] + [VGA[8], VGA[7]] + VGA[9:]

def halve(s):
    """A set of points at half the height; a point stays if either of its two lines has it."""
    return {(x, y // 2) for x, y in s}

def half_cursor(hot, w, b, i):
    """32 x 16, for 200 lines: NT 3.1 does not shrink the driver's own pointers."""
    w2 = {(x, y) for x, y in halve(w) if (x, 2 * y) in w and (x, 2 * y + 1) in w or not ((x, 2 * y) in b or (x, 2 * y + 1) in b)}
    i2, b2 = halve(i), halve(b) - w2
    h = N // 2
    def rows(s): return b''.join(sum(1 << (N - 1 - x) for x in range(N) if (x, y) in s).to_bytes(4, 'big') for y in range(h - 1, -1, -1))
    full = {(x, y) for x in range(N) for y in range(h)}
    return struct.pack('<HH', hot[0], hot[1] // 2) + half_dib(1, BW, rows(w2 | i2), rows(full - w2 - b2))

def half_dib(bpp, pal, xor, mask):
    d = bytearray(dib(bpp, pal, xor, mask))
    struct.pack_into('<i', d, 8, N)             # height: twice 16
    return bytes(d)

def half_icon(layers):
    """For 200 lines: NT 3.1 loads 32 lines and draws the first 16, so the icon is squeezed into those."""
    px = raster(layers)
    return [(px.get((x, 2 * y), px.get((x, 2 * y + 1))), {(x, y)}) for x, y in sorted(halve(set(px)))]

def resources(kind):
    """[(type | flags, id, data)], sorted as a resource directory must be."""
    out = []
    for n, (rid, hot, w, b, i) in enumerate(CURSORS.values(), 1):
        for flag, d, h in ((BIG, struct.pack('<HH', *hot) + cursor(hot, w, b, i)[22:], N), (SMALL, half_cursor(hot, w, b, i), N // 2)):
            if kind != 'cga': flag = 0                              # one for all desktops
            out.append((RT_CURSOR | flag, n, d))
            out.append((RT_GROUP_CURSOR | flag, rid, struct.pack('<HHHHHHHIH', 0, 2, 1, N, 2 * h, 1, 1, len(d), n)))
            if not flag: break
    n = len(CURSORS) + 1
    for rid, layers in ICONS.values():
        f, g = icon(layers), struct.pack('<HHH', 0, 1, 2)
        f2, flag = icon(half_icon(layers)), BIG if kind == 'cga' else 0
        for k in range(2):
            e = f[6 + 16 * k:22 + 16 * k]
            size, off = struct.unpack_from('<II', e, 8)
            out.append((RT_ICON | flag, n, f[off:off + size]))
            if flag: out.append((RT_ICON | SMALL, n, f2[off:off + size]))
            g += e[:12] + struct.pack('<H', n); n += 1
        out.append((RT_GROUP_ICON, rid, g))
    colors = [int(c[i:i + 2], 16) for c in SYSCOLORS for i in (0, 2, 4)]
    out.append((RT_RCDATA | (BIG if kind else 0), 1, words(METRICS + colors, 68)))
    # Without these, NT 3.1 shrinks its large ones for 480 lines, which spoils the check boxes.
    out += [(RT_BITMAP | (BIG if kind else 0), i, bitmap(*p)) for i, p in nt3parts.parts('vga').items()]
    if kind:
        out.append((RT_RCDATA | SMALL, 1, words(nt3parts.metrics(kind) + colors, 68)))
        out += [(RT_BITMAP | SMALL, i, bitmap(*p)) for i, p in nt3parts.parts(kind).items()]
    out.append((RT_RCDATA, 2, words([48] + [v for c in basic_colors() for v in c], 148)))
    return sorted(out, key=lambda e: (e[0] & 0xFF, e[1], e[0]))

def pack(raw):
    """LZSS: a byte of 8 flags, then bytes (0) or 12 bits distance - 1, 4 bits length - 3."""
    out, i, last = bytearray(), 0, {}
    while i < len(raw):
        at, flags = len(out), 0
        out.append(0)
        for bit in range(8):
            if i >= len(raw): break
            best, dist = 0, 0
            for j in reversed(last.get(raw[i:i + 3], [])):
                if i - j > 4096: break
                n = 3
                while n < 18 and i + n < len(raw) and raw[j + n] == raw[i + n]: n += 1
                if n > best: best, dist = n, i - j
            step = best if best >= 3 else 1
            if step > 1:
                flags |= 1 << bit; out += struct.pack('<H', (dist - 1) << 4 | (best - 3))
            else: out.append(raw[i])
            for k in range(i, i + step): last.setdefault(raw[k:k + 3], []).append(k)
            i += step
        out[at] = flags
    return bytes(out)

os.makedirs(OUT, exist_ok=True)
h = '/* Generated by tools\\make-nt31-res.py: packed resources for NT 3.x, see res3.c. */\n'
for cond, kind in (('#if defined(UNICGA) || defined(UNIPCP) || defined(UNITGA)', 'cga'), ('#elif defined(UNIHERC)', 'herc'),
                   ('#elif defined(UNISEGA) || defined(UNIMDA)', None), ('#else', 'ega')):
    raw, count = b'', 0
    for t_, i, d in resources(kind):
        raw += struct.pack('<HHI', t_, i, len(d)) + d + b'\0' * (-len(d) % 4); count += 1
    p = pack(raw)
    h += '%s\n#define RES3_SIZE %d\n#define RES3_COUNT %d\n%sstatic const BYTE gajPacked[%d] = {\n' % (cond, len(raw), count, '#define RES3_SMALL\n' if kind else '', len(p))
    h += ''.join('    ' + ','.join(map(str, p[k:k + 24])) + ',\n' for k in range(0, len(p), 24)) + '};\n'
    print(kind, count, 'resources', len(raw), 'packed', len(p))
h += '#endif\n'
open(os.path.join(OUT, 'nt3res.h'), 'wb').write(h.encode('ascii'))

if len(sys.argv) > 1:       # contact sheet, 4x, on teal
    tiles, K = [], 4
    for rid, hot, w, b, i in CURSORS.values():
        d = {p: (255, 255, 255) for p in w}; d.update({p: (0, 0, 0) for p in b}); d.update({p: (255, 127, 127) for p in i}); tiles.append(d)
    tiles += [{p: VGA[c] for p, c in raster(l).items()} for _, l in ICONS.values()]
    cols = 6; W, H = cols * N * K, -(-len(tiles) // cols) * N * K; img = bytearray()
    for y in range(H - 1, -1, -1):
        for x in range(W):
            t = y // (N * K) * cols + x // (N * K); c = (tiles[t] if t < len(tiles) else {}).get((x // K % N, y // K % N), (0, 128, 128)); img += bytes(c[::-1])
    open(sys.argv[1], 'wb').write(b'BM' + struct.pack('<IHHI', 54 + len(img), 0, 0, 54) + struct.pack('<IiiHHIIiiII', 40, W, H, 1, 24, 0, len(img), 0, 0, 0, 0) + img)
