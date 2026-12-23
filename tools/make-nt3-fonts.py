"""Makes the small system fonts for NT 3.x desktops of less than 480 lines.

inf/nt3/pvsys12.fon, pvfix12.fon   12 lines, for EGA and Hercules
inf/nt3/pvsys8.fon,  pvfix8.fon     8 lines, for CGA, ColorPlus and Tandy

The 8-line letters are drawn below, the 12-line ones are these made taller, with
some drawn again. Nothing is copied from Windows. The files are kept in the tree,
so Python is only needed to change them. Usage: python make-nt3-fonts.py
"""
import os, struct, unicodedata

HERE = os.path.dirname(os.path.abspath(__file__))
OUT = os.path.join(HERE, '..', 'inf', 'nt3')

# 8 lines: 7 above the base line, 1 below. Rows from the top, / between them.
SMALL = r"""
! ##/##/##/##/../##/##
" ##.##/##.##/#..#
# .##.##./.##.##./#######/.##.##./#######/.##.##./.##.##.
$ ..##../.#####/##..../.####./....##/#####./..##..
% ##..##/##.##./...##./..##../.##.../##.##./#..###
& .###../##.##./.###../.###.##/##.###./##.##../.###.##
' ##/##/#.
( .##/##./##./##./##./##./.##
) ##./.##/.##/.##/.##/.##/##.
* ....../##..##/.####./######/.####./##..##
+ ....../..##../..##../######/..##../..##..
, ../../../../../##/##/#.
- ...../...../...../#####
. ../../../../../##/##
/ ....##/...##./...##./..##../.##.../.##.../##....
0 .####./##..##/##.###/######/###.##/##..##/.####.
1 ..##../.###../..##../..##../..##../..##../.####.
2 .####./##..##/....##/...##./..##../.##.../######
3 .####./##..##/....##/..###./....##/##..##/.####.
4 ...##./..###./.####./##.##./######/...##./...##.
5 ######/##..../#####./....##/....##/##..##/.####.
6 ..###./.##.../##..../#####./##..##/##..##/.####.
7 ######/....##/...##./..##../..##../.##.../.##...
8 .####./##..##/##..##/.####./##..##/##..##/.####.
9 .####./##..##/##..##/.#####/....##/...##./.###..
: ../../##/##/../##/##
; ../../##/##/../##/##/#.
< ...##/..##./.##../##.../.##../..##./...##
= ....../....../######/....../######
> ##.../.##../..##./...##/..##./.##../##...
? .####./##..##/....##/...##./..##../....../..##..
@ .#####./##...##/##.####/##.#.##/##.####/##...../.#####.
A ..##../.####./##..##/##..##/######/##..##/##..##
B #####./##..##/##..##/#####./##..##/##..##/#####.
C .####./##..##/##..../##..../##..../##..##/.####.
D ####../##.##./##..##/##..##/##..##/##.##./####..
E ######/##..../##..../#####./##..../##..../######
F ######/##..../##..../#####./##..../##..../##....
G .####./##..##/##..../##.###/##..##/##..##/.#####
H ##..##/##..##/##..##/######/##..##/##..##/##..##
I ##/##/##/##/##/##/##
J ...##/...##/...##/...##/##.##/##.##/.###.
K ##..##/##.##./####../###.../####../##.##./##..##
L ##.../##.../##.../##.../##.../##.../#####
M ##...##/###.###/#######/##.#.##/##...##/##...##/##...##
N ##..##/###.##/######/######/##.###/##..##/##..##
O .####./##..##/##..##/##..##/##..##/##..##/.####.
P #####./##..##/##..##/#####./##..../##..../##....
Q .####./##..##/##..##/##..##/##..##/##.##./.##.##
R #####./##..##/##..##/#####./####../##.##./##..##
S .####./##..##/##..../.####./....##/##..##/.####.
T ######/..##../..##../..##../..##../..##../..##..
U ##..##/##..##/##..##/##..##/##..##/##..##/.####.
V ##..##/##..##/##..##/##..##/##..##/.####./..##..
W ##...##/##...##/##...##/##.#.##/#######/###.###/##...##
X ##..##/##..##/.####./..##../.####./##..##/##..##
Y ##..##/##..##/##..##/.####./..##../..##../..##..
Z ######/....##/...##./..##../.##.../##..../######
[ ###/##./##./##./##./##./###
\ ##..../.##.../.##.../..##../...##./...##./....##
] ###/.##/.##/.##/.##/.##/###
^ ..#../.###./##.##
_ ....../....../....../....../....../....../....../######
` ##./.##
a ...../...../.###./...##/.####/##.##/.####
b ##.../##.../####./##.##/##.##/##.##/####.
c ..../..../.###/##../##../##../.###
d ...##/...##/.####/##.##/##.##/##.##/.####
e ...../...../.###./##.##/#####/##.../.###.
f ..##/.##./####/.##./.##./.##./.##.
g ...../...../.####/##.##/##.##/.####/...##/####.
h ##.../##.../####./##.##/##.##/##.##/##.##
i ##/../##/##/##/##/##
j .##/.../.##/.##/.##/.##/.##/##.
k ##.../##.../##.##/####./###../####./##.##
l ##/##/##/##/##/##/##
m ......../......../#######./##.##.##/##.##.##/##.##.##/##.##.##
n ...../...../####./##.##/##.##/##.##/##.##
o ...../...../.###./##.##/##.##/##.##/.###.
p ...../...../####./##.##/##.##/####./##.../##...
q ...../...../.####/##.##/##.##/.####/...##/...##
r ..../..../##.#/####/##../##../##..
s ...../...../.####/##.../.###./...##/####.
t .##./.##./####/.##./.##./.##./..##
u ...../...../##.##/##.##/##.##/##.##/.####
v ...../...../##.##/##.##/##.##/.###./..#..
w ......./......./##...##/##.#.##/#######/#######/.##.##.
x ...../...../##.##/.###./..#../.###./##.##
y ...../...../##.##/##.##/##.##/.####/...##/####.
z ...../...../#####/..##./.##../##.../#####
{ ..##/.##./.##./##../.##./.##./..##
| ##/##/##/##/##/##/##/##
} ##../.##./.##./..##/.##./.##./##..
~ ....../....../.##.##/##.##.
"""
# 12-line letters that do not look good when made from the small ones.
TALL = r"""
S .####./##..##/##..##/###.../.###../..###./...###/##..##/##..##/.####.
2 .####./##..##/##..##/....##/...##./..##../.##.../##..../##..../######
3 .####./##..##/....##/....##/..###./....##/....##/....##/##..##/.####.
7 ######/....##/....##/...##./...##./..##../..##../.##.../.##.../.##...
4 ....##./...###./..####./.##.##./##..##./##..##./#######/....##./....##./....##.
Z ######/....##/....##/...##./..##../..##../.##.../##..../##..../######
K ##..##/##..##/##.##./####../###.../###.../####../##.##./##..##/##..##
X ##..##/##..##/##..##/.####./..##../..##../.####./##..##/##..##/##..##
N ##...##/###..##/###..##/####.##/####.##/##.####/##.####/##..###/##..###/##...##
M ##....##/###..###/###..###/########/##.##.##/##.##.##/##....##/##....##/##....##/##....##
/ ....##/....##/...##./...##./..##../..##../.##.../.##.../##..../##....
\ ##..../##..../.##.../.##.../..##../..##../...##./...##./....##/....##
& .###.../##.##../##.##../##.##../.###.../.###.##/##.###./##..##./##..##./.###.##
% .##...##/#..#..##/#..#.##./.##..##./...##.../...##.../.##..##./.##.#..#/##..#..#/##...##.
? .####./##..##/##..##/....##/...##./..##../..##../....../..##../..##..
s ....../....../....../.####./##..##/##..../.####./....##/##..##/.####.
z ...../...../...../#####/...##/...##/..##./.##../##.../#####
x ....../....../....../##..##/##..##/.####./..##../.####./##..##/##..##
k ##..../##..../##..../##..##/##.##./####../###.../####../##.##./##..##
a ....../....../....../.####./##..##/....##/.#####/##..##/##..##/.#####
"""
# Signs outside ASCII, for both heights: rows from the top of a capital letter.
SIGNS = r"""
¡ ##/../##/##/##/##/##
¢ ..#../.####/##.#./##.#./##.#./.####/..#..
£ ..###./.##.##/.##.../####../.##.../.##.##/#####.
¤ ....../##..##/.####./.#..#./.####./##..##
¥ ##..##/##..##/.####./######/..##../######/..##..
¦ ##/##/##/../##/##/##
§ .####/##.../.###./##.##/.###./...##/####.
¨ ##.##
© .#####./#.....#/#.###.#/#.#...#/#.###.#/#.....#/.#####.
ª .###/#.##/.###/..../####
« ....../.##.##/##.##./.##.##
¬ ....../....../######/....##/....##
® .#####./#.....#/#.##..#/#.#.#.#/#.##..#/#.#.#.#/.#####.
¯ #####
° .##./#..#/.##.
± ..##../..##../######/..##../..##../....../######
² ###./..##/.##./####
³ ###./.##./..##/###.
´ .##/##.
µ ....../....../##..##/##..##/##..##/#####./##....
¶ .######/####.##/####.##/.###.##/..##.##/..##.##/..##.##
· ../../../##/##
¸ .../.../.../.../.../.../.##/##.
¹ .##/###/.##/.##
º .##./#..#/.##./..../####
» ....../##.##./.##.##/##.##.
¼ ##...#./##..#../##.#.../..#.#.#/.#..###/......#
½ ##...#./##..#../##.#.##/..#...#/.#...#./#...###
¾ ##...#./.#..#../##.#.../..#.#.#/.#..###/......#
¿ ..##../....../..##../.##.../##..../##..##/.####.
Æ .######/##.##../##.##../#######/##.##../##.##../##.####
Ð ####../##.##./##..##/###.##/##..##/##.##./####..
× ....../##..##/.####./..##../.####./##..##
Ø .#####/##..##/##.###/######/###.##/##..##/#####.
Þ ##..../#####./##..##/##..##/#####./##..../##....
ß .###../##.##./##.##./####../##.##./##..##/##.##.
æ ......./......./######./..##.##/.######/##.##../.######
ð .##.##/..###./.#####/##..##/##..##/##..##/.####.
÷ ....../..##../....../######/....../..##..
ø ....../....../.#####/##.###/######/###.##/#####.
þ ##..../##..../#####./##..##/##..##/#####./##....
‘ .#/##/##
’ ##/##/#.
“ .#.#/####/####
” ####/####/#.#.
• ..../..../.##./####/####/.##.
– ....../....../....../######
— ......../......../......../########
"""
MARKS = {'\u0300': ['##..', '.##.'], '\u0301': ['..##', '.##.'], '\u0302': ['.##.', '#..#'],
         '\u0303': ['.#.#', '#.#.'], '\u0308': ['##.##'], '\u030a': ['.##.', '.##.']}
CP1252 = {0x91: '‘', 0x92: '’', 0x93: '“', 0x94: '”', 0x95: '•', 0x96: '–', 0x97: '—'}


def table(text):
    d = {}
    for l in text.strip('\n').split('\n'):
        ch, rows = l[0], l[2:].split('/')
        w = max(map(len, rows))
        d[ch] = [r.ljust(w, '.') for r in rows]
    return d


def fit(rows, h):
    w = len(rows[0])
    return (rows + ['.' * w] * h)[:h]


def longer(rows, n):
    """n rows from fewer: repeats rows that already have an equal neighbour first."""
    rows = [(r, 1) for r in rows]
    while sum(k for _, k in rows) < n:
        def cost(i):
            r, k = rows[i]
            alike = any(0 <= j < len(rows) and rows[j][0] == r for j in (i - 1, i + 1))
            edge = i in (0, len(rows) - 1)
            return (k * 2 + (0 if alike else 1) + (4 if edge else 0) + (3 if '####' in r else 0),
                    abs(2 * i - len(rows) + 1))
        i = min(range(len(rows)), key=cost)
        rows[i] = (rows[i][0], rows[i][1] + 1)
    return [r for r, k in rows for _ in range(k)]


def tall(c, rows):
    """An 8-line letter (7 + 1) as a 12-line one (10 + 2)."""
    rows = fit(rows, 8)
    w = ['.' * len(rows[0])]
    if c in 'gpqy':
        return w * 3 + longer(rows[2:6], 7) + rows[6:8]
    if c in '^"\'`':                                       # signs keep their size
        return rows[:7] + w * 5
    if c in '-+=<>*~':
        return w * 2 + rows + w * 2
    if c == '_':
        return w * 10 + rows[7:] + w
    if c in '.,:;':
        return {'.': w * 8 + rows[5:7] + w * 2, ',': w * 8 + rows[5:8] + w,
                ':': w * 4 + rows[2:4] + w * 2 + rows[2:4] + w * 2,
                ';': w * 4 + rows[2:4] + w * 2 + rows[5:8] + w}[c]
    if c in 'acemnorsuvwxz':
        return w * 3 + longer(rows[2:7], 7) + w * 2
    if c in 'ij':
        return rows[:1] * 2 + w + longer(rows[2:7], 7) + (rows[7:8] + w if c == 'j' else w * 2)
    if c == '|':
        return rows[:1] * 12
    return longer(rows[:7], 10) + rows[7:8] + w


def letters(h):
    """{character: rows} for all of Windows' character set that we can draw."""
    asc = 7 if h == 8 else 10
    base = {c: fit(r, 8) if h == 8 else tall(c, r) for c, r in table(SMALL).items()}
    if h > 8:
        base.update((c, fit(r, h)) for c, r in table(TALL).items())
    for c, r in table(SIGNS).items():
        if c not in base:
            top = (asc - 7) if c in 'Þþðøæ¶§©®¦ÐØ¸' else (asc - 7) // 2 if c not in '¨¯´¹³‘’“”' else 0
            base[c] = fit(['.' * len(r[0])] * top + r, h)
    for code in range(0xC0, 0x100):
        c = chr(code)
        if c in base:
            continue
        d = unicodedata.normalize('NFD', c)
        if len(d) != 2:
            continue
        b = [r for r in base[d[0]]]
        w = len(b[0])
        if d[1] == '\u0327':                                # cedilla
            b[h - 1] = '.##'.center(w, '.')[:w]
            base[c] = b
            continue
        m = MARKS[d[1]]
        if d[0].isupper():                                  # a lower letter leaves room above
            cut = len(m) + (1 if h > 8 else 0)
            keep = b[:asc]
            for _ in range(cut):
                same = [i for i in range(1, len(keep) - 1) if keep[i] == keep[i - 1]]
                del keep[same[len(same) // 2] if same else len(keep) // 2]
            b = ['.' * w] * cut + keep + b[asc:]
        elif d[0] == 'i':
            top = asc - (5 if h == 8 else 7)
            b = ['.' * w] * top + b[top:]
        mw = len(m[0])
        W = max(w, mw)
        b = [r.center(W, '.') for r in b]
        at = 0 if d[0].isupper() or h == 8 else 0
        for i, r in enumerate(m):
            b[at + i] = r.center(W, '.')
        base[c] = b
    return base


def font(h, fixed):
    asc, il = (7, 1) if h == 8 else (10, 2)
    g = letters(h)
    box = ['######'] + ['#....#'] * (asc - 3) + ['######']
    box = fit(['......'] + box, h)
    out = []
    for code in range(32, 256):
        c = CP1252.get(code, chr(code))
        if c in ' \u00a0':
            r = ['.' * 3] * h
        elif code == 0xAD:
            r = g['-']
        else:
            r = g.get(c) or box
        if fixed:
            w = len(r[0])
            r = [(x.center(8, '.') if w < 8 else x[:8]) for x in r]
            if w < 7:                                       # leave the gap at the right
                r = [('.' * ((7 - w) // 2) + x[:]).ljust(8, '.') for x in (g.get(c) or box if c not in ' \u00a0' else ['.' * w] * h)] if code != 0xAD else r
        else:
            if c.isdigit() and c.isascii():
                r = [x.center(6 if h == 8 else 7, '.') for x in r]
            r = [x + '.' for x in r]
        assert len(r) == h and len({len(x) for x in r}) == 1, (c, r)
        out.append(r)
    return out


def fnt(h, gl, face, asc, il, fixed, weight, dpi_y, points):
    """A Windows 2.0 bitmap font resource with the letters gl."""
    widths = [len(r[0]) for r in gl]
    first, last = 32, 255
    avg = 8 if fixed else round(sum(widths[ord(c) - 32] for c in 'ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz') / 52)
    head = 118
    family = 0x30 if weight == 700 or fixed else 0x20
    tab, bits = b'', b''
    start = head + 4 * (len(gl) + 1)
    for r in gl + [['.' * 8] * h]:
        w = len(r[0])
        tab += struct.pack('<HH', w, start + len(bits))
        for x in range(0, w, 8):
            bits += bytes(int(row[x:x + 8].ljust(8, '.').replace('.', '0').replace('#', '1'), 2) for row in r)
    face_at = start + len(bits)
    size = face_at + len(face) + 1
    row = (sum(widths) + 15) // 16 * 2
    d = struct.pack('<HI60sHHHHHHHBBBHBHHBHHBBBBHIIIIB', 0x200, size, b'PreVGA contributors, MIT license.'.ljust(60, b'\0'),
                    0, points, dpi_y, 96, asc, il, 0, 0, 0, 0, weight, 0,
                    8 if fixed else 0, h, family | (0 if fixed else 1), avg, max(widths), first, last,
                    ord('?') - first, 32 - first, row, 0, face_at, 0, start, 0)
    assert len(d) == head, len(d)
    return d + tab + bits + face.encode() + b'\0', d, face


def system(h, fixed, face):
    asc, il = (7, 1) if h == 8 else (10, 2)
    return fon(h, font(h, fixed), face, asc, il, fixed, 400 if fixed else 700,
               48 if h == 8 else 72, 12 if fixed else 10)


def small(h, asc, gl, face):
    """For make-small-fonts.py."""
    return fon(h, gl, face, asc, 0 if h == 8 else 1, False, 400, 96, 8)


def fon(h, gl, face, asc, il, fixed, weight, dpi_y, points):
    """The font in a 16-bit resource file, as Windows expects .FON files."""
    data, d, face = fnt(h, gl, face, asc, il, fixed, weight, dpi_y, points)
    entry = struct.pack('<HH', 1, 1) + d[:113] + b'\0' + face.encode() + b'\0'
    shift, stub = 4, bytearray(0x80)
    stub[0:2] = b'MZ'
    struct.pack_into('<HHHHHHHH', stub, 2, 0x80, 1, 0, 4, 0, 0xFFFF, 0, 0xB8)
    struct.pack_into('<H', stub, 0x18, 0x40)
    code = b'\x0e\x1f\xba\x0e\x00\xb4\x09\xcd\x21\xb8\x01\x4c\xcd\x21' + b'A Windows font.\r\n$'
    stub[0x40:0x40 + len(code)] = code
    struct.pack_into('<I', stub, 0x3C, 0x80)
    up = lambda n: (n + 15) & ~15
    names = b'\x07FONTDIR'
    rt = 2 + 2 * (8 + 12) + 2 + len(names) + 1
    res_name = b'\x07FONTRES\0\0\0'
    desc = ('FONTRES 100,96,%d : %s' % (dpi_y, face)).encode()
    nonres = bytes([len(desc)]) + desc + b'\0\0\0'
    t0 = 0x40
    t1 = t0 + rt
    t2 = t1 + len(res_name)
    body = 0x80 + t2 + 2
    a_dir = up(body + len(nonres))
    a_font = up(a_dir + len(entry))
    table_ = struct.pack('<H', shift)
    table_ += struct.pack('<HHI', 0x8007, 1, 0) + struct.pack('<HHHHI', a_dir >> 4, up(len(entry)) >> 4, 0x0C50, 2 + 40 + 2, 0)
    table_ += struct.pack('<HHI', 0x8008, 1, 0) + struct.pack('<HHHHI', a_font >> 4, up(len(data)) >> 4, 0x1C30, 0x8001, 0)
    table_ += struct.pack('<H', 0) + names + b'\0'
    assert len(table_) == rt
    ne = struct.pack('<2sBBHHIHHHHIIHHHHHHHHIHHHBBHHHH', b'NE', 5, 10, t2, 2, 0, 0x8000, 0, 0, 0, 0, 0,
                     0, 0, len(nonres), t0, t0, t1, t2, t2, body, 0, shift, 0, 2, 0, 0, 0, 0, 0x300)
    assert len(ne) == 0x40, len(ne)
    f = bytes(stub) + ne + table_ + res_name + b'\0\0' + nonres
    f = f.ljust(a_dir, b'\0') + entry
    f = f.ljust(a_font, b'\0') + data
    return f.ljust(up(len(f)), b'\0')


if __name__ == '__main__':
    for h in (12, 8):
        for fixed, name, face in ((False, 'pvsys', 'System'), (True, 'pvfix', 'Fixedsys')):
            b = system(h, fixed, face)
            open(os.path.join(OUT, '%s%d.fon' % (name, h)), 'wb').write(b)
            print('%s%d.fon %d bytes' % (name, h, len(b)))
