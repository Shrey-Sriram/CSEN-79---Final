"""Build a four-page, vector PDF overview of the project's data structures."""

from pathlib import Path
import math
import re
from zipfile import ZIP_DEFLATED, ZipFile
from xml.sax.saxutils import escape

from PIL import Image, ImageDraw, ImageFont


ROOT = Path(__file__).resolve().parents[1]
OUT = ROOT / "output"
PREVIEW = OUT / "preview"
W, H = 960, 540
SCALE = 2

BG = (21, 25, 31)
CARD = (31, 37, 45)
CARD2 = (39, 46, 55)
ORANGE = (255, 135, 88)
INK = (246, 243, 238)
MUTED = (184, 190, 197)
FAINT = (112, 122, 132)
YELLOW = (255, 210, 110)
BLACK = (23, 25, 27)
WHITE = (250, 248, 244)

def _first_font(*paths):
    """Arial on Windows, macOS or Linux (first path that exists)."""
    for path in paths:
        if Path(path).exists():
            return Path(path)
    raise FileNotFoundError("Arial not found; install it or edit FONT_REG/FONT_BOLD")


FONT_REG = _first_font(r"C:\Windows\Fonts\arial.ttf",
                       "/System/Library/Fonts/Supplemental/Arial.ttf",
                       "/usr/share/fonts/truetype/msttcorefonts/Arial.ttf")
FONT_BOLD = _first_font(r"C:\Windows\Fonts\arialbd.ttf",
                        "/System/Library/Fonts/Supplemental/Arial Bold.ttf",
                        "/usr/share/fonts/truetype/msttcorefonts/Arial_Bold.ttf")


def color_pdf(rgb):
    return " ".join(f"{c / 255:.4f}" for c in rgb)


def esc(text):
    return text.replace("\\", "\\\\").replace("(", "\\(").replace(")", "\\)")


class Page:
    def __init__(self, number, title, subtitle):
        self.ops = []
        self.rect(0, 0, W, H, BG)
        self.rect(760, 0, 200, H, ORANGE)
        self.text(48, 31, "CSEN 79  /  FINAL PROJECT", 11, ORANGE, True)
        self.text(48, 58, title, 29, INK, True)
        self.text(48, 98, subtitle, 13, MUTED)
        self.rect(48, 127, 668, 1, (67, 74, 81))
        self.text(792, 162, f"{number:02d}", 86, BLACK, True)
        self.text(792, 270, "DATA", 13, BLACK, True)
        self.text(792, 290, "STRUCTURE", 13, BLACK, True)
        self.rect(792, 318, 118, 2, BLACK)
        self.text(792, 341, title.upper(), 12, BLACK, True)
        self.text(48, 517, "TEAM 6  |  SUBSCRIPTION ALERT SERVICE", 9, FAINT, True)
        self.text(697, 517, f"{number} / 4", 9, FAINT, True)

    def rect(self, x, y, w, h, fill, stroke=None, sw=1):
        self.ops.append(("rect", x, y, w, h, fill, stroke, sw))

    def line(self, x1, y1, x2, y2, color=FAINT, sw=2, arrow=False):
        self.ops.append(("line", x1, y1, x2, y2, color, sw, arrow))

    def circle(self, cx, cy, r, fill, stroke=None, sw=1):
        self.ops.append(("circle", cx, cy, r, fill, stroke, sw))

    def text(self, x, y, txt, size=14, color=INK, bold=False, align="left"):
        self.ops.append(("text", x, y, txt, size, color, bold, align))

    def text_lines(self, x, y, lines, size=14, color=INK, leading=None, bold=False):
        leading = leading or size * 1.42
        for i, line in enumerate(lines):
            self.text(x, y + i * leading, line, size, color, bold)

    def heading(self, x, y, txt):
        self.text(x, y, txt.upper(), 10, ORANGE, True)

    def box(self, x, y, w, h, title, lines, accent=ORANGE, size=12):
        self.rect(x, y, w, h, CARD, (64, 73, 82), 1)
        self.text(x + 13, y + 12, title, 11, accent, True)
        self.text_lines(x + 13, y + 34, lines, size, INK, size * 1.28)

    def node(self, x, y, w, h, main, sub="", fill=CARD2, accent=ORANGE):
        self.rect(x, y, w, h, fill, accent, 1.6)
        self.text(x + w / 2, y + (10 if sub else h / 2 - 7), main, 13, INK, True, "center")
        if sub:
            self.text(x + w / 2, y + 30, sub, 9, MUTED, False, "center")

    def arrow(self, x1, y1, x2, y2, color=ORANGE, sw=2):
        self.line(x1, y1, x2, y2, color, sw, True)


class PerformancePage:
    """Wide slide template for plots and performance tables."""
    def __init__(self, number, title, subtitle):
        self.ops = []
        self.rect(0, 0, W, H, BG)
        self.rect(0, 0, 12, H, ORANGE)
        self.text(38, 24, "CSEN 79  /  FINAL PROJECT", 10, ORANGE, True)
        self.text(38, 48, title, 26, INK, True)
        self.text(38, 82, subtitle, 11.5, MUTED)
        self.rect(38, 104, 884, 1, (67, 74, 81))
        self.text(38, 520, "TEAM 6  |  SUBSCRIPTION ALERT SERVICE", 8.5, FAINT, True)
        self.text(882, 520, f"{number} / 11", 8.5, FAINT, True, "right")

    def rect(self, x, y, w, h, fill, stroke=None, sw=1):
        self.ops.append(("rect", x, y, w, h, fill, stroke, sw))

    def line(self, x1, y1, x2, y2, color=FAINT, sw=2, arrow=False):
        self.ops.append(("line", x1, y1, x2, y2, color, sw, arrow))

    def text(self, x, y, txt, size=14, color=INK, bold=False, align="left"):
        self.ops.append(("text", x, y, txt, size, color, bold, align))

    def image(self, path, x, y, w, h):
        self.ops.append(("image", str(path), x, y, w, h))


def make_performance_pages():
    plots = ROOT / "results" / "plots"
    pages = []

    p = PerformancePage(5, "M1  /  Operation counts per command",
                        "Average and maximum work per command at 100k subscriptions (results/m1.csv), for the structure each command uses.")
    # A compact, readable comparison table; all figures are from the current results.csv.
    headers = [(50, "STRUCTURE / COMMAND"), (290, "AVG COMPARISONS"), (430, "MAX COMPARISONS"),
               (560, "AVG VISITS"), (700, "MAX VISITS"), (820, "NOTE")]
    for x, label in headers:
        p.text(x, 132, label, 9, ORANGE, True)
    rows = [
        ("DList  ·  W2 PUB", "custom", "0", "0", "3,322", "19,173", "list walk"),
        ("", "std::list", "0", "0", "3,322", "19,173", "same visits"),
        ("TopicTrie  ·  W1 PUB", "custom", "32.3", "62", "35.2", "65", "sibling scans"),
        ("", "unordered_map", "2.9", "3", "3.0", "3", "one hash per prefix"),
        ("AvlTree  ·  W3 PRICE", "custom", "459", "66,092", "459", "66,091", "range walk"),
        ("", "std::map", "16.0", "20", "443", "66,074", "same keys reached"),
    ]
    y0, rh = 158, 48
    for i, row in enumerate(rows):
        y = y0 + i * rh
        if i % 2 == 0:
            p.rect(42, y - 5, 875, 42, CARD)
        struct, impl, comp, visits, allocs, moves, note = row
        p.text(50, y, struct, 10.5, INK, True)
        p.text(50, y + 17, impl, 9, MUTED)
        for x, value in [(290, comp), (430, visits), (560, allocs), (700, moves), (820, note)]:
            p.text(x, y + 7, value, 9.5, INK if x != 820 else MUTED, x != 820)
    p.rect(42, 454, 875, 48, (50, 43, 39), ORANGE, 1)
    p.text(56, 462, "Interpretation", 9, ORANGE, True)
    p.text(56, 478, "Both lists walk every subscriber. The trie scans sibling chains (about 10x the map's comparisons). AVL counts a check per key in range.", 10, INK)
    p.text(56, 492, "TICK, INBOX and HISTORY touch none of the three structures. Every command type is in results/m1.csv.", 8.5, MUTED)
    pages.append(p)

    workload_info = [
        ("W1  /  Realistic topic popularity", "Zipf-distributed subscriptions over topic leaves; includes broad parent topics and mixed service events.", "M2_W1.png"),
        ("W2  /  Hot topic", "Half of subscribers follow one topic, stressing publish fan-out and long subscriber lists.", "M2_W2.png"),
        ("W3  /  Price storm", "Most subscriptions set thresholds on one item; prices fall in steps and cross those thresholds.", "M2_W3.png"),
    ]
    for number, (title, description, filename) in enumerate(workload_info, 6):
        p = PerformancePage(number, f"M2  /  Scaling  ·  {title}",
                            f"{description}  " + ("Measured N = 1k, 10k, 100k (1M needs tens of GB for this workload)." if "W2" in title else "Measured N = 1k, 10k, 100k, 1M."))
        p.image(plots / filename, 20, 112, 920, 399)
        pages.append(p)

    p = PerformancePage(9, "M3  /  One structure swapped at a time",
                        "Whole-service time per command at 100k subscriptions; the other two custom structures stay in place.")
    p.image(plots / "M3_alternative_comparison.png", 20, 112, 920, 385)
    p.text(40, 500, "Every swap is within about 7% (close to run-to-run noise): alert delivery dominates whole-service time. Predicted ours/STL: 1.1, 1.4, 1.8.", 9.5, INK)
    pages.append(p)

    p = PerformancePage(10, "M4  /  Adversarial workloads",
                        "Each test stresses a known weakness; only the named structure changes to its STL alternative.")
    cols = [(52, "STRUCTURE / STRESS"), (430, "CUSTOM ns / cmd"), (570, "STL ns / cmd"), (700, "STL / CUSTOM"), (825, "OBSERVED RESULT")]
    for x, label in cols:
        p.text(x, 139, label, 8.8, ORANGE, True)
    m4rows = [
        ("DList / std::list", "100k users; 10 hot-topic publishes", "5,794", "5,608", "0.968×", "within 3%"),
        ("TopicTrie / unordered_map", "10k siblings; publish first child 1k times", "32,913", "386", "0.0117×", "trie 85x slower"),
        ("AvlTree / std::map", "100k sorted thresholds; large price drop", "574", "575", "1.002×", "tie: AVL stays balanced"),
    ]
    for i, row in enumerate(m4rows):
        y = 178 + i * 83
        p.rect(42, y - 7, 875, 72, CARD if i % 2 == 0 else CARD2)
        p.text(54, y, row[0], 10, INK, True)
        p.text(54, y + 20, row[1], 8.5, MUTED)
        p.text(430, y + 13, row[2], 10, INK, True)
        p.text(570, y + 13, row[3], 10, INK, True)
        p.text(700, y + 13, row[4], 10, ORANGE, True)
        p.text(825, y + 13, row[5], 8.5, INK)
    p.rect(42, 442, 875, 62, (50, 43, 39), ORANGE, 1)
    p.text(55, 452, "Why the trie loses this case", 9, ORANGE, True)
    p.text(55, 471, "Its first-created child is at the end of the sibling chain: about 60.0M segment comparisons vs 1k map key comparisons.", 9.5, INK)
    p.text(55, 488, "Both list variants still visit 1M subscribers across the 10 publishes; the AVL/map price timings stay close.", 9, MUTED)
    pages.append(p)

    p = PerformancePage(11, "M5  /  Bytes per stored element",
                        "sizeof of each node plus its extra heap block on this compiler (bench --m5, results/m5.csv).")
    cols = [(54, "PAIR / ELEMENT"), (480, "CUSTOM BYTES"), (610, "STL BYTES"), (740, "STL CHANGE"), (850, "READING")]
    for x, label in cols:
        p.text(x, 139, label, 8.8, ORANGE, True)
    m5rows = [
        ("DList / std::list", "per subscriber id (id + 2 pointers)", "24", "24", "0%", "same node"),
        ("TopicTrie / unordered_map", "per topic (node + its subscriber list)", "152", "72", "−53%", "bigger list object"),
        ("AvlTree / std::map", "per threshold (node + one-id vector)", "80", "56", "−30%", "extra vector block"),
    ]
    for i, row in enumerate(m5rows):
        y = 178 + i * 83
        p.rect(42, y - 7, 875, 72, CARD if i % 2 == 0 else CARD2)
        p.text(54, y, row[0], 10, INK, True)
        p.text(54, y + 20, row[1], 8.5, MUTED)
        p.text(480, y + 13, row[2], 10, INK)
        p.text(610, y + 13, row[3], 10, INK)
        p.text(740, y + 13, row[4], 10, ORANGE, True)
        p.text(850, y + 13, row[5], 8.5, INK)
    p.rect(42, 442, 875, 62, (50, 43, 39), ORANGE, 1)
    p.text(55, 452, "How to read this", 9, ORANGE, True)
    p.text(55, 471, "At 100k elements: lists 2.4 MB each; topics 15.2 vs 7.2 MB; thresholds 8.0 vs 5.6 MB.", 9.5, INK)
    p.text(55, 488, "Whole-process peak memory (Windows, results/memory.csv) differed by only 0.4-2.4%: shared service state dominates.", 9, MUTED)
    pages.append(p)
    return pages


def make_pages():
    pages = []

    p = Page(1, "Doubly linked list", "DList stores subscriber IDs at one exact topic.")
    p.rect(48, 148, 668, 202, CARD)
    p.text(68, 164, "ONE TOPIC'S SUBSCRIBERS", 10, MUTED, True)
    p.text(99, 198, "head", 10, ORANGE, True)
    p.text(588, 198, "tail", 10, ORANGE, True)
    p.node(87, 215, 142, 52, "ID 17", "prev: null")
    p.node(300, 215, 142, 52, "ID 24", "saved handle")
    p.node(513, 215, 142, 52, "ID 31", "next: null")
    # Two links between each pair show the next and prev pointers.
    p.arrow(229, 231, 300, 231, MUTED, 1.5)
    p.arrow(300, 252, 229, 252, MUTED, 1.5)
    p.arrow(442, 231, 513, 231, MUTED, 1.5)
    p.arrow(513, 252, 442, 252, MUTED, 1.5)
    p.text(248, 219, "next", 8, MUTED)
    p.text(248, 255, "prev", 8, MUTED)
    p.text(461, 219, "next", 8, MUTED)
    p.text(461, 255, "prev", 8, MUTED)
    p.rect(245, 294, 254, 37, (50, 43, 39), ORANGE, 1)
    p.text(372, 306, "subscription record keeps this node pointer", 10, INK, False, "center")
    p.arrow(372, 294, 372, 269, ORANGE, 1.6)
    p.heading(48, 369, "What the service does")
    p.text_lines(48, 390, [
        "PUB walks the list to visit each subscriber. UNSUB uses the saved handle to reach one node,",
        "relinks its neighbors, then deletes it. The handle is a node address, not a position or user ID."
    ], 12, INK, 17)
    p.box(48, 435, 153, 66, "APPEND", ["push_back: O(1)"])
    p.box(211, 435, 153, 66, "REMOVE", ["erase(handle): O(1)"])
    p.box(374, 435, 153, 66, "VISIT ALL", ["s subscribers: O(s)"])
    p.box(537, 435, 179, 66, "SEARCH BY ID", ["without handle: O(s)"], accent=YELLOW)
    pages.append(p)

    p = Page(2, "Topic trie", "TopicTrie routes publications through topic prefixes.")
    p.rect(48, 148, 668, 206, CARD)
    p.text(68, 164, "TOPIC PATH: news/sports/soccer", 10, MUTED, True)
    p.node(78, 214, 76, 40, "root", fill=CARD)
    p.node(207, 214, 92, 40, "news")
    p.node(378, 184, 96, 40, "sports")
    p.node(378, 268, 96, 40, "weather", fill=CARD, accent=FAINT)
    p.node(567, 184, 105, 40, "soccer")
    p.arrow(154, 234, 207, 234, ORANGE, 2)
    p.arrow(299, 228, 378, 204, ORANGE, 2)
    p.arrow(299, 239, 378, 284, FAINT, 1.5)
    p.arrow(474, 204, 567, 204, ORANGE, 2)
    p.rect(193, 275, 120, 29, (50, 43, 39), ORANGE, 1)
    p.text(253, 283, "payload list: IDs", 9, INK, False, "center")
    p.rect(366, 228, 120, 29, (50, 43, 39), ORANGE, 1)
    p.text(426, 236, "payload list: IDs", 9, INK, False, "center")
    p.rect(558, 228, 120, 29, (50, 43, 39), ORANGE, 1)
    p.text(618, 236, "payload list: IDs", 9, INK, False, "center")
    p.text(69, 327, "Child lookup scans a linked sibling chain in this implementation.", 10, MUTED)
    p.heading(48, 376, "Publication behavior")
    p.text_lines(48, 397, [
        "PUB walks root -> news -> sports -> soccer and visits subscriber lists attached to those",
        "prefixes. The service then keeps the deepest matching subscription per user."
    ], 12, INK, 17)
    p.box(48, 436, 322, 55, "PATH LOOKUP / INSERT", ["O(L + sum b_i) segment checks"], size=11)
    p.box(382, 436, 334, 55, "PUBLISH FAN-OUT", ["O(L + sum b_i + S) list visits"], accent=YELLOW, size=11)
    p.text(49, 495, "L = topic characters; b_i = siblings checked at segment i; S = IDs in matched prefix lists.", 8.5, MUTED)
    pages.append(p)

    p = Page(3, "AVL price tree", "AvlTree indexes Below subscriptions by price threshold.")
    p.rect(48, 148, 668, 211, CARD)
    p.text(68, 164, "BALANCED SEARCH TREE (KEY = -THRESHOLD, THEN SUBSCRIPTION ID)", 9.5, MUTED, True)
    # Tree edges first, then nodes.
    p.line(382, 219, 230, 250, MUTED, 1.5)
    p.line(397, 219, 538, 250, MUTED, 1.5)
    p.line(218, 286, 144, 316, MUTED, 1.5)
    p.line(242, 286, 310, 316, MUTED, 1.5)
    p.line(526, 286, 455, 316, MUTED, 1.5)
    p.line(550, 286, 627, 316, MUTED, 1.5)
    for cx, cy, price, key in [
        (390, 204, "$500", "key -500"), (230, 265, "$600", "key -600"),
        (540, 265, "$400", "key -400"), (140, 326, "$700", ""),
        (315, 326, "$550", ""), (450, 326, "$450", ""), (630, 326, "$300", "")
    ]:
        p.circle(cx, cy, 29, CARD2, ORANGE, 1.6)
        p.text(cx, cy - (9 if key else 6), price, 10.5, INK, True, "center")
        if key:
            p.text(cx, cy + 7, key, 7.5, MUTED, False, "center")
    p.rect(48, 374, 668, 43, (50, 43, 39), ORANGE, 1)
    p.text(382, 389, "Example: price drops $620 -> $480. The range finds $600, $550, and $500 thresholds.", 12, INK, True, "center")
    p.text(382, 405, "Key = (-threshold, ID); crossing rule: new price < t <= previous price.", 9, MUTED, False, "center")
    p.box(48, 428, 207, 66, "INSERT / ERASE / FIND", ["O(log n)"], size=12)
    p.box(268, 428, 207, 66, "CROSSED RANGE", ["O(log n + k)"], accent=YELLOW, size=12)
    p.box(488, 428, 228, 66, "BALANCE", ["rotations keep height O(log n)"], size=11)
    p.text(49, 497, "n = thresholds for one item; k = thresholds crossed by this price drop.", 8.5, MUTED)
    pages.append(p)

    p = Page(4, "Ring buffer", "RingBuffer keeps only the most recent K inbox alerts.")
    p.rect(48, 148, 668, 202, CARD)
    p.text(68, 164, "LOGICAL ORDER WHEN FULL", 10, MUTED, True)
    p.text(78, 193, "oldest (next to be overwritten)", 9, ORANGE, True)
    p.text(570, 193, "newest", 9, ORANGE, True)
    labels = ["Alert 02", "Alert 03", "Alert 04", "Alert 05", "Alert 06"]
    xs = [70, 198, 326, 454, 582]
    for i, (x, label) in enumerate(zip(xs, labels)):
        p.rect(x, 224, 108, 62, (50, 43, 39) if i == 0 else CARD2,
               ORANGE if i == 0 or i == 4 else (79, 87, 95), 1.5)
        p.text(x + 54, 247, label, 11, INK, True, "center")
    p.arrow(123, 212, 123, 224, ORANGE, 2)
    p.text(138, 208, "new Alert 07 writes here; Alert 02 drops out", 9, MUTED)
    p.text(70, 313, "Oldest -> newest", 9, MUTED)
    p.text(48, 374, "DELIVER", 10, ORANGE, True)
    p.text(48, 396, "Every alert is pushed into the user's fixed-capacity inbox. Once full, the next push", 12, INK)
    p.text(48, 414, "replaces the oldest slot. INBOX reads from oldest to newest; HISTORY is stored separately.", 12, INK)
    p.box(48, 442, 153, 59, "PUSH", ["O(1) slot update"], size=11)
    p.box(211, 442, 153, 59, "READ ITEM i", ["at_oldest(i): O(1)"], size=10.5)
    p.box(374, 442, 153, 59, "PRINT m ALERTS", ["O(m)"], accent=YELLOW, size=10.5)
    p.box(537, 442, 179, 59, "SPACE", ["O(K) slots per user"], size=11)
    p.pages_note = None
    pages.append(p)

    return pages


def pdf_ops(page):
    out = []
    for op in page.ops:
        if op[0] == "rect":
            _, x, y, w, h, fill, stroke, sw = op
            out.append(f"q {color_pdf(fill)} rg {x} {H-y-h} {w} {h} re f Q")
            if stroke:
                out.append(f"q {color_pdf(stroke)} RG {sw} w {x} {H-y-h} {w} {h} re S Q")
        elif op[0] == "line":
            _, x1, y1, x2, y2, color, sw, arrow = op
            out.append(f"q {color_pdf(color)} RG {sw} w {x1} {H-y1} m {x2} {H-y2} l S Q")
            if arrow:
                a = math.atan2(y2-y1, x2-x1)
                length, spread = 7, 0.48
                pts = [(x2, y2), (x2-length*math.cos(a-spread), y2-length*math.sin(a-spread)),
                       (x2-length*math.cos(a+spread), y2-length*math.sin(a+spread))]
                out.append(f"q {color_pdf(color)} rg {pts[0][0]} {H-pts[0][1]} m {pts[1][0]} {H-pts[1][1]} l {pts[2][0]} {H-pts[2][1]} l h f Q")
        elif op[0] == "circle":
            _, cx, cy, r, fill, stroke, sw = op
            k = 0.5522847498*r
            yb = H-cy
            path = (f"{cx+r} {yb} m {cx+r} {yb+k} {cx+k} {yb+r} {cx} {yb+r} c "
                    f"{cx-k} {yb+r} {cx-r} {yb+k} {cx-r} {yb} c "
                    f"{cx-r} {yb-k} {cx-k} {yb-r} {cx} {yb-r} c "
                    f"{cx+k} {yb-r} {cx+r} {yb-k} {cx+r} {yb} c h")
            out.append(f"q {color_pdf(fill)} rg {path} f Q")
            if stroke:
                out.append(f"q {color_pdf(stroke)} RG {sw} w {path} S Q")
        elif op[0] == "text":
            _, x, y, txt, size, color, bold, align = op
            # Centering is approximated with Helvetica's average glyph width.
            if align == "center":
                x -= len(txt) * size * 0.26
            font = "F2" if bold else "F1"
            baseline = H-y-size*0.82
            out.append(f"BT /{font} {size} Tf {color_pdf(color)} rg 1 0 0 1 {x:.2f} {baseline:.2f} Tm ({esc(txt)}) Tj ET")
    return "\n".join(out).encode("latin-1")


def make_pdf(pages, path):
    objects = [None] * (5 + len(pages) * 2)
    objects[1] = b"<< /Type /Catalog /Pages 2 0 R >>"
    page_refs = []
    objects[3] = b"<< /Type /Font /Subtype /Type1 /BaseFont /Helvetica >>"
    objects[4] = b"<< /Type /Font /Subtype /Type1 /BaseFont /Helvetica-Bold >>"
    for i, page in enumerate(pages):
        content_id = 5 + i * 2
        page_id = content_id + 1
        data = pdf_ops(page)
        objects[content_id] = (f"<< /Length {len(data)} >>\nstream\n".encode("ascii") + data + b"\nendstream")
        objects[page_id] = (f"<< /Type /Page /Parent 2 0 R /MediaBox [0 0 {W} {H}] "
                            f"/Resources << /Font << /F1 3 0 R /F2 4 0 R >> >> "
                            f"/Contents {content_id} 0 R >>").encode("ascii")
        page_refs.append(f"{page_id} 0 R")
    objects[2] = f"<< /Type /Pages /Kids [{' '.join(page_refs)}] /Count {len(pages)} >>".encode("ascii")
    data = bytearray(b"%PDF-1.4\n%\xe2\xe3\xcf\xd3\n")
    offsets = [0]
    for i, obj in enumerate(objects[1:], 1):
        offsets.append(len(data))
        data.extend(f"{i} 0 obj\n".encode("ascii"))
        data.extend(obj)
        data.extend(b"\nendobj\n")
    xref = len(data)
    data.extend(f"xref\n0 {len(objects)}\n0000000000 65535 f \n".encode("ascii"))
    for offset in offsets[1:]:
        data.extend(f"{offset:010d} 00000 n \n".encode("ascii"))
    data.extend(f"trailer\n<< /Size {len(objects)} /Root 1 0 R >>\nstartxref\n{xref}\n%%EOF\n".encode("ascii"))
    path.write_bytes(data)


def draw_previews(pages):
    PREVIEW.mkdir(parents=True, exist_ok=True)
    regular = ImageFont.truetype(str(FONT_REG), 14)
    bold_cache = {}
    reg_cache = {}
    images = []
    for idx, page in enumerate(pages, 1):
        image = Image.new("RGB", (W*SCALE, H*SCALE), BG)
        d = ImageDraw.Draw(image)
        for op in page.ops:
            if op[0] == "image":
                _, path, x, y, w, h = op
                inserted = Image.open(path).convert("RGB").resize((round(w*SCALE), round(h*SCALE)), Image.Resampling.LANCZOS)
                image.paste(inserted, (round(x*SCALE), round(y*SCALE)))
            elif op[0] == "rect":
                _, x, y, w, h, fill, stroke, sw = op
                box = (round(x*SCALE), round(y*SCALE), round((x+w)*SCALE), round((y+h)*SCALE))
                d.rectangle(box, fill=fill, outline=stroke, width=max(1, round(sw*SCALE)) if stroke else 1)
            elif op[0] == "line":
                _, x1, y1, x2, y2, color, sw, arrow = op
                d.line((x1*SCALE, y1*SCALE, x2*SCALE, y2*SCALE), fill=color, width=max(1, round(sw*SCALE)))
                if arrow:
                    a = math.atan2(y2-y1, x2-x1)
                    pts = [(x2*SCALE, y2*SCALE),
                           ((x2-7*math.cos(a-.48))*SCALE, (y2-7*math.sin(a-.48))*SCALE),
                           ((x2-7*math.cos(a+.48))*SCALE, (y2-7*math.sin(a+.48))*SCALE)]
                    d.polygon(pts, fill=color)
            elif op[0] == "circle":
                _, cx, cy, r, fill, stroke, sw = op
                box = ((cx-r)*SCALE, (cy-r)*SCALE, (cx+r)*SCALE, (cy+r)*SCALE)
                d.ellipse(box, fill=fill, outline=stroke, width=max(1, round(sw*SCALE)) if stroke else 1)
            elif op[0] == "text":
                _, x, y, txt, size, color, bold, align = op
                key = (round(size*SCALE), bold)
                cache = bold_cache if bold else reg_cache
                if key not in cache:
                    cache[key] = ImageFont.truetype(str(FONT_BOLD if bold else FONT_REG), key[0])
                font = cache[key]
                xy = (round(x*SCALE), round(y*SCALE))
                if align == "center":
                    d.text(xy, txt, fill=color, font=font, anchor="mt")
                else:
                    d.text(xy, txt, fill=color, font=font)
        out = PREVIEW / f"slide-{idx:02d}.png"
        image.save(out)
        images.append(image.resize((960, 540)))
    columns = 2 if len(images) <= 4 else 3
    rows = math.ceil(len(images) / columns)
    contact = Image.new("RGB", (columns * 960, rows * 540), BG)
    for i, image in enumerate(images):
        contact.paste(image, ((i % columns)*960, (i // columns)*540))
    contact.save(PREVIEW / "contact-sheet.png")


def emu(value):
    return str(round(value * 12700))


def xml_color(rgb):
    return "".join(f"{channel:02X}" for channel in rgb)


def ppt_shape(page, op, shape_id, image_rid=None):
    if op[0] == "image":
        _, path, x, y, w, h = op
        if image_rid is None:
            raise ValueError("Image operation is missing a relationship id")
        name = escape(Path(path).name)
        return (f'<p:pic><p:nvPicPr><p:cNvPr id="{shape_id}" name="{name}"/><p:cNvPicPr><a:picLocks noChangeAspect="1"/></p:cNvPicPr><p:nvPr/></p:nvPicPr>'
                f'<p:blipFill><a:blip r:embed="{image_rid}"/><a:stretch><a:fillRect/></a:stretch></p:blipFill>'
                f'<p:spPr><a:xfrm><a:off x="{emu(x)}" y="{emu(y)}"/><a:ext cx="{emu(w)}" cy="{emu(h)}"/></a:xfrm><a:prstGeom prst="rect"><a:avLst/></a:prstGeom></p:spPr></p:pic>')
    if op[0] == "rect":
        _, x, y, w, h, fill, stroke, sw = op
        line_xml = (f'<a:ln w="{max(1, round(sw*12700))}"><a:solidFill><a:srgbClr val="{xml_color(stroke)}"/></a:solidFill></a:ln>'
                    if stroke else '<a:ln><a:noFill/></a:ln>')
        return (f'<p:sp><p:nvSpPr><p:cNvPr id="{shape_id}" name="Rectangle {shape_id}"/><p:cNvSpPr/><p:nvPr/></p:nvSpPr>'
                f'<p:spPr><a:xfrm><a:off x="{emu(x)}" y="{emu(y)}"/><a:ext cx="{emu(w)}" cy="{emu(h)}"/></a:xfrm>'
                f'<a:prstGeom prst="rect"><a:avLst/></a:prstGeom><a:solidFill><a:srgbClr val="{xml_color(fill)}"/></a:solidFill>{line_xml}</p:spPr></p:sp>')
    if op[0] == "circle":
        _, cx, cy, r, fill, stroke, sw = op
        line_xml = (f'<a:ln w="{max(1, round(sw*12700))}"><a:solidFill><a:srgbClr val="{xml_color(stroke)}"/></a:solidFill></a:ln>'
                    if stroke else '<a:ln><a:noFill/></a:ln>')
        return (f'<p:sp><p:nvSpPr><p:cNvPr id="{shape_id}" name="Ellipse {shape_id}"/><p:cNvSpPr/><p:nvPr/></p:nvSpPr>'
                f'<p:spPr><a:xfrm><a:off x="{emu(cx-r)}" y="{emu(cy-r)}"/><a:ext cx="{emu(2*r)}" cy="{emu(2*r)}"/></a:xfrm>'
                f'<a:prstGeom prst="ellipse"><a:avLst/></a:prstGeom><a:solidFill><a:srgbClr val="{xml_color(fill)}"/></a:solidFill>{line_xml}</p:spPr></p:sp>')
    if op[0] == "line":
        _, x1, y1, x2, y2, color, sw, arrow = op
        left, top = min(x1, x2), min(y1, y2)
        width, height = abs(x2-x1), abs(y2-y1)
        flip_h = ' flipH="1"' if x2 < x1 else ''
        flip_v = ' flipV="1"' if y2 < y1 else ''
        end = '<a:tailEnd type="triangle" w="med" len="med"/>' if arrow else ''
        return (f'<p:cxnSp><p:nvCxnSpPr><p:cNvPr id="{shape_id}" name="Connector {shape_id}"/><p:cNvCxnSpPr/><p:nvPr/></p:nvCxnSpPr>'
                f'<p:spPr><a:xfrm{flip_h}{flip_v}><a:off x="{emu(left)}" y="{emu(top)}"/><a:ext cx="{emu(width)}" cy="{emu(height)}"/></a:xfrm>'
                f'<a:prstGeom prst="line"><a:avLst/></a:prstGeom><a:ln w="{max(1, round(sw*12700))}"><a:solidFill><a:srgbClr val="{xml_color(color)}"/></a:solidFill>{end}</a:ln></p:spPr></p:cxnSp>')
    if op[0] == "text":
        _, x, y, txt, size, color, bold, align = op
        font_size = max(1, round(size*100))
        font = ImageFont.truetype(str(FONT_BOLD if bold else FONT_REG), max(1, round(size*SCALE)))
        width = max(8, font.getlength(txt)/SCALE + 4)
        left = x-width/2 if align == "center" else x
        alignment = "ctr" if align == "center" else "l"
        run = (f'<a:r><a:rPr lang="en-US" sz="{font_size}" b="{1 if bold else 0}" dirty="0"><a:solidFill><a:srgbClr val="{xml_color(color)}"/></a:solidFill>'
               f'<a:latin typeface="Arial"/></a:rPr><a:t xml:space="preserve">{escape(txt)}</a:t></a:r>')
        para = (f'<a:p><a:pPr algn="{alignment}"/><a:pPr/><a:endParaRPr lang="en-US" sz="{font_size}"/></a:p>')
        # The run belongs inside the paragraph; keep the generated text fully editable.
        para = f'<a:p><a:pPr algn="{alignment}"/>{run}<a:endParaRPr lang="en-US" sz="{font_size}"/></a:p>'
        return (f'<p:sp><p:nvSpPr><p:cNvPr id="{shape_id}" name="Text {shape_id}"/><p:cNvSpPr txBox="1"/><p:nvPr/></p:nvSpPr>'
                f'<p:spPr><a:xfrm><a:off x="{emu(left)}" y="{emu(y)}"/><a:ext cx="{emu(width)}" cy="{emu(size*1.5)}"/></a:xfrm>'
                f'<a:prstGeom prst="rect"><a:avLst/></a:prstGeom><a:noFill/><a:ln><a:noFill/></a:ln></p:spPr>'
                f'<p:txBody><a:bodyPr wrap="none" lIns="0" rIns="0" tIns="0" bIns="0" anchor="t"><a:spAutoFit/></a:bodyPr><a:lstStyle/>{para}</p:txBody></p:sp>')
    raise ValueError(f"Unknown drawing operation: {op[0]}")


def make_pptx(pages, path):
    ns_a = "http://schemas.openxmlformats.org/drawingml/2006/main"
    ns_p = "http://schemas.openxmlformats.org/presentationml/2006/main"
    ns_r = "http://schemas.openxmlformats.org/officeDocument/2006/relationships"
    slide_xml = []
    slide_image_rels = []
    media = {}
    for page_index, page in enumerate(pages, 1):
        shapes = []
        rels = []
        image_num = 0
        for shape_id, op in enumerate(page.ops, 2):
            if op[0] == "image":
                image_num += 1
                rel_id = f"rId{image_num+1}"
                asset_path = Path(op[1])
                media_name = f"image_{asset_path.stem}.png"
                media[media_name] = asset_path.read_bytes()
                rels.append(f'<Relationship Id="{rel_id}" Type="http://schemas.openxmlformats.org/officeDocument/2006/relationships/image" Target="../media/{media_name}"/>')
                shapes.append(ppt_shape(page, op, shape_id, rel_id))
            else:
                shapes.append(ppt_shape(page, op, shape_id))
        slide_image_rels.append(rels)
        tree = ('<p:spTree><p:nvGrpSpPr><p:cNvPr id="1" name=""/><p:cNvGrpSpPr/><p:nvPr/></p:nvGrpSpPr>'
                '<p:grpSpPr><a:xfrm><a:off x="0" y="0"/><a:ext cx="0" cy="0"/><a:chOff x="0" y="0"/><a:chExt cx="0" cy="0"/></a:xfrm></p:grpSpPr>'
                + ''.join(shapes) + '</p:spTree>')
        xml = (f'<?xml version="1.0" encoding="UTF-8" standalone="yes"?>'
               f'<p:sld xmlns:a="{ns_a}" xmlns:r="{ns_r}" xmlns:p="{ns_p}"><p:cSld name="Slide {page_index}">{tree}</p:cSld>'
               '<p:clrMapOvr><a:masterClrMapping/></p:clrMapOvr></p:sld>')
        slide_xml.append(xml.encode("utf-8"))

    ct = ['<?xml version="1.0" encoding="UTF-8" standalone="yes"?>',
          '<Types xmlns="http://schemas.openxmlformats.org/package/2006/content-types">',
          '<Default Extension="rels" ContentType="application/vnd.openxmlformats-package.relationships+xml"/>',
          '<Default Extension="xml" ContentType="application/xml"/>',
          '<Default Extension="png" ContentType="image/png"/>',
          '<Override PartName="/ppt/presentation.xml" ContentType="application/vnd.openxmlformats-officedocument.presentationml.presentation.main+xml"/>',
          '<Override PartName="/ppt/slideMasters/slideMaster1.xml" ContentType="application/vnd.openxmlformats-officedocument.presentationml.slideMaster+xml"/>',
          '<Override PartName="/ppt/slideLayouts/slideLayout1.xml" ContentType="application/vnd.openxmlformats-officedocument.presentationml.slideLayout+xml"/>',
          '<Override PartName="/ppt/theme/theme1.xml" ContentType="application/vnd.openxmlformats-officedocument.theme+xml"/>',
          '<Override PartName="/docProps/core.xml" ContentType="application/vnd.openxmlformats-package.core-properties+xml"/>',
          '<Override PartName="/docProps/app.xml" ContentType="application/vnd.openxmlformats-officedocument.extended-properties+xml"/>']
    for i in range(1, len(pages)+1):
        ct.append(f'<Override PartName="/ppt/slides/slide{i}.xml" ContentType="application/vnd.openxmlformats-officedocument.presentationml.slide+xml"/>')
    ct.append('</Types>')
    content_types = ''.join(ct).encode("utf-8")

    presentation = (f'<?xml version="1.0" encoding="UTF-8" standalone="yes"?>'
                    f'<p:presentation xmlns:a="{ns_a}" xmlns:r="{ns_r}" xmlns:p="{ns_p}">'
                    '<p:sldMasterIdLst><p:sldMasterId id="2147483648" r:id="rId1"/></p:sldMasterIdLst><p:sldIdLst>')
    for i in range(1, len(pages)+1):
        presentation += f'<p:sldId id="{255+i}" r:id="rId{i+1}"/>'
    presentation += f'</p:sldIdLst><p:sldSz cx="{emu(W)}" cy="{emu(H)}" type="screen16x9"/><p:notesSz cx="{emu(685.8)}" cy="{emu(914.4)}"/></p:presentation>'

    pres_rels = ['<?xml version="1.0" encoding="UTF-8" standalone="yes"?>',
                 '<Relationships xmlns="http://schemas.openxmlformats.org/package/2006/relationships">',
                 '<Relationship Id="rId1" Type="http://schemas.openxmlformats.org/officeDocument/2006/relationships/slideMaster" Target="slideMasters/slideMaster1.xml"/>']
    for i in range(1, len(pages)+1):
        pres_rels.append(f'<Relationship Id="rId{i+1}" Type="http://schemas.openxmlformats.org/officeDocument/2006/relationships/slide" Target="slides/slide{i}.xml"/>')
    pres_rels.append('</Relationships>')

    master_tree = ('<p:spTree><p:nvGrpSpPr><p:cNvPr id="1" name=""/><p:cNvGrpSpPr/><p:nvPr/></p:nvGrpSpPr>'
                   '<p:grpSpPr><a:xfrm><a:off x="0" y="0"/><a:ext cx="0" cy="0"/><a:chOff x="0" y="0"/><a:chExt cx="0" cy="0"/></a:xfrm></p:grpSpPr></p:spTree>')
    master = (f'<?xml version="1.0" encoding="UTF-8" standalone="yes"?><p:sldMaster xmlns:a="{ns_a}" xmlns:r="{ns_r}" xmlns:p="{ns_p}">'
              f'<p:cSld name="Master">{master_tree}</p:cSld><p:clrMap bg1="lt1" tx1="dk1" bg2="lt2" tx2="dk2" accent1="accent1" accent2="accent2" accent3="accent3" accent4="accent4" accent5="accent5" accent6="accent6" hlink="hlink" folHlink="folHlink"/>'
              '<p:sldLayoutIdLst><p:sldLayoutId id="1" r:id="rId1"/></p:sldLayoutIdLst><p:txStyles><p:titleStyle/><p:bodyStyle/><p:otherStyle/></p:txStyles></p:sldMaster>')
    layout = (f'<?xml version="1.0" encoding="UTF-8" standalone="yes"?><p:sldLayout xmlns:a="{ns_a}" xmlns:r="{ns_r}" xmlns:p="{ns_p}" type="blank" preserve="1">'
              f'<p:cSld name="Blank">{master_tree}</p:cSld><p:clrMapOvr><a:masterClrMapping/></p:clrMapOvr></p:sldLayout>')
    theme = (f'<?xml version="1.0" encoding="UTF-8" standalone="yes"?><a:theme xmlns:a="{ns_a}" name="CSEN 79">'
             '<a:themeElements><a:clrScheme name="CSEN 79">'
             '<a:dk1><a:srgbClr val="15191F"/></a:dk1><a:lt1><a:srgbClr val="F6F3EE"/></a:lt1>'
             '<a:dk2><a:srgbClr val="1F252D"/></a:dk2><a:lt2><a:srgbClr val="B8BEC5"/></a:lt2>'
             '<a:accent1><a:srgbClr val="FF8758"/></a:accent1><a:accent2><a:srgbClr val="FFD26E"/></a:accent2>'
             '<a:accent3><a:srgbClr val="48515B"/></a:accent3><a:accent4><a:srgbClr val="272E37"/></a:accent4>'
             '<a:accent5><a:srgbClr val="717A84"/></a:accent5><a:accent6><a:srgbClr val="15191F"/></a:accent6>'
             '<a:hlink><a:srgbClr val="FF8758"/></a:hlink><a:folHlink><a:srgbClr val="FFD26E"/></a:folHlink></a:clrScheme>'
             '<a:fontScheme name="Arial"><a:majorFont><a:latin typeface="Arial"/></a:majorFont><a:minorFont><a:latin typeface="Arial"/></a:minorFont></a:fontScheme>'
             '<a:fmtScheme name="CSEN79"><a:fillStyleLst><a:solidFill><a:schemeClr val="phClr"/></a:solidFill><a:solidFill><a:schemeClr val="phClr"/></a:solidFill><a:solidFill><a:schemeClr val="phClr"/></a:solidFill></a:fillStyleLst>'
             '<a:lnStyleLst><a:ln w="6350"><a:solidFill><a:schemeClr val="phClr"/></a:solidFill></a:ln><a:ln w="12700"><a:solidFill><a:schemeClr val="phClr"/></a:solidFill></a:ln><a:ln w="19050"><a:solidFill><a:schemeClr val="phClr"/></a:solidFill></a:ln></a:lnStyleLst>'
             '<a:effectStyleLst><a:effectStyle><a:effectLst/></a:effectStyle><a:effectStyle><a:effectLst/></a:effectStyle><a:effectStyle><a:effectLst/></a:effectStyle></a:effectStyleLst>'
             '<a:bgFillStyleLst><a:solidFill><a:schemeClr val="phClr"/></a:solidFill><a:solidFill><a:schemeClr val="phClr"/></a:solidFill><a:solidFill><a:schemeClr val="phClr"/></a:solidFill></a:bgFillStyleLst></a:fmtScheme></a:themeElements></a:theme>')

    rels_root = ('<?xml version="1.0" encoding="UTF-8" standalone="yes"?>'
                 '<Relationships xmlns="http://schemas.openxmlformats.org/package/2006/relationships">'
                 '<Relationship Id="rId1" Type="http://schemas.openxmlformats.org/officeDocument/2006/relationships/officeDocument" Target="ppt/presentation.xml"/>'
                 '<Relationship Id="rId2" Type="http://schemas.openxmlformats.org/package/2006/relationships/metadata/core-properties" Target="docProps/core.xml"/>'
                 '<Relationship Id="rId3" Type="http://schemas.openxmlformats.org/officeDocument/2006/relationships/extended-properties" Target="docProps/app.xml"/>'
                 '</Relationships>')
    master_rels = (f'<?xml version="1.0" encoding="UTF-8" standalone="yes"?><Relationships xmlns="http://schemas.openxmlformats.org/package/2006/relationships">'
                   '<Relationship Id="rId1" Type="http://schemas.openxmlformats.org/officeDocument/2006/relationships/slideLayout" Target="../slideLayouts/slideLayout1.xml"/>'
                   '<Relationship Id="rId2" Type="http://schemas.openxmlformats.org/officeDocument/2006/relationships/theme" Target="../theme/theme1.xml"/></Relationships>')
    layout_rels = (f'<?xml version="1.0" encoding="UTF-8" standalone="yes"?><Relationships xmlns="http://schemas.openxmlformats.org/package/2006/relationships">'
                   '<Relationship Id="rId1" Type="http://schemas.openxmlformats.org/officeDocument/2006/relationships/slideMaster" Target="../slideMasters/slideMaster1.xml"/></Relationships>')

    with ZipFile(path, "w", ZIP_DEFLATED) as zf:
        zf.writestr("[Content_Types].xml", content_types)
        zf.writestr("_rels/.rels", rels_root)
        zf.writestr("ppt/presentation.xml", presentation)
        zf.writestr("ppt/_rels/presentation.xml.rels", ''.join(pres_rels))
        zf.writestr("ppt/slideMasters/slideMaster1.xml", master)
        zf.writestr("ppt/slideMasters/_rels/slideMaster1.xml.rels", master_rels)
        zf.writestr("ppt/slideLayouts/slideLayout1.xml", layout)
        zf.writestr("ppt/slideLayouts/_rels/slideLayout1.xml.rels", layout_rels)
        zf.writestr("ppt/theme/theme1.xml", theme)
        zf.writestr("docProps/core.xml", '<?xml version="1.0" encoding="UTF-8"?><cp:coreProperties xmlns:cp="http://schemas.openxmlformats.org/package/2006/metadata/core-properties" xmlns:dc="http://purl.org/dc/elements/1.1/"><dc:title>CSEN 79 - Four Data Structures</dc:title><dc:creator>Team 6</dc:creator></cp:coreProperties>')
        zf.writestr("docProps/app.xml", f'<?xml version="1.0" encoding="UTF-8"?><Properties xmlns="http://schemas.openxmlformats.org/officeDocument/2006/extended-properties" xmlns:vt="http://schemas.openxmlformats.org/officeDocument/2006/docPropsVTypes"><Application>Microsoft PowerPoint</Application><Slides>{len(pages)}</Slides></Properties>')
        for i, xml in enumerate(slide_xml, 1):
            zf.writestr(f"ppt/slides/slide{i}.xml", xml)
            rel = (f'<?xml version="1.0" encoding="UTF-8" standalone="yes"?><Relationships xmlns="http://schemas.openxmlformats.org/package/2006/relationships">'
                   '<Relationship Id="rId1" Type="http://schemas.openxmlformats.org/officeDocument/2006/relationships/slideLayout" Target="../slideLayouts/slideLayout1.xml"/>'
                   + ''.join(slide_image_rels[i-1]) + '</Relationships>')
            zf.writestr(f"ppt/slides/_rels/slide{i}.xml.rels", rel)
        for name, data in media.items():
            zf.writestr(f"ppt/media/{name}", data)

    # Confirm the generated Office package and all slide XML are readable.
    with ZipFile(path, "r") as zf:
        if zf.testzip() is not None:
            raise RuntimeError("PPTX package failed ZIP integrity check")
        for i in range(1, len(pages)+1):
            body = zf.read(f"ppt/slides/slide{i}.xml")
            if b"<p:sp>" not in body or b"<a:t" not in body:
                raise RuntimeError(f"Slide {i} is missing editable shapes or text")
            from xml.etree import ElementTree as ET
            ET.fromstring(body)


def main():
    OUT.mkdir(parents=True, exist_ok=True)
    structure_pages = make_pages()
    presentation_pages = structure_pages + make_performance_pages()
    make_pdf(structure_pages, OUT / "CSEN79_Four_Data_Structures.pdf")
    make_pptx(presentation_pages, OUT / "CSEN79_Final_Presentation_Editable.pptx")
    draw_previews(presentation_pages)
    print(f"Created four-page PDF overview and editable {len(presentation_pages)}-slide presentation")


if __name__ == "__main__":
    main()
