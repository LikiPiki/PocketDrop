"""Fetch only the pinned SDK interface and the two small MIT libraries."""
from concurrent.futures import ThreadPoolExecutor
from hashlib import sha256
from pathlib import Path
import sys
from urllib.request import urlopen

SDK = "ssttevee/libinkview/5206688e8e4f70304629304bddeca32e306f0967/sdk/6.10/B288/"
QR = "nayuki/QR-Code-generator/720f62bddb7226106071d4728c292cb1df519ceb/c/"
HTTP = "h2o/picohttpparser/dd573d8fa9264c646a400e96ce9f07dea6f156e4/"
SOURCES = {
    SDK + "include/inkview.h": "b17f76e43af8133e7536f72aec4c7a94284c517f4361842ef2f3c5d8a8801555",
    SDK + "include/hwconfig.h": "8714d7d2c94c0474ad5502bc19baff2da9201a7e902a6daa645b0e7e8124594c",
    SDK + "lib/libinkview.so": "10ce7cc4c9ac9ae50b00f695cda1c5543bbb6b0a07381e145ebbafd6171c0d04",
    HTTP + "picohttpparser.c": "8aacb701e60a3a5c600f51845d9554463773eafed88f9c4f47472ed5dac6a942",
    HTTP + "picohttpparser.h": "1fc9074dd12418b2b91e55ef3a8279bccf8d3577b790dea6f2f908ab2a157f1c",
    QR + "qrcodegen.c": "300eff07ee25baaa7578f20284411638154716379437391e7e689c0e6ce81403",
    QR + "qrcodegen.h": "e82df4bff37d18b5863b9e7486fe6bda1b6cda8c3b9ecebfec473907265cb589",
}


def fetch(path):
    dest = directory / Path(path).name
    if dest.exists() and sha256(dest.read_bytes()).hexdigest() == SOURCES[path]:
        return
    with urlopen("https://raw.githubusercontent.com/" + path, timeout=40) as response:
        content = response.read()
    if sha256(content).hexdigest() != SOURCES[path]:
        raise ValueError(f"Incorrect checksum: {path}")
    dest.write_bytes(content)


if __name__ == "__main__":
    directory = Path(sys.argv[1])
    directory.mkdir(exist_ok=True, parents=True)
    with ThreadPoolExecutor(max_workers=5) as pool:
        list(pool.map(fetch, SOURCES))
