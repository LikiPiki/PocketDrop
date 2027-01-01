"""Fetch the two pinned InkView interfaces and the MIT libraries."""
from concurrent.futures import ThreadPoolExecutor
from hashlib import sha256
from pathlib import Path
import sys
from urllib.request import urlopen

SDK = "ssttevee/libinkview/5206688e8e4f70304629304bddeca32e306f0967/sdk/"
QR = "nayuki/QR-Code-generator/720f62bddb7226106071d4728c292cb1df519ceb/c/"
HTTP = "h2o/picohttpparser/dd573d8fa9264c646a400e96ce9f07dea6f156e4/"
JSON = "tidwall/json.c/104d8cbf5d09ceba37d469574cbf5696349bcaf1/"
SOURCES = {
    SDK + "6.10/B288/include/inkview.h": "b17f76e43af8133e7536f72aec4c7a94284c517f4361842ef2f3c5d8a8801555",
    SDK + "6.10/B288/include/hwconfig.h": "8714d7d2c94c0474ad5502bc19baff2da9201a7e902a6daa645b0e7e8124594c",
    SDK + "6.10/B288/lib/libinkview.so": "10ce7cc4c9ac9ae50b00f695cda1c5543bbb6b0a07381e145ebbafd6171c0d04",
    SDK + "6.11/RK3566/include/inkview.h": "57ce602b45b49bd57ec48a08bba961160d94ade00a3b426e51d175172162e45d",
    SDK + "6.11/RK3566/include/hwconfig.h": "2a3744adcb7d454036f295393d9da2468766714d316afe8af912be2648c00906",
    SDK + "6.11/RK3566/lib/libinkview.so": "de758ce9ba928e022b2d9ee81359aeeabeb104ae95dadd9e3fac0b81f3767275",
    HTTP + "picohttpparser.c": "8aacb701e60a3a5c600f51845d9554463773eafed88f9c4f47472ed5dac6a942",
    HTTP + "picohttpparser.h": "1fc9074dd12418b2b91e55ef3a8279bccf8d3577b790dea6f2f908ab2a157f1c",
    QR + "qrcodegen.c": "300eff07ee25baaa7578f20284411638154716379437391e7e689c0e6ce81403",
    QR + "qrcodegen.h": "e82df4bff37d18b5863b9e7486fe6bda1b6cda8c3b9ecebfec473907265cb589",
    JSON + "json.c": "e2f14f139cb9bf794b6f6bfbf05f444a6fead80ba8154397651324ee13650828",
    JSON + "json.h": "85110cb688c29b8de819efe78fa4f501310d096261bbe8f3a7d8ffc86e7d741a",
    JSON + "LICENSE": "6f24b341ab0c9ffc7aa3b83b0fb13025141455f9092a5b46b8564c4f3f05eba1",
}


def fetch(path):
    # Keep headers and libraries with identical filenames in their own SDK trees.
    dest = directory / (path[len(SDK):] if path.startswith(SDK) else Path(path).name)
    if dest.exists() and sha256(dest.read_bytes()).hexdigest() == SOURCES[path]:
        return
    with urlopen("https://raw.githubusercontent.com/" + path, timeout=40) as response:
        content = response.read()
    if sha256(content).hexdigest() != SOURCES[path]:
        raise ValueError(f"Incorrect checksum: {path}")
    dest.parent.mkdir(exist_ok=True, parents=True)
    dest.write_bytes(content)


if __name__ == "__main__":
    directory = Path(sys.argv[1])
    with ThreadPoolExecutor(max_workers=5) as pool:
        list(pool.map(fetch, SOURCES))
