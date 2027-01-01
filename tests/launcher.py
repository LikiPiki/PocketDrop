"""Use a disposable reader volume; never write to the real Applications menu."""
import json
import os
from pathlib import Path
import struct
import subprocess
import tempfile
import unittest


class Launcher(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.root = Path(temp.name)
        self.apps = self.root / "applications"
        self.apps.mkdir()
        (self.apps / "PocketDrop.app").write_bytes(b"test")
        self.icons = self.apps / "icons"
        self.view = self.root / "system/config/desktop/view.json"
        self.view.parent.mkdir(parents=True)
        self.backup = self.view.with_name("view.json.pocketdrop.bak")
        self.initial = json.dumps({
            "version": "8",
            "view": {"groups": [
                {"title": "@Games", "apps": ["PB_Chess"]},
                {"title": "@General", "apps": ["PB_Calc", "U_notes"]},
            ]},
            "applications": {"_comment": ['"U_pocketdrop": {"path":"example"}'],
                             "U_notes": {"title": "Заметки", "path": "applications/notes.app"}},
        }, ensure_ascii=False, indent=4).encode() + b"\n"
        self.view.write_bytes(self.initial)

    def launch(self):
        binary = os.environ.get("MENU_TEST", "build/menu-test")
        return subprocess.check_output([binary, self.root], text=True).strip()

    def pixels(self, icon):
        raw = (self.root / icon["path"]).read_bytes()
        self.assertEqual(raw[:2], b"BM")
        self.assertEqual(struct.unpack_from("<I", raw, 2)[0], len(raw))
        self.assertEqual(struct.unpack_from("<iiHHI", raw, 18), (100, 100, 1, 8, 0))
        offset, = struct.unpack_from("<I", raw, 10)
        self.assertEqual(raw[54:offset], b"".join(bytes((i, i, i, 0)) for i in range(256)))
        self.assertEqual(len(raw) - offset, 10000)
        return raw[offset:]

    def test_first_launch_and_update(self):
        self.assertEqual(self.launch(), "installed")
        installed = self.view.read_bytes()
        menu = json.loads(installed)
        self.assertEqual(menu["view"]["groups"][1]["apps"].pop(), "U_pocketdrop")
        entry = menu["applications"].pop("U_pocketdrop")
        self.assertEqual(menu, json.loads(self.initial))
        self.assertEqual(entry["path"], "/mnt/ext1/applications/PocketDrop.app")
        self.assertEqual(entry["title"], "PocketDrop")
        plain, focused = self.pixels(entry["icon"]), self.pixels(entry["focused_icon"])
        self.assertTrue(2000 < plain.count(0) < 6500)
        self.assertEqual(focused, bytes(255 - p for p in plain))
        self.assertEqual(self.backup.read_bytes(), self.initial)
        before = self.view.stat().st_ino
        (self.apps / "PocketDrop.app").write_bytes(b"upgrade")
        self.assertEqual(self.launch(), "skipped")
        self.assertEqual(self.view.stat().st_ino, before)
        self.assertEqual(self.view.read_bytes(), installed)

    def test_keep_manual_reset_from_previous_release(self):
        self.backup.write_bytes(self.initial)
        self.assertEqual(self.launch(), "skipped")
        self.assertEqual(self.view.read_bytes(), self.initial)
        self.assertFalse(self.icons.exists())

    def test_auto_requires_general_and_accepts_an_empty_group(self):
        data = json.loads(self.initial)
        general = data["view"]["groups"].pop()
        before = json.dumps(data).encode()
        self.view.write_bytes(before)
        self.assertEqual(self.launch(), "skipped")
        self.assertEqual(self.view.read_bytes(), before)
        self.assertFalse(self.backup.exists() or self.icons.exists())
        del general["apps"]
        data["view"]["groups"].append(general)
        self.view.write_text(json.dumps(data))
        self.assertEqual(self.launch(), "installed")
        self.assertEqual(json.loads(self.view.read_bytes())["view"]["groups"][1]["apps"], ["U_pocketdrop"])

    def test_replace_firmware_shortcut_in_place(self):
        menu = json.loads(self.initial)
        menu["applications"]["UR_PocketDrop"] = {"path": "applications/PocketDrop.app", "title": "@PocketDrop"}
        menu["view"]["groups"][1]["apps"].insert(0, "UR_PocketDrop")
        original = json.dumps(menu).encode()
        self.view.write_bytes(original)
        self.assertEqual(self.launch(), "installed")
        self.assertEqual(self.backup.read_bytes(), original)
        updated = json.loads(self.view.read_bytes())
        self.assertNotIn("UR_PocketDrop", updated["applications"])
        self.assertEqual(updated["view"]["groups"][1]["apps"], ["U_pocketdrop", "PB_Calc", "U_notes"])
        self.assertEqual(updated["view"]["groups"][0], menu["view"]["groups"][0])

    def test_preserve_moved_shortcuts(self):
        for key in ["U_pocketdrop", "UR_PocketDrop"]:
            menu = json.loads(self.initial)
            menu["view"]["groups"][0]["apps"].append(key)
            data = json.dumps(menu).encode()
            self.view.write_bytes(data)
            self.assertEqual(self.launch(), "skipped")
            self.assertEqual(self.view.read_bytes(), data)
            self.assertFalse(self.icons.exists() or self.backup.exists())

    def test_market_and_custom_entries(self):
        for key in ["U_pocketdrop", "U_PocketDrop", "U_external", "UR_PocketDrop"]:
            menu = json.loads(self.initial)
            menu["applications"][key] = {
                "path": "/mnt/ext1/applications/PocketDrop.app",
                "icon": {"path": "applications/icons/market_pocketdrop.bmp"},
            }
            menu["view"]["groups"][0]["apps"].append(key)
            data = json.dumps(menu).encode()
            self.view.write_bytes(data)
            self.assertEqual(self.launch(), "skipped")
            self.assertEqual(self.view.read_bytes(), data)
            self.assertFalse(self.icons.exists() or self.backup.exists())

    def test_skip_unknown_or_broken_desktops(self):
        for data in [b"{}", self.initial[:100], self.initial + b"\0bad", b" " * 262145,
                     b'{"applications":{},"view":{"groups":[{"title":"@General","apps":1}]}}',
                     b'{"applications":[],"view":{"groups":[]}}']:
            self.view.write_bytes(data)
            self.assertEqual(self.launch(), "skipped")
            self.assertEqual(self.view.read_bytes(), data)
        self.view.unlink()
        self.assertEqual(self.launch(), "skipped")
        self.assertFalse(self.view.exists() or self.icons.exists() or self.backup.exists())

    def test_write_failures_and_symlinks(self):
        self.backup.mkdir()
        self.assertEqual(self.launch(), "skipped")
        self.backup.rmdir()
        self.icons.symlink_to(self.view.parent, target_is_directory=True)
        self.assertEqual(self.launch(), "skipped")
        self.assertFalse((self.view.parent / "pocketdrop.bmp").exists())
        self.icons.unlink()
        self.icons.mkdir()
        custom = self.icons / "pocketdrop.bmp"
        custom.write_bytes(b"mine")
        self.assertEqual(self.launch(), "skipped")
        self.assertEqual(custom.read_bytes(), b"mine")
        self.assertEqual(self.view.read_bytes(), self.initial)
        self.assertFalse(self.backup.exists())
        custom.unlink()
        self.assertEqual(self.launch(), "installed")


if __name__ == "__main__":
    unittest.main()
