from pathlib import Path
import sys

page = Path(sys.argv[1]).read_bytes()
# Keep both libraries' MIT notices inside the single-file distribution.
for library in sys.argv[3:]:
    notice = Path(library).read_bytes().split(b"*/", 1)[0].strip()[2:]
    page += b"\n<!-- " + notice + b" -->\n"
with Path(sys.argv[2]).open("w") as out:
    out.write("static const char page[] = {\n")
    for pos in range(0, len(page), 24):
        out.write(",".join(map(str, page[pos:pos + 24])) + ",\n")
    out.write("0};\n")
