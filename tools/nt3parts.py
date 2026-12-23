"""Window parts (OBM_* bitmaps) for NT 3.x.

Drawn here in the sizes that Windows 3.x used on VGA, EGA, Hercules and CGA; nothing
is copied from Windows. parts(kind) gives {id: (bits per pixel, rows)}, where a
row is a list of colour indexes: 0 black, 7 dark gray, 8 gray, 15 white.
"""

# kind: size of arrows (vertical, horizontal), min/max box, close, bevel, metrics
KINDS = {
    'vga':  ((17, 17), (17, 17), (19, 18), (36, 18), (13, 14), True,  (17, 17, 2, 2, 1, 1, 0, 1, 1)),
    #        up/down   left/right min/max   close     size box
    'ega':  ((17, 14), (18, 14), (19, 16), (36, 16), (18, 14), True,  (14, 18, 2, 2, 1, 1, 0, 1, 1)),
    'herc': ((15, 11), (16, 11), (17, 16), (38, 16), (13, 14), False, (15, 16, 2, 2, 1, 1, 0, 1, 1)),
    'cga':  ((18, 11), (23, 9),  (27, 14), (54, 14), (14, 7),  False, (11, 23, 2, 4, 1, 2, 0, 2, 1)),
}


def grid(w, h, c):
    return [[c] * w for _ in range(h)]


def box(g, x0, y0, x1, y1, c):
    for y in range(y0, y1 + 1):
        for x in range(x0, x1 + 1):
            g[y][x] = c


def frame(g, x0, y0, x1, y1, c):
    box(g, x0, y0, x1, y0, c)
    box(g, x0, y1, x1, y1, c)
    box(g, x0, y0, x0, y1, c)
    box(g, x1, y0, x1, y1, c)


def bars(widths):
    """Rows of the given widths, centred: a set of points and its size."""
    w = max(widths)
    return {(x, y) for y, n in enumerate(widths) for x in range((w - n) // 2, (w - n) // 2 + n)}, w, len(widths)


def turn(s):
    p, w, h = s
    return {(y, x) for x, y in p}, h, w


def mirror(s, flip_x):
    p, w, h = s
    return {(w - 1 - x, y) if flip_x else (x, h - 1 - y) for x, y in p}, w, h


def put(g, s, x0, y0, x1, y1, c):
    """Draws s in the middle of the rectangle."""
    p, w, h = s
    ox, oy = x0 + (x1 - x0 + 1 - w) // 2, y0 + (y1 - y0 + 1 - h) // 2
    for x, y in p:
        g[oy + y][ox + x] = c


def button(w, h, down, bevel, full):
    """A button face; full: black frame all around, else only at the left."""
    if not bevel:
        g = grid(w, h, 0 if down else 15)
        if full:
            frame(g, 0, 0, w - 1, h - 1, 0)
        else:
            box(g, 0, 0, 0, h - 1, 0)
        return g
    g = grid(w, h, 8)
    x0, y0, x1, y1 = (1, 1, w - 2, h - 2) if full else (1, 0, w - 1, h - 1)
    if full:
        frame(g, 0, 0, w - 1, h - 1, 0)
    else:
        box(g, 0, 0, 0, h - 1, 0)
    if down:
        box(g, x0, y0, x1, y0, 7)
        box(g, x0, y0, x0, y1, 7)
    else:
        box(g, x0, y0, x1, y0, 15)
        box(g, x0, y0, x0, y1, 15)
        box(g, x0 + 1, y1 - 1, x1, y1, 7)
        box(g, x1 - 1, y0 + 1, x1, y1, 7)
        g[y1][x0] = g[y0][x1] = 7
    return g


def ellipse(g, x0, y0, x1, y1, edge, fill, bold=1):
    """An ellipse that touches the rectangle's sides."""
    cx, cy, a, b = (x0 + x1) / 2, (y0 + y1) / 2, (x1 - x0 + 1) / 2, (y1 - y0 + 1) / 2

    def inside(x, y, k):
        return a > k and b > k and ((x - cx) / (a - k)) ** 2 + ((y - cy) / (b - k)) ** 2 <= 1
    pts = {(x, y) for x in range(x0, x1 + 1) for y in range(y0, y1 + 1) if inside(x, y, 0)}
    for x, y in pts:
        near = {(x - i, y) for i in range(-bold, bold + 1)} | {(x, y - i) for i in range(-bold, bold + 1)}
        g[y][x] = edge if near - pts else fill


def line(g, x0, y0, x1, y1, c):
    n = max(abs(x1 - x0), abs(y1 - y0))
    for i in range(n + 1):
        g[y0 + (2 * i * (y1 - y0) + n) // (2 * n)][x0 + (2 * i * (x1 - x0) + n) // (2 * n)] = c


def checkboxes(cw, ch):
    """4 states (off, on, pressed off, pressed on) of check box, radio button, gray box."""
    g = grid(4 * cw, 3 * ch, 1)
    for s in range(4):
        x0, x1, bold, on = s * cw, s * cw + cw - 2, s >= 2, s & 1
        # check box
        frame(g, x0, 0, x1, ch - 1, 0)
        if bold:
            frame(g, x0 + 1, 1, x1 - 1, ch - 2, 0)
        if on:
            line(g, x0 + 2, 1, x1 - 2, ch - 2, 0)
            line(g, x1 - 2, 1, x0 + 2, ch - 2, 0)
        # radio button
        ellipse(g, x0, ch, x1, 2 * ch - 2, 0, 1, 2 if bold and ch > 8 else 1)
        if on:
            ellipse(g, x0 + 4, ch + 2, x1 - 4, 2 * ch - 4, 0, 0)
        # box with a gray inside
        frame(g, x0, 2 * ch, x1, 3 * ch - 1, 0)
        if bold:
            frame(g, x0 + 1, 2 * ch + 1, x1 - 1, 3 * ch - 2, 0)
        for y in range(2 * ch + 1, 3 * ch - 1):
            for x in range(x0 + 1, x1):
                if (x ^ y) & 1:
                    g[y][x] = 0
    return g


def parts(kind):
    vert, horz, mm, close, size, bevel, _ = KINDS[kind]
    cga = kind == 'cga'
    if cga:
        up = bars([2, 6, 10, 2, 2, 2, 2])
        right = turn(bars([1, 1, 3, 3, 5, 5] + [1] * 8))
        small, big = bars([2, 6, 10]), bars([2, 6, 10, 14, 6, 6, 6])
    else:
        up = bars([1, 3, 5, 7] + [3] * (3 if kind == 'herc' else 4))
        right = turn(bars([1, 3, 5, 7] + [3] * 4))
        small, big = bars([1, 3, 5, 7]), bars([1, 3, 5, 7, 9, 3, 3, 3, 3])
    down, left, right = mirror(up, False), right, mirror(right, True)
    small_down, big_down = mirror(small, False), mirror(big, False)
    out = {}

    def arrow(i, sz, shape, state):
        g = button(sz[0], sz[1], state == 'down', bevel, True)
        d = 1 if bevel and state == 'down' else 0
        r = (1 + d, 1 + d, sz[0] - 2 - (0 if d or not bevel else 1), sz[1] - 2 - (0 if d or not bevel else 1))
        if state == 'gray' and bevel:
            put(g, shape, r[0] + 1, r[1] + 1, r[2] + 1, r[3] + 1, 15)
        put(g, shape, *r, 7 if state == 'gray' else 15 if state == 'down' and not bevel else 0)
        out[i] = (4, g)
    for i, sz, shape in ((32753, vert, up), (32752, vert, down), (32751, horz, right), (32750, horz, left)):
        arrow(i, sz, shape, 'up')
        arrow(i - 10, sz, shape, 'down')
        arrow(i - 16, sz, shape, 'gray')

    for i, shapes in ((32749, [small_down]), (32748, [small]), (32747, [small, small_down])):
        for k, press in ((i, False), (i - 3, True)):
            w, h = mm
            g = button(w, h, press, bevel, False)
            c = 15 if press and not bevel else 0
            if len(shapes) == 1:
                put(g, shapes[0], 1, 1, w - 2, h - 2, c)
            else:
                n = shapes[0][2]
                top = (h - 2 * n - 2) // 2
                put(g, shapes[0], 1, top, w - 2, top + n - 1, c)
                put(g, shapes[1], 1, top + n + 2, w - 2, top + 2 * n + 1, c)
            out[k] = (4, g)

    # system menu boxes: main window, then a window inside another
    w, h = close
    g = grid(w, h, 8 if bevel else 15)
    for x0, n in ((0, w // 2 - 5 if not cga else 19), (w // 2, 9 if not cga else 10)):
        x = x0 + (w // 2 - n) // 2
        y = (h - 3) // 2
        if bevel:
            box(g, x + 1, y + 1, x + n, y + 3, 7)
        frame(g, x, y, x + n - 1, y + 2, 0)
        box(g, x + 1, y + 1, x + n - 2, y + 1, 15)
        if kind == 'herc':
            box(g, x + 1, y + 2, x + n, y + 3, 0)
    out[32754] = (4, g)
    out[32766] = (4, grid(size[0], size[1], 8 if bevel else 15))

    # one bit per pixel: 0 black, 1 white
    def mono(w, h, shape=None, mid=None):
        g = grid(w, h, 1)
        if shape:
            put(g, shape, *(mid or (0, 0, w - 1, h - 1)), 0)
        return g
    ov, oh, oz = ((18, 11), (23, 9), (25, 7)) if cga else ((15, 16), (20, 13), (25, 14))
    for i, sz, shape in ((32765, ov, up), (32764, ov, down), (32763, oh, right), (32762, oh, left),
                         (32757, oz, big_down), (32756, oz, big)):
        out[i] = (1, mono(sz[0], sz[1], shape))
    g = mono(oz[0], oz[1], big_down if not cga else down, (0, 0, 12, oz[1] - 1))
    put(g, big if not cga else up, 12, 0, 24, oz[1] - 1, 0)
    out[32755] = (1, g)
    g = mono(50, oz[1])
    for x, n in ((2, 20), (32, 11)):
        frame(g, x, oz[1] // 2 - 1, x + n - 1, oz[1] // 2 + 1, 0)
    out[32767] = (1, g)

    w, h = (18, 9) if cga else (15, 13)                 # size box in a scroll bar's corner
    g = mono(w, h)
    frame(g, 0, 0, w - 1, h - 1, 0)
    box(g, w // 2, 1, w // 2 + 1, h // 2, 0)
    box(g, 1, h // 2, w // 2 + 1, h // 2, 0)
    out[32761] = (1, g)

    w, h = (16, 8) if cga else (14, 14)                 # check mark
    g = mono(w, h)
    for d in (0, 1):
        if cga:
            line(g, 4 + d, 3, 7 + d, 6, 0)
            line(g, 7 + d, 6, 12 + d, 1, 0)
        else:
            line(g, 4 + d, 6, 6 + d, 10, 0)
            line(g, 6 + d, 10, 10 + d, 2, 0)
    out[32760] = (1, g)
    out[32759] = (1, checkboxes(*((16, 8) if cga else (14, 13 if kind == 'vga' else 11))))

    if cga:                                             # rounded button corners
        g = mono(36, 6)
        ellipse(g, 3, 1, 8, 3, 0, 0)
        ellipse(g, 12, 0, 23, 4, 0, 0)
    else:
        g = mono(30, 10)
        ellipse(g, 2, 2, 7, 7, 0, 1)
        ellipse(g, 11, 1, 18, 8, 0, 1, 2)
        box(g, 23, 3, 26, 6, 0)
    out[32758] = (1, g)

    if cga:                                             # submenu arrow, combo box arrow
        out[32739] = (1, mono(5, 8, turn(bars([1, 3, 5])), (1, 1, 3, 7)))
        out[32739] = (1, [r[::-1] for r in out[32739][1]])
        g = mono(10, 10, bars([2, 2, 10, 6, 2]), (0, 0, 9, 5))
        box(g, 0, 8, 9, 8, 0)
    else:
        g = mono(7, 11)
        for x, n in ((1, 9), (2, 7), (3, 5), (4, 3), (5, 1)):
            box(g, x, 5 - n // 2, x, 5 + n // 2, 0)
        out[32739] = (1, g)
        g = mono(7, 9, bars([3, 3, 3, 7, 5, 3, 1]), (0, 0, 6, 6))
        box(g, 0, 8, 6, 8, 0)
    out[32738] = (1, g)
    return out


def metrics(kind):
    return list(KINDS[kind][6])
