from pathlib import Path
import re
import sys

version = sys.argv[3]
if not re.fullmatch(r"v[0-9]+\.[0-9]+\.[0-9]+", version):
    raise SystemExit("Expected vMAJOR.MINOR.PATCH in VERSION")
page = Path(sys.argv[1]).read_bytes().replace(b"@VERSION@", version.encode("ascii"))
# Keep the libraries' MIT notices inside the single-file distribution.
for library in sys.argv[4:]:
    notice = Path(library).read_bytes()
    if notice.startswith(b"/*"):
        notice = notice[2:].split(b"*/", 1)[0].strip()
    page += b"\n<!-- " + notice + b" -->\n"
with Path(sys.argv[2]).open("w") as out:
    out.write("static const char page[] = {\n")
    for pos in range(0, len(page), 24):
        out.write(",".join(map(str, page[pos:pos + 24])) + ",\n")
    out.write("0};\n")
