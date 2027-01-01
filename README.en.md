# PocketDrop for PocketBook Era Lite

[Русский](README.md) · **English**

Send books from your phone or computer to your PocketBook over Wi-Fi using a web browser. The reader hosts the upload page, so you don’t need an internet connection, an account or a cloud service.

**[Download PocketDrop v0.1.1 (ZIP)](https://github.com/LikiPiki/PocketDrop/releases/download/v0.1.1/PocketDrop-v0.1.1.zip)** · [Release notes and SHA-256 checksums](https://github.com/LikiPiki/PocketDrop/releases/tag/v0.1.1)

![PocketDrop on a PocketBook Era and in a phone browser, both showing three books saved](docs/images/pocketdrop-era.webp)

*Mockup of the original PocketBook Era with a screen from the InkView simulator. Use the QR code or PIN displayed on your own reader to connect.*

**Target:** PocketBook Era Lite (PB710), firmware `U710.6.11.2124`. PocketDrop has been tested in an InkView simulator. It hasn’t been verified on a physical reader yet.

## Install

1. Download the ZIP above and extract it on your computer.
2. Connect the reader by USB and open its internal storage. Copy `PocketDrop.app` from the extracted files into the `applications` folder. The resulting path should be `applications/PocketDrop.app`.
3. Safely eject the reader and disconnect the cable.

To uninstall, delete `applications/PocketDrop.app`. Your books stay in `Books/Inbox`.

## Send books

Both the reader app and the browser page are **in Russian**. English translations of the buttons appear in parentheses below.

1. Connect the reader and your phone or computer to the **same trusted Wi-Fi network**. PocketDrop uses plain HTTP, so neither the access code nor the books are encrypted in transit.
2. On the reader, open **Приложения** (Applications) → **PocketDrop** and tap **Начать приём** (Start receiving). Keep PocketDrop on screen until the transfer finishes.
3. Connect from your phone or computer:
   - **Scan the QR code** with your phone camera and open the link. It includes the access code and connects automatically.
   - **Or type the full address** shown on the reader into your browser, including `http://` and the port. Enter the six digits next to **Код** (Code) in **Код доступа** (Access code), then tap **Подключиться** (Connect).
4. Tap **Выбрать книги** (Choose books) and select one or more files, or drag them onto the page. Uploads start automatically, one file at a time.
5. Keep the page open until you see **Готово** (Done). Check **Сохранено X из Y** (Saved X of Y). The queue can finish with some files skipped.
6. Tap **Выйти** (Exit) on the reader. PocketDrop requests a library refresh if it saved any books. Find them in **Библиотека** (Library) → **Папки** (Folders) → **Books → Inbox** in internal storage. Covers may take a little longer to appear.

<p align="center">
  <a href="docs/images/reader-start.png"><img src="docs/images/reader-start.png" width="28%" alt="Reader simulator showing the Start receiving button"></a>
  <a href="docs/images/phone-pin.png"><img src="docs/images/phone-pin.png" width="24%" alt="Entering the six-digit access code in a phone browser"></a>
  <a href="docs/images/desktop.png"><img src="docs/images/desktop.png" width="44%" alt="Desktop upload page with the Choose books button and drag-and-drop area"></a>
</p>

## When a session ends

- **Exit or three minutes of inactivity:** PocketDrop stops receiving, asks the reader to turn off Wi-Fi and closes. The timer starts when you tap **Начать приём**. It resets when you connect successfully, when the reader receives book data and when it finishes saving a file. An active transfer can take longer than three minutes.
- **Wi-Fi shutdown unconfirmed:** Receiving has already stopped. Tap **Повторить** (Retry) to try turning Wi-Fi off again, or **Закрыть** (Close) and turn it off in the reader’s settings.
- **Minimize, Home or Back:** PocketDrop closes and interrupts any unfinished upload. It leaves Wi-Fi on for other apps.
- **Wi-Fi disconnects or the reader’s address changes:** Receiving stops. Reconnect and tap **Начать приём** again. Each session gets a new code, and the address or port may change.

## File limits and recovery

- Accepted extensions: `.epub`, `.fb2`, `.fb2.zip`, `.pdf`, `.djvu`, `.djv`, `.mobi` and `.txt`. Files must be nonempty and **at most 512 MiB each**. PocketDrop checks the extension and saves the file without converting it.
- Existing files are never overwritten. To keep both copies, rename the new file before sending it again.
- If the reader loses power while saving, start another session. PocketDrop will try to recover complete `.pd-….ready` files. If the original name is taken, even by an empty file, look for `Recovered-1-…` in `Books/Inbox`. Incomplete `.part` files stay out of the library.

## Troubleshooting

- **No address or the page won’t open:** Check that both devices are on the same Wi-Fi network. The reader needs a private IPv4 address in `192.168.*`, `10.*` or `172.16.*`–`172.31.*`. Use the current `http://` address and port, allow local network access in the browser and check that the router allows devices to talk to each other (client isolation off).
- **Code rejected:** Check the current code on the reader. After five failed attempts, wait 30 seconds before trying again.
- **Upload paused:** Check Wi-Fi, then tap **Продолжить** (Continue) to retry the current file or **Пропустить** (Skip) to move on. If a retry reports that the file already exists, check `Books/Inbox` first: the earlier upload may have succeeded.

## Build and test on macOS

Use Python 3, `make` and Zig 0.14.1. Run these commands from the repository root:

```sh
python3 -m pip install --target build/compiler ziglang==0.14.1
make device ZIG=build/compiler/ziglang/zig
```

Install the resulting `build/PocketDrop.app` as described above. The first build needs internet access: `tools/deps.py` downloads pinned versions of [picohttpparser](https://github.com/h2o/picohttpparser), [qrcodegen](https://github.com/nayuki/QR-Code-generator) and the [InkView 6.10 B288 SDK interface](https://github.com/ssttevee/libinkview) and verifies their SHA-256 checksums. The firmware provides `libinkview.so` at runtime.

With a local C compiler, run `make test` to build and test the server on `127.0.0.1` using temporary storage. Run `make test-fat` to exercise the save fallback for older VFAT filesystems without `RENAME_NOREPLACE`.

For browser checks, install Node.js and run:

```sh
make host
npm install --no-save playwright
npx playwright install chromium webkit
node tests/browser.cjs
```

Set `CHROMIUM` or `WEBKIT` to use a custom browser executable. These checks cover desktop Chromium and mobile emulation in WebKit.
