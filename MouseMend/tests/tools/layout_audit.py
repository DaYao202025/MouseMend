#!/usr/bin/env python3
"""Measure the layout of the settings pages straight out of MouseMend.rc.

Why this exists
---------------
"These rows do not line up" is a judgement nobody can check. This turns it into
numbers taken from the template itself: which left edges exist, what the gaps
between rows are, which controls do not reach the right margin, and which ones
stick out of the page. Run it before and after a layout change and the two
reports are the evidence.

It deliberately does not look at pixels. The template is in dialog units and the
dialog font is in points, so DLU already scales with DPI - see
doc/design-settings-polish.md. Pixels are checked by eye at 100/125/150%.

Usage
-----
    python tests/tools/layout_audit.py            # markdown to stdout
    python tests/tools/layout_audit.py --out doc/x.md
"""

import io
import os
import re
import sys
from collections import Counter, OrderedDict

RC_NAME = "MouseMend.rc"

DIALOG_RE = re.compile(
    r"^(?P<id>IDD_[A-Z0-9_]+)\s+DIALOG(?:EX)?\s+"
    r"(?P<x>-?\d+),\s*(?P<y>-?\d+),\s*(?P<w>\d+),\s*(?P<h>\d+)"
)

# Control kinds and where their rectangle sits on the line.
#   "text", ID, x, y, w, h[, style]      -> LTEXT RTEXT CTEXT PUSHBUTTON DEFPUSHBUTTON GROUPBOX
#   ID, x, y, w, h, style                -> COMBOBOX EDITTEXT LISTBOX SCROLLBAR
#   "text", ID, "class", style, x, y, w, h -> CONTROL
TEXT_KINDS = ("LTEXT", "RTEXT", "CTEXT", "PUSHBUTTON", "DEFPUSHBUTTON", "GROUPBOX")

# Only these have an edge worth aligning. A label's right edge follows its text,
# so counting labels as "not aligned" would bury the real offenders in noise.
BOXED_KINDS = ("PUSHBUTTON", "DEFPUSHBUTTON", "COMBOBOX", "EDITTEXT", "LISTBOX", "CONTROL")
BARE_KINDS = ("COMBOBOX", "EDITTEXT", "LISTBOX", "SCROLLBAR")

TEXT_RE = re.compile(
    r'^\s*(?P<kind>' + "|".join(TEXT_KINDS) + r')\s+"(?:[^"\\]|\\.)*"\s*,\s*'
    r'(?P<id>[A-Za-z0-9_]+)\s*,\s*(?P<x>-?\d+)\s*,\s*(?P<y>-?\d+)\s*,\s*'
    r'(?P<w>-?\d+)\s*,\s*(?P<h>-?\d+)',
    re.I,
)
BARE_RE = re.compile(
    r"^\s*(?P<kind>" + "|".join(BARE_KINDS) + r")\s+(?P<id>[A-Za-z0-9_]+)\s*,\s*"
    r"(?P<x>-?\d+)\s*,\s*(?P<y>-?\d+)\s*,\s*(?P<w>-?\d+)\s*,\s*(?P<h>-?\d+)",
    re.I,
)
CONTROL_RE = re.compile(
    r'^\s*CONTROL\s+"(?:[^"\\]|\\.)*"\s*,\s*(?P<id>[A-Za-z0-9_]+)\s*,\s*'
    r'"[^"]*"\s*,\s*[^,]+,\s*'
    r"(?P<x>-?\d+)\s*,\s*(?P<y>-?\d+)\s*,\s*(?P<w>-?\d+)\s*,\s*(?P<h>-?\d+)",
    re.I,
)


class Control:
    def __init__(self, kind, ident, x, y, w, h):
        self.kind, self.id = kind, ident
        self.x, self.y, self.w, self.h = x, y, w, h

    @property
    def right(self):
        return self.x + self.w

    @property
    def eff_h(self):
        """Height used for bounds and overlap checks.

        A combo box declares the height of its dropped-down list (80 units here),
        not the height it occupies on the page. Using the declared value makes
        every combo box look like it overflows the page and overlaps its
        neighbour - a false alarm that would hide the real offenders.
        """
        return min(self.h, 14) if self.kind == "COMBOBOX" else self.h

    @property
    def bottom(self):
        return self.y + self.eff_h

    @property
    def center(self):
        """Vertical centre, in half units so it stays comparable.

        Rows are aligned by centre, not by top edge: a 9-unit label beside a
        14-unit combo box is drawn 2 units lower on purpose, to sit optically in
        the middle of it. Comparing top edges reports that as a defect.
        """
        return 2 * self.y + self.eff_h

    def overlaps(self, other):
        return (self.x < other.right and other.x < self.right
                and self.y < other.bottom and other.y < self.bottom)


def strip_comment(line):
    # The template has no // inside string literals, so a plain cut is safe here.
    return line.split("//", 1)[0]


def parse(path):
    dialogs = []
    cur = None
    with io.open(path, encoding="utf-8-sig", errors="replace") as fh:
        for raw in fh:
            line = strip_comment(raw).rstrip("\n").rstrip("\r")
            if cur is None:
                m = DIALOG_RE.match(line)
                if m:
                    cur = {
                        "id": m.group("id"),
                        "w": int(m.group("w")),
                        "h": int(m.group("h")),
                        "controls": [],
                    }
                continue
            if re.match(r"^\s*END\s*$", line, re.I):
                dialogs.append(cur)
                cur = None
                continue
            m = CONTROL_RE.match(line)
            kind = "CONTROL"
            if not m:
                m = TEXT_RE.match(line)
                kind = m.group("kind").upper() if m else None
            if not m:
                m = BARE_RE.match(line)
                kind = m.group("kind").upper() if m else None
            if m:
                cur["controls"].append(Control(
                    kind, m.group("id"),
                    int(m.group("x")), int(m.group("y")),
                    int(m.group("w")), int(m.group("h"))))
    return dialogs


def gaps_of(values):
    """Distinct gaps between consecutive sorted values."""
    ordered = sorted(set(values))
    return [b - a for a, b in zip(ordered, ordered[1:])]


def report(dialogs):
    out = []
    out.append("# 设置页布局基线\n")
    out.append("> 由 `tests/tools/layout_audit.py` 从 `MouseMend.rc` 直接解析生成，**不要手改**。")
    out.append("> 单位是对话框单位（DLU）。模板用点制字体 + `DS_SETFONT`，DLU 会随 DPI 缩放，")
    out.append("> 所以这份报告量的是\"结构是否整齐\"，像素级的观感要在 100/125/150% 下另看。\n")
    out.append("生成命令：`python tests/tools/layout_audit.py --out doc/layout-baseline-2026-12-05.md`\n")

    pages = [d for d in dialogs if d["id"].startswith("IDD_PAGE")]
    others = [d for d in dialogs if not d["id"].startswith("IDD_PAGE")]

    if others:
        out.append("\n## 其他对话框（只给规模，明细见各自小节）\n")
        out.append("| 对话框 | 尺寸 | 控件数 |")
        out.append("|---|---|---|")
        for d in others:
            out.append("| %s | %d × %d | %d |" % (d["id"], d["w"], d["h"], len(d["controls"])))
        out.append("")
        out.append("> 设置页之外的窗体不在本轮范围：体检窗口 477 × 311 是另一个话题，\n"
                   "> 关于窗与输入框已经单独处理过（见 doc/changes-2026-12-04.md）。\n")

    for d in pages:
        cs = d["controls"]
        out.append("\n## %s（%d × %d DLU，%d 个控件）\n" % (d["id"], d["w"], d["h"], len(cs)))
        if not cs:
            out.append("（空）\n")
            continue

        # 1. left edges
        left = OrderedDict()
        for c in sorted(cs, key=lambda c: (c.x, c.y)):
            left.setdefault(c.x, []).append(c.id)
        out.append("**左边缘**：%d 种\n" % len(left))
        out.append("| x | 控件数 | 控件 |")
        out.append("|---|---|---|")
        for x, ids in left.items():
            out.append("| %d | %d | %s |" % (x, len(ids), "、".join(ids)))
        out.append("")

        # 2. rows, clustered by vertical centre (tolerance 1 DLU = 2 half units)
        clusters = []
        for c in sorted(cs, key=lambda c: c.center):
            if clusters and abs(c.center - clusters[-1][-1].center) <= 2:
                clusters[-1].append(c)
            else:
                clusters.append([c])

        out.append("**行**：%d 行（按垂直中心聚类）\n" % len(clusters))
        bad = []
        for cl in clusters:
            spread = max(c.center for c in cl) - min(c.center for c in cl)
            if spread > 2 and len(cl) > 1:
                bad.append("y=%d 附近 %s 中心差 %.1f DLU"
                           % (min(c.y for c in cl), "、".join(c.id for c in cl), spread / 2.0))
        out.append("行内共心：%s\n" % ("全部以中心对齐" if not bad else "；".join(bad)))

        row_gaps = [(b[0].center - a[0].center) / 2.0 for a, b in zip(clusters, clusters[1:])]
        out.append("**行距（中心到中心）**：%s\n"
                   % ("、".join("%g" % g for g in row_gaps) if row_gaps else "（只有一行）"))
        if row_gaps:
            hist = Counter(row_gaps).most_common()
            out.append("分布：%s\n" % "、".join("%g 出现 %d 次" % (g, n) for g, n in hist))

        # 3. right edges, boxed controls only
        boxed = [c for c in cs if c.kind in BOXED_KINDS]
        if boxed:
            rights = OrderedDict()
            for c in sorted(boxed, key=lambda c: (c.right, c.y)):
                rights.setdefault(c.right, []).append(c.id)
            modal = Counter(c.right for c in boxed).most_common(1)[0][0]
            strays = [c for c in boxed if c.right != modal]
            out.append("**右边缘（只算按钮/下拉/编辑框等盒子类，共 %d 个）**：最常见 %d，%d 种\n"
                       % (len(boxed), modal, len(rights)))
            if strays:
                out.append("不齐的 %d 个：%s\n"
                           % (len(strays), "、".join("%s(%d)" % (c.id, c.right) for c in strays)))
            else:
                out.append("全部对齐到 %d。\n" % modal)
        out.append("")

        # 4. out of bounds
        oob = [c for c in cs if c.x < 0 or c.y < 0 or c.right > d["w"] or c.bottom > d["h"]]
        out.append("**越界**：%s\n" % ("无" if not oob else
                   "、".join("%s(%d,%d,%d,%d)" % (c.id, c.x, c.y, c.w, c.h) for c in oob)))

        # 5. overlaps (group boxes are containers by design; labels too)
        pairs = []
        for i, a in enumerate(cs):
            for b in cs[i + 1:]:
                if "GROUPBOX" in (a.kind, b.kind):
                    continue
                if a.overlaps(b):
                    pairs.append("%s × %s" % (a.id, b.id))
        out.append("**重叠**：%s\n" % ("无" if not pairs else "、".join(pairs[:10])))

    return "\n".join(out)


def main(argv):
    here = os.path.dirname(os.path.abspath(__file__))
    rc = os.path.join(here, "..", "..", RC_NAME)
    if not os.path.exists(rc):
        sys.stderr.write("cannot find %s\n" % rc)
        return 2

    dialogs = parse(rc)
    if not dialogs:
        sys.stderr.write("no dialogs parsed - the template syntax changed?\n")
        return 2

    text = report(dialogs)
    if "--out" in argv:
        target = argv[argv.index("--out") + 1]
        io.open(target, "w", encoding="utf-8", newline="\n").write(text + "\n")
        sys.stderr.write("wrote %s (%d dialogs)\n" % (target, len(dialogs)))
    else:
        sys.stdout.write(text + "\n")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
