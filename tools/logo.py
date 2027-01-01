"""Use the browser's pixel logo for both InkView and the two launcher bitmaps."""
from pathlib import Path
import sys
from xml.etree import ElementTree

page = Path(sys.argv[1]).read_text(encoding="utf-8")
start = page.index('<svg id="logo"')
svg = ElementTree.fromstring(page[start:page.index("</svg>", start) + 6])
if svg.get("viewBox") != "0 0 100 100" or not svg.findall(".//rect"):
    raise ValueError("Expected a 100 × 100 pixel logo")

lines = ["typedef struct { unsigned char x0, y0, x1, y1; } LogoRect;",
         "static const LogoRect logo[] = {"]
for rect in svg.iter("rect"):
    x, y, w, h = (int(rect.attrib[k]) for k in ("x", "y", "width", "height"))
    if not (0 <= x < x + w <= 100 and 0 <= y < y + h <= 100):
        raise ValueError("Rectangle outside the logo")
    lines.append(f"    {{{x}, {y}, {x + w}, {y + h}}},")
lines.append("};\n")
Path(sys.argv[2]).write_text("\n".join(lines))
