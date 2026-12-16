#!/usr/bin/env python3
"""Screen reader for the 320x128 one-bit CONTROLLER framebuffer.

The reader decodes the head's own glyphs out of the supplied head image:
the stock font table at 0x0800590C lists per-font glyph tables and each
glyph record holds its advance width, bit-plane count and bitmap pointer
(column-major, one bit-plane block per plane).  No bitmaps are committed.

Framebuffer layout (notes/HEAD-UI.md): 16 pages of 320 column bytes, index
(y // 8) * 320 + x, bit y % 8 is the pixel at (x, y); 1 is ink.

Geometry comes from the view/painter contracts in target/ui/: adl_panel,
adl_main, adl_home, radar_page, head_panel and the stock class-6 MENU.

    screen = Screen.from_image(Path("work/plan191/release/candidate-head.bin").read_bytes(),
                               framebuffer)
    screen.text(8, 4, font=12)        # arbitrary line decode
    panel = screen.panel()            # panel list/detail/editor structure
    home = screen.home()              # both dual-watch halves
    menu = screen.menu()              # stock top MENU cells
    radar = screen.radar()            # radar scope text + buttons
"""
from __future__ import annotations

from dataclasses import dataclass, field
import struct
from typing import Optional

WIDTH, HEIGHT = 320, 128
FB_BYTES = WIDTH * HEIGHT // 8
FLASH_BASE = 0x08000000
FONT_TABLE = 0x0800590C
PANEL_CONTENT_WIDTH = 283
PANEL_COLS = 26
ADL_BUTTON_X, ADL_BUTTON_W, ADL_BUTTON_H = 224, 56, 28
ADL_AUTO_Y, ADL_BEACON_Y = 18, 98


def fb_pixel(fb: bytes, x: int, y: int) -> int:
    if not (0 <= x < WIDTH and 0 <= y < HEIGHT):
        return 0
    return (fb[(y // 8) * WIDTH + x] >> (y % 8)) & 1


class Glyphs:
    """One stock head font: ASCII glyph column masks, built from the image."""

    def __init__(self, glyphs: dict[str, tuple[int, tuple[int, ...]]]):
        # Stock fonts paint some ASCII pairs with one bitmap (fonts 5, 12 and
        # 15 draw 'I' and 'l' identically).  Keep one canonical character so
        # the reader is deterministic; prefer the lowercase member.
        canonical: dict[tuple[int, tuple[int, ...]], str] = {}
        for char, (width, cols) in glyphs.items():
            key = (width, cols)
            prior = canonical.get(key)
            if prior is None or (char.islower() and not prior.islower()):
                canonical[key] = char
        self.glyphs = {char: (width, cols) for (width, cols), char in canonical.items()}
        self.height = 1 + max(
            (mask.bit_length() - 1 for _w, cols in self.glyphs.values() for mask in cols if mask),
            default=0,
        )
        # A glyph's own ink height is where it ends; comparing only that many
        # rows keeps a stock border or rule just below the glyph from breaking
        # a match.  A blank glyph (space) must see blank across the full font.
        self.by_height: dict[int, dict[int, list[tuple[int, tuple[int, ...], str]]]] = {}
        self.heights: list[int] = []
        for char, (width, cols) in self.glyphs.items():
            mask = 0
            for col in cols:
                mask |= col
            gheight = mask.bit_length() if mask else self.height
            bucket = self.by_height.setdefault(gheight, {})
            bucket.setdefault(cols[0] if cols else 0, []).append((width, cols, char))
            if gheight not in self.heights:
                self.heights.append(gheight)

    def match(self, columns: tuple[int, ...]) -> list[tuple[int, str]]:
        """Glyphs whose column masks are a prefix of `columns`."""
        if not columns:
            return []
        out: list[tuple[int, str]] = []
        first = columns[0]
        for h in self.heights:
            mask = (1 << h) - 1
            bucket = self.by_height[h].get(first & mask)
            if not bucket:
                continue
            for width, cols, char in bucket:
                if len(columns) < width:
                    continue
                if all((columns[i] & mask) == cols[i] for i in range(width)):
                    out.append((width, char))
        return out


def load_fonts(image: bytes) -> dict[int, Glyphs]:
    """Build glyph tables for every stock font with ASCII coverage.

    Fonts 12-14 have a null table entry; the stock text routine maps their
    ASCII glyphs to font 15 (verified by emulating 08040740 for ASCII).
    """
    fonts: dict[int, Glyphs] = {}
    for fid in range(17):
        off = FONT_TABLE - FLASH_BASE + fid * 8
        if off + 8 > len(image):
            continue
        ptr, count, _b6, _b7 = struct.unpack_from("<IHBB", image, off)
        if not ptr or count < 95:
            continue
        table = ptr - FLASH_BASE
        glyphs: dict[str, tuple[int, tuple[int, ...]]] = {}
        for code in range(32, 127):
            index = code - 32
            if index >= count or table + (index + 1) * 8 > len(image):
                continue
            width, planes, bp = struct.unpack_from("<HHI", image, table + index * 8)
            if not width or not planes or planes > 4:
                continue
            start = bp - FLASH_BASE
            data = image[start:start + width * planes]
            if len(data) != width * planes:
                continue
            cols = tuple(
                sum(data[plane * width + x] << (8 * plane) for plane in range(planes))
                for x in range(width)
            )
            glyphs[chr(code)] = (width, cols)
        if glyphs:
            fonts[fid] = Glyphs(glyphs)
    for alias in (12, 13, 14):
        if alias not in fonts and 15 in fonts:
            fonts[alias] = fonts[15]
    return fonts


@dataclass
class PanelRow:
    index: int
    text: str
    inverted: bool
    x: int
    y: int


@dataclass
class PanelView:
    kind: str                       # "list", "detail" or "editor"
    title: str
    rows: list[PanelRow] = field(default_factory=list)
    help: str = ""
    button: Optional[str] = None
    focus: Optional[int] = None     # list row index (0-based) or None
    inverted_rows: list[int] = field(default_factory=list)


@dataclass
class Button:
    x: int
    y: int
    w: int
    h: int
    lines: list[str]
    filled: bool
    focused: bool = False

    @property
    def label(self) -> str:
        return " ".join(line for line in self.lines if line)


@dataclass
class HomeSide:
    side: int
    x: int
    width: int
    present: bool = False
    status: str = ""
    warn: bool = False
    call: str = ""
    info: str = ""
    age: str = ""
    channel: str = ""
    message: str = ""
    detail: str = ""
    heard: str = ""
    event: str = ""
    event_lines: list[str] = field(default_factory=list)


@dataclass
class HomeView:
    sides: list[HomeSide]
    softkeys: list[str] = field(default_factory=list)

    def side(self, band: int) -> HomeSide:
        return self.sides[band]


@dataclass
class MenuView:
    title: str
    page: str
    cells: list[tuple[int, int, str]] = field(default_factory=list)

    @property
    def labels(self) -> list[str]:
        return [text for _x, _y, text in self.cells if text]


@dataclass
class RadarView:
    title: str
    call: str
    rows: list[str]
    buttons: list[Button]


class Screen:
    """Read structure from a 320x128 head framebuffer."""

    def __init__(self, framebuffer: bytes, fonts: dict[int, Glyphs]):
        if len(framebuffer) != FB_BYTES:
            raise ValueError(f"framebuffer is {len(framebuffer)} bytes, expected {FB_BYTES}")
        self.fb = framebuffer
        self.fonts = fonts
        self._band_cache: dict[tuple[int, int, int, int], list[int]] = {}

    @classmethod
    def from_image(cls, image: bytes, framebuffer: bytes) -> "Screen":
        return cls(framebuffer, load_fonts(image))

    # --- pixels and bands -------------------------------------------------
    def pixel(self, x: int, y: int) -> int:
        return fb_pixel(self.fb, x, y)

    def _column_masks(self, x: int, width: int, y: int, height: int) -> list[int]:
        key = (x, width, y, height)
        cached = self._band_cache.get(key)
        if cached is not None:
            return cached
        if x < 0:
            width += x
            x = 0
        if y < 0 or y >= HEIGHT:
            self._band_cache[key] = []
            return []
        limit = min(WIDTH, x + max(0, width))
        page0, shift = y // 8, y % 8
        page1 = min(15, (y + height - 1) // 8)
        mask = (1 << height) - 1
        fb = self.fb
        out = []
        for col in range(x, limit):
            value = fb[page0 * WIDTH + col] >> shift
            if page1 > page0:
                value |= fb[(page0 + 1) * WIDTH + col] << (8 - shift)
            if page1 > page0 + 1:
                value |= fb[(page0 + 2) * WIDTH + col] << (16 - shift)
            out.append(value & mask)
        self._band_cache[key] = out
        return out

    # --- text decoding ----------------------------------------------------
    def _decode_from(self, cols: list[int], start: int, font: Glyphs) -> tuple[str, int]:
        """Decode left-aligned text starting at column offset `start`.

        Proportional fonts have glyphs whose column masks are a prefix of a
        wider glyph (the leading blank column makes several candidates match
        at one pen position).  Use a small right-to-left DP: each candidate
        continues at its advance width and the longest valid continuation
        wins; a mismatch simply ends the run.
        """
        end = len(cols)
        memo: dict[int, tuple[str, int]] = {}

        def best(at: int) -> tuple[str, int]:
            if at >= end or not any(cols[at:]):
                return "", at
            cached = memo.get(at)
            if cached is not None:
                return cached
            winner = ("", at)
            for width, char in font.match(tuple(cols[at:])):
                tail, stop = best(at + width)
                text = char + tail
                # Prefer longer coverage; same length prefers non-space ink.
                if (len(text), text.strip() != "") > (len(winner[0]), winner[0].strip() != ""):
                    winner = (text, stop)
                elif len(text) == len(winner[0]) and text and winner[0] == "":
                    winner = (text, stop)
            memo[at] = winner
            return winner

        return best(start)

    def text(self, x: int, y: int, font: int = 12, width: int = WIDTH,
             align: str = "left", xor: int = 0, max_rows: Optional[int] = None) -> str:
        """Decode one text line whose glyph cell top starts at `y`.

        `xor` is the constant background bit-mask for the glyph rows (0 for
        ink on blank, (1 << glyphs.height) - 1 for holes in a filled rect,
        a small mask for an underline crossing the first glyph row).
        `max_rows` clips the band when a border/rule sits in the font's last
        rows (e.g. a button's bottom border crossing the last text line).
        """
        glyphs = self.fonts.get(font)
        if glyphs is None:
            return ""
        height = glyphs.height if max_rows is None else min(glyphs.height, max_rows)
        clip = (1 << height) - 1
        cols = [(c ^ xor) & clip for c in self._column_masks(x, width, y, glyphs.height)]
        if align == "left":
            return self._decode_from(cols, 0, glyphs)[0].rstrip()
        # Centered or right: find the unique pen position whose decoded cells
        # cover every ink column in the region and start with a real glyph.
        if not any(cols):
            return ""
        best = None
        for start in range(0, len(cols)):
            line, end = self._decode_from(cols, start, glyphs)
            line = line.rstrip()
            if not line or line[0] == " ":
                continue
            cell_end = start
            for char in line:
                entry = glyphs.glyphs.get(char)
                if entry is None:
                    break
                cell_end += entry[0]
            if align == "center":
                score = abs((start + cell_end) / 2.0 - width / 2.0)
            else:
                score = abs(cell_end - width)
            # Prefer the starter that decodes the longest real string (exact
            # glyph matching rejects wrong pen positions); ties go to the
            # closest alignment.
            key = (len(line.replace(" ", "")), -score)
            if best is None or key > best[0]:
                best = (key, line)
        return best[1] if best else ""

    def _fill_mask(self, y: int, height: int, top: int, bottom: int) -> int:
        """Background bit-mask where rows overlap a filled rectangle."""
        lo = max(y, top) - y
        hi = min(y + height - 1, bottom) - y
        if hi < lo:
            return 0
        return ((1 << (hi - lo + 1)) - 1) << lo

    def _row_filled(self, x: int, y: int, height: int, width: int = 3) -> bool:
        """True when a solid ink background occupies the band."""
        total = 0
        for yy in range(max(0, y), min(HEIGHT, y + height)):
            for xx in range(max(0, x), min(WIDTH, x + width)):
                total += self.pixel(xx, yy)
        return total * 2 > (min(HEIGHT, y + height) - max(0, y)) * width

    def _button_present(self, x: int, y: int, w: int, h: int) -> bool:
        # Both filled and outlined buttons have a 2-pixel border; require the
        # vertical sides too so a horizontal page rule is not mistaken for a
        # button top.
        return (self.pixel(x + 1, y) and self.pixel(x + w - 2, y) and
                self.pixel(x, y + 2) and self.pixel(x + w - 1, y + 2) and
                self.pixel(x, y + h - 3) and self.pixel(x + w - 1, y + h - 3))

    def _button(self, x: int, y: int, w: int, h: int, ys: list[int],
                filled: bool, focused: bool) -> Optional[Button]:
        if not self._button_present(x, y, w, h):
            return None
        lines = []
        xor = (1 << self.fonts[12].height) - 1 if filled else 0
        for line_y in ys:
            # Region is the button interior minus the border.
            line = self.text(x + 2, line_y, font=12, width=w - 4, align="center",
                             xor=xor)
            lines.append(line)
        return Button(x, y, w, h, [line for line in lines if line], filled, focused)

    # --- panel (adl_panel / adl_main layout) ------------------------------
    def _panel_candidate(self, kind: str) -> PanelView:
        title = self.text(8, 4, font=12, width=PANEL_CONTENT_WIDTH - 8)
        view = PanelView(kind=kind, title=title)
        glyph = self.fonts[12]
        filled_mask = (1 << glyph.height) - 1
        if kind == "list":
            for i in range(5):
                y = 24 + 17 * i
                x = 8
                inverted = self._row_filled(5, y - 1, 14)
                xor = filled_mask if inverted else 0
                text = self.text(x, y, font=12, width=274, xor=xor)
                view.rows.append(PanelRow(i, text, inverted, x, y))
                if inverted:
                    view.inverted_rows.append(i)
            view.focus = view.inverted_rows[0] if view.inverted_rows else None
        else:
            for i in range(4):
                x = 12 if kind == "detail" else 8
                y = 25 + 19 * i
                xor = 0
                inverted = False
                if kind == "editor" and i == 1:
                    y -= 5                     # cursor belongs with its field
                    # The field underline runs across the first glyph row; only
                    # strip it when it is really there (a plain list/detail page
                    # can have ink from other rows at this baseline).
                    inverted = self._row_filled(4, y, 1, width=200)
                    xor = 1 if inverted else 0
                text = self.text(x, y, font=12, width=270, xor=xor)
                view.rows.append(PanelRow(i, text, inverted, x, y))
                if inverted:
                    view.inverted_rows.append(i)
            view.focus = view.inverted_rows[0] if view.inverted_rows else None
            view.help = self.text(8, 112, font=12, width=270)
        # Panel action rect (225,99,54,26) overlaps the main/radar Beacon
        # button (224,98,56,28); identify the panel rect by its 1 px inset.
        if self.pixel(225, 99) and not self.pixel(224, 98):
            button_xor = (1 << glyph.height) - 1
            view.button = self.text(233, 106, font=12, width=80, xor=button_xor)
        return view

    @staticmethod
    def _panel_score(view: PanelView) -> int:
        score = len(view.title.replace(" ", ""))
        score += sum(len(row.text.replace(" ", "")) for row in view.rows)
        score += len(view.help.replace(" ", ""))
        score += 4 if view.button else 0
        return score

    def panel(self, kind: Optional[str] = None) -> PanelView:
        if kind:
            return self._panel_candidate(kind)
        candidates = [self._panel_candidate(k) for k in ("list", "detail", "editor")]
        winner = max(candidates, key=self._panel_score)
        # A 1.25-style main/list page uses the same list geometry; both
        # detail and editor share x=8/12 rows except row 1, so the editor wins
        # only when its inverted cursor row decodes.
        if winner.kind == "detail":
            editor = candidates[2]
            if editor.rows[1].text and not winner.rows[1].text:
                winner = editor
        return winner

    # --- buttons ----------------------------------------------------------
    def buttons(self, panel: Optional[PanelView] = None) -> list[Button]:
        out: list[Button] = []
        # Main APRS page: Auto (two lines) and Beacon (one line) on the right.
        # Radar uses the same rectangles with NEXT/OPEN; detect text later.
        for y, two_line, name in ((ADL_AUTO_Y, True, "auto"), (ADL_BEACON_Y, False, "beacon")):
            x, w, h = ADL_BUTTON_X, ADL_BUTTON_W, ADL_BUTTON_H
            if not self._button_present(x, y, w, h):
                continue
            filled = self._interior_filled(x, y, w, h)
            focused = bool(self.pixel(x - 2, y + h // 2) and not self.pixel(x - 1, y + h // 2))
            if two_line:
                # Auto: top line at y+3, bottom at y+15 (or single at y+9).
                top = self.text(x + 2, y + 3, font=12, width=w - 4, align="center",
                                xor=((1 << self.fonts[12].height) - 1) if filled else 0,
                                max_rows=10)
                bottom = self.text(x + 2, y + 15, font=12, width=w - 4, align="center",
                                   xor=((1 << self.fonts[12].height) - 1) if filled else 0,
                                   max_rows=10)
                if top or bottom:
                    out.append(Button(x, y, w, h, [l for l in (top, bottom) if l], filled, focused))
                    continue
            line_y = y + (9 if not two_line else 9)
            line = self.text(x + 2, line_y, font=12, width=w - 4, align="center",
                             xor=((1 << self.fonts[12].height) - 1) if filled else 0,
                             max_rows=10 if y == ADL_AUTO_Y else None)
            if line:
                out.append(Button(x, y, w, h, [line], filled, focused))
        if panel is not None and panel.button:
            out.append(Button(225, 99, 54, 26, [panel.button], True, False))
        return out

    def _interior_filled(self, x: int, y: int, w: int, h: int) -> bool:
        ink = total = 0
        for yy in range(y + 3, y + h - 3):
            for xx in range(x + 4, x + w - 4):
                total += 1
                ink += self.pixel(xx, yy)
        return ink * 2 > total

    # --- stock top MENU (class 6) ----------------------------------------
    def menu(self) -> MenuView:
        # Stock MENU paints a filled title strip (title and pager are holes)
        # and outlines the two cell columns between the vertical rules.
        title_xor = (1 << self.fonts[5].height) - 1
        page_xor = (1 << self.fonts[4].height) - 1
        title = self.text(11, 1, font=5, width=80, xor=title_xor)
        page = self.text(258, 4, font=4, width=60, align="right", xor=page_xor)
        view = MenuView(title=title, page=page)
        cell_xor = (1 << self.fonts[5].height) - 1
        for x, sample_x in ((25, 122), (167, 264)):
            for row in range(4):
                y = 24 + 28 * row
                filled = self._row_filled(sample_x, y - 2, 16, width=6)
                text = self.text(x, y, font=5, width=112,
                                 xor=cell_xor if filled else 0)
                view.cells.append((x, y, text))
        return view

    # --- dual-watch home + APRS side -------------------------------------
    def home(self) -> HomeView:
        sides = [self._home_side(0), self._home_side(1)]
        softkeys = self._softkeys()
        return HomeView(sides, softkeys)

    def _home_side(self, side: int) -> HomeSide:
        x0 = 160 if side else 0
        w = 160 if side else 159
        glyph = self.fonts[12]
        filled_mask = (1 << glyph.height) - 1
        out = HomeSide(side=side, x=x0, width=w)
        # Warning bar: filled rect at y=19..31 with inverted text at y=21.
        warn = self._row_filled(x0 + 1, 20, 11, width=6)
        normal_status = self.text(x0 + 2, 21, font=12, width=w - 4)
        # Warning bar rect is y=19..31 (13 rows); a glyph drawn at y=21 spans
        # y=21..32, so the last row is outside the fill.
        warn_xor = self._fill_mask(21, glyph.height, 19, 31)
        warn_status = self.text(x0 + 2, 21, font=12, width=w - 4, xor=warn_xor)
        out.warn = warn
        out.status = warn_status if warn else normal_status
        # Beacon heard event replaces the body.  Its title line is XORed by
        # adl_home, so it is holes in a filled bar; try both backgrounds.
        event_xor = (1 << self.fonts[8].height) - 1
        event_title = (self.text(x0, 32, font=8, width=w, align="center", xor=event_xor)
                       or self.text(x0, 32, font=8, width=w, align="center"))
        if event_title.strip() == "Beacon heard":
            out.present = True
            out.event = event_title.strip()
            lines = [
                event_title.strip(),
                self.text(x0, 55, font=12, width=w, align="center"),
                self.text(x0, 68, font=5, width=w, align="center"),
                self.text(x0, 86, font=12, width=w, align="center"),
            ]
            out.event_lines = [line for line in lines if line]
            return out
        # Ordinary side: station present or channel view, plus heard/detail.
        call = self.text(x0 + 2, 33, font=8, width=w - 50)
        station_event = self._row_filled(x0 + 1, 32, 15, width=4)
        if station_event:
            call = self.text(x0 + 2, 33, font=8, width=w - 50,
                             xor=(1 << self.fonts[8].height) - 1)
        if call:
            if station_event:
                out.event = "station"
            out.call = call
            out.info = self.text(x0 + 2, 52, font=5, width=w - 50)
            out.age = self.text(x0 + 2, 67, font=12, width=w - 50)
            out.present = bool(out.status or call or out.warn)
        else:
            channel = self.text(x0 + 2, 36, font=8, width=w - 50)
            if not channel:
                channel = self.text(x0 + 2, 36, font=12, width=w - 50)
            out.channel = channel
            out.message = self.text(x0 + 2, 56, font=12, width=w - 4)
            out.present = bool(out.status or channel or out.warn)
        out.heard = self.text(x0 + 2, 81, font=12, width=w - 4)
        out.detail = self.text(x0 + 2, 93, font=12, width=w - 4)
        return out

    def _softkeys(self) -> list[str]:
        """Soft-key labels on the bottom strip (y >= 109), left to right.

        The stock home painter draws six boxes at fixed x positions and
        centered labels at y=113 in font 10 (uppercase/digits/punctuation).
        A focused/selected label is holes in a filled box.
        """
        labels: list[str] = []
        boxes = ((0, 45), (49, 49), (104, 49), (159, 49), (214, 49), (269, 49))
        glyph = self.fonts.get(10)
        if glyph is None:
            return labels
        filled_mask = (1 << glyph.height) - 1
        for x, w in boxes:
            filled = self._row_filled(x + 4, 112, 12, width=6)
            text = self.text(x + 3, 113, font=10, width=w - 6, align="center",
                             xor=filled_mask if filled else 0)
            if text:
                labels.append(text)
            else:
                labels.append("")
        return labels

    # --- radar page -------------------------------------------------------
    def radar(self) -> RadarView:
        glyph = self.fonts[12]
        rows = []
        # adl_row x=125 at y=5+20*i for page rows 0,2,3,4,5,6.
        y_list = [5 + 20 * i for i in range(6)]
        for i, y in enumerate(y_list):
            font = 5 if i == 1 and self.text(125, y, font=5, width=180) else 12
            rows.append(self.text(125, y, font=font, width=190))
        filled_mask = (1 << self.fonts[12].height) - 1
        buttons: list[Button] = []
        for y, label_y in ((ADL_AUTO_Y, 23), (ADL_BEACON_Y, 105)):
            if self._button_present(ADL_BUTTON_X, y, ADL_BUTTON_W, ADL_BUTTON_H):
                line = self.text(ADL_BUTTON_X + 2, label_y, font=12, width=ADL_BUTTON_W - 4,
                                 align="center", xor=filled_mask)
                buttons.append(Button(ADL_BUTTON_X, y, ADL_BUTTON_W, ADL_BUTTON_H,
                                      [line] if line else [], True, False))
        return RadarView(rows[0] if rows else "", rows[1] if len(rows) > 1 else "",
                         rows, buttons)
