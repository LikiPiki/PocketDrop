# PocketDrop for PocketBook

[Русский](README.md) · **English**

PocketDrop is a tiny app for one job: **getting books onto your PocketBook quickly over Wi-Fi**. Scan the QR code, pick your books in a browser and they go straight to your reader. No internet connection, cloud service or account required.

Copy **[one file under 120 KiB](docs/build-plan.md#performance)** to your reader. There’s nothing to install on your phone or computer.

**[Download PocketDrop v1.0.0 — choose your model](#download)** · [Release notes and SHA-256 checksums](https://github.com/LikiPiki/PocketDrop/releases/tag/v1.0.0)

![PocketDrop on a PocketBook Era and in a phone browser, both showing three books saved](docs/images/pocketdrop-era-en.webp)

*Mockup of the original PocketBook Era with a screen from the InkView simulator. Use the QR code or PIN displayed on your own reader to connect.*

## Download

Find your model code under **Settings → About Device** and download one ZIP from the matching row. For example, **InkPad X (PB1040)** and **InkPad One (PB1030)** need different files.

| Your PocketBook | v1.0.0 build |
|---|---|
| Era Lite (PB710), Era (PB700), Era Color (PB700K3) | [Standard · ZIP][standard] |
| InkPad X (PB1040), InkPad Lite (PB970), InkPad 3 (PB740), InkPad 4 (PB743G) | [Standard · ZIP][standard] |
| InkPad Color (PB741), InkPad Color 2 (PB743C), InkPad Color 3 (PB743K3) | [Standard · ZIP][standard] |
| Verse Lite (PB619), Verse (PB629), Verse Pro (PB634), Verse Pro Color (PB634K3) | [Standard · ZIP][standard] |
| Touch Lux 5 (PB628), Touch HD 3 (PB632), Color (PB633) | [Standard · ZIP][standard] |
| **InkPad One (PB1030), Verta (PB635), Verta Color (PB635K3), Q (PB5084)** | [Experimental · armhf ZIP][armhf] |

[standard]: https://github.com/LikiPiki/PocketDrop/releases/download/v1.0.0/PocketDrop-v1.0.0.zip
[armhf]: https://github.com/LikiPiki/PocketDrop/releases/download/v1.0.0/PocketDrop-v1.0.0-armhf.zip

**Compatibility.** PocketDrop has been tested on the **Era Lite (PB710)**. We expect the standard build to work on the other listed models with [the same ABI and compatible firmware](docs/build-plan.md#firmware). The `armhf` build for RK3566 is experimental.

These builds don’t run on **InkPad X Pro (PB1040D)** or other Android readers. If your model isn’t listed, [send us the model code and firmware version](https://github.com/LikiPiki/PocketDrop/issues/new).

## Install

1. Extract the ZIP for your model on your computer.
2. Connect the reader by USB and open its internal storage. Copy `PocketDrop.app` into the `applications` folder, replacing the old file if you’re updating.
3. Safely eject the reader, disconnect the cable and open **Applications → PocketDrop**.

On [first launch](docs/images/reader-icon-en.png), PocketDrop adds its icon to **Applications → General** automatically. You can send books right away. To see the book and arrow in the menu, turn the reader off and back on.

PocketDrop keeps icons set manually or by PB Community Market. On firmware without a compatible menu, the default icon stays in place.

The installed version appears next to **PocketDrop** on the reader and in the browser.

## Uninstall

Delete `applications/PocketDrop.app`. To reset the reader’s language preference, delete `system/config/PocketDrop.lang`. Your books stay in `Books/Inbox`.

If a shortcut remains, remove the `U_pocketdrop` entry from `applications` and its name from the `apps` list in `system/config/desktop/view.json`, then restart the reader. PocketDrop saves the original menu as `view.json.pocketdrop.bak` in the same folder before installing the icon. Only restore the whole backup if you haven’t changed the menu since then.

## Send books

1. Connect the reader and your phone or computer to the **same trusted Wi-Fi network**. PocketDrop uses plain HTTP, so neither the access code nor the books are encrypted in transit.
2. On the reader, open **Applications → PocketDrop** and tap **Start receiving**. Keep PocketDrop on screen until the transfer finishes.
3. Connect from your phone or computer:
   - **Scan the QR code** with your phone camera and open the link. It includes the access code and connects automatically.
   - **Or type the address** shown on the reader into your browser (for example, `http://192.168.1.42`). Include the port number if one appears after the IP address. Enter the six digits next to **Code** in the **Access code** field, then tap **Connect**.
4. Tap **Choose books** and select one or more files, or drag them onto the page. Uploads start automatically, one file at a time.
5. Keep the page open until you see **Done**. Check **Saved X of Y**. The queue can finish with some files skipped.
6. Tap **Exit** on the reader. PocketDrop requests a library refresh if it saved any books. Find them in **Library → Folders → Books → Inbox** in internal storage. Covers may take a little longer to appear.

<p align="center">
  <a href="docs/images/reader-start-en.png"><img src="docs/images/reader-start-en.png" width="28%" alt="Reader welcome screen in the simulator showing a book with an arrow and the Start receiving button"></a>
  <a href="docs/images/phone-pin-en.png"><img src="docs/images/phone-pin-en.png" width="24%" alt="Entering the six-digit access code in a phone browser"></a>
  <a href="docs/images/desktop-en.png"><img src="docs/images/desktop-en.png" width="44%" alt="Desktop upload page with the Choose books button and drag-and-drop area"></a>
</p>

**Language.** The reader and browser each default to Russian if their language is Russian, and English otherwise. Tap **RU** or **EN** in the top right to switch, even during a transfer. The reader remembers your choice. The browser remembers it for the current address if local storage is enabled.

## When a session ends

- **Exit or three minutes of inactivity:** PocketDrop stops receiving, asks the reader to turn off Wi-Fi and closes. The timer starts when you tap **Start receiving**. It resets when you connect successfully, when the reader receives book data and when it finishes saving a file. An active transfer can take longer than three minutes.
- **Wi-Fi shutdown unconfirmed:** Receiving has already stopped. Tap **Retry** to try turning Wi-Fi off again, or **Close** and turn it off in the reader’s settings.
- **Minimize, Home or Back:** PocketDrop closes and interrupts any unfinished upload. It leaves Wi-Fi on for other apps.
- **Wi-Fi disconnects or the reader’s address changes:** Receiving stops. Reconnect and tap **Start receiving** again. Each session gets a new code, and the address or port may change.

## File limits and recovery

- Accepted extensions: `.epub`, `.fb2`, `.fb2.zip`, `.pdf`, `.djvu`, `.djv`, `.mobi` and `.txt`. Files must be nonempty and **at most 512 MiB each**. PocketDrop checks the extension and writes the file in chunks without converting it. Even a large PDF never needs to fit in the reader’s RAM.
- Existing files are never overwritten. To keep both copies, rename the new file before sending it again.
- If the reader loses power while saving, start another session. PocketDrop will try to recover complete `.pd-….ready` files. If the original name is taken, even by an empty file, look for `Recovered-1-…` in `Books/Inbox`. Incomplete `.part` files stay out of the library.

## Troubleshooting

- **No address or the page won’t open:** Check that both devices are on the same Wi-Fi network. The reader needs a private IPv4 address in `192.168.*`, `10.*` or `172.16.*`–`172.31.*`. Use the exact `http://` address on the reader. If port 80 is busy or restricted by the firmware, PocketDrop shows a different port after the colon. Allow local network access in the browser and check that the router allows devices to talk to each other (client isolation off).
- **Code rejected:** Check the current code on the reader. After five failed attempts, wait 30 seconds before trying again.
- **Upload paused:** Check Wi-Fi, then tap **Resume** to retry the current file or **Skip** to move on. If a retry reports that the file already exists, check `Books/Inbox` first: the earlier upload may have succeeded.

## Build and test

With Docker and BuildKit, run this from the repository root:

```sh
docker build -o build/dist .
```

Docker runs both transfer test suites, checks the loaders and writes `PocketDrop.zip` and `PocketDrop-armhf.zip` to `build/dist/`. Each contains `PocketDrop.app` and `LICENSE`. [GitHub Actions](https://github.com/LikiPiki/PocketDrop/actions/workflows/build.yml) runs the same command on pull requests, pushes to `main` and manual runs (**Run workflow**). Download the ZIPs from **Artifacts** on a successful run.

Both interfaces use the version from [`VERSION`](VERSION) at build time. Before a release, set it to the release tag in `vX.Y.Z` format.

### On macOS without Docker

Use Python 3, `make` and Zig 0.14.1. Run these commands from the repository root:

```sh
python3 -m pip install --target build/compiler ziglang==0.14.1
make -B device ZIG=build/compiler/ziglang/zig
```

The standard build is `build/PocketDrop.app` and the experimental build is `build/armhf/PocketDrop.app`. The first build needs internet access: `tools/deps.py` downloads pinned versions of [picohttpparser](https://github.com/h2o/picohttpparser), [qrcodegen](https://github.com/nayuki/QR-Code-generator), [json.c](https://github.com/tidwall/json.c) and the [InkView 6.10 B288 and 6.11 RK3566 SDK interfaces](https://github.com/ssttevee/libinkview) and verifies their SHA-256 checksums. The firmware provides `libinkview.so` at runtime.

With a local C compiler, run `make test` to test the server on `127.0.0.1` and the menu installer on temporary storage. Run `make test-menu` for the icon tests alone or `make test-fat` to exercise the save fallback for older VFAT filesystems without `RENAME_NOREPLACE`.

For browser checks, install Node.js and run:

```sh
make host
npm install --no-save playwright
npx playwright install chromium webkit
node tests/browser.cjs
```

Set `CHROMIUM` or `WEBKIT` to use a custom browser executable. These checks cover desktop Chromium and mobile emulation in WebKit.
