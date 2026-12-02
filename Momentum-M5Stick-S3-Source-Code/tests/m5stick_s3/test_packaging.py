import contextlib
import importlib.util
import io
import json
from pathlib import Path
import tempfile
import unittest
import zipfile

ROOT = Path(__file__).resolve().parents[2]


def load(name):
    spec = importlib.util.spec_from_file_location(name, ROOT / "tools" / f"{name}.py")
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


build_tool = load("build_m5stick_s3")
sd_tool = load("prepare_m5stick_sdcard")


class PackagingTests(unittest.TestCase):
    def setUp(self):
        self.temporary = tempfile.TemporaryDirectory()
        self.addCleanup(self.temporary.cleanup)
        self.root = Path(self.temporary.name)
        self.build = self.root / "build"
        self.build.mkdir()
        (self.build / "sdkconfig").write_text(
            'CONFIG_ESPTOOLPY_FLASHSIZE="8MB"\npartitions_internal_8mb.csv\n')
        self.app = bytearray(1024)
        self.app[0] = 0xE9
        self.app[3] = 0x30
        self.app[0x30:0x30+10] = b"0.1.0-m5s3"
        self.app[0x50:0x50+17] = b"momentum_m5sticks3"
        for name, (path, offset) in build_tool.FILES.items():
            target = self.build / path
            target.parent.mkdir(exist_ok=True)
            target.write_bytes(self.app if name == "momentum_m5sticks3.bin" else
                               bytes(0x3D0000) if name == "storage.bin" else bytes(64))
        self.args = {"flash_files": {hex(offset): path for path, offset in build_tool.FILES.values()}}
        (self.build / "flasher_args.json").write_text(json.dumps(self.args))

    def package(self):
        with contextlib.redirect_stdout(io.StringIO()):
            build_tool.package(self.build, self.root / "bin")

    def test_complete_bundle(self):
        self.package()
        info = json.loads((self.root / "bin/build-info.json").read_text())
        self.assertEqual(info["board"], "m5stack_sticks3")
        self.assertEqual(info["version"], "0.1.0-m5s3")
        self.assertEqual(len(info["parts"]), 4)
        self.assertIn("0x410000", (self.root / "bin/FLASHING.md").read_text())
        self.assertFalse(info["ota"])

    def test_rejects_tembed_before_creating_output(self):
        app = self.build / "momentum_m5sticks3.bin"
        data = bytearray(app.read_bytes())
        data[0x50:0x70] = b"furi_esp32".ljust(32, b"\0")
        app.write_bytes(data)
        with self.assertRaises(ValueError): self.package()
        self.assertFalse((self.root / "bin").exists())

    def test_rejects_16mb_image(self):
        self.app[3] = 0x40
        (self.build / "momentum_m5sticks3.bin").write_bytes(self.app)
        with self.assertRaises(ValueError): self.package()

    def test_rejects_wrong_storage_offset(self):
        self.args["flash_files"]["0xe000"] = self.args["flash_files"].pop("0x410000")
        (self.build / "flasher_args.json").write_text(json.dumps(self.args))
        with self.assertRaises(ValueError): self.package()

    def test_rejects_truncated_storage(self):
        (self.build / "storage.bin").write_bytes(b"truncated")
        with self.assertRaises(ValueError): self.package()
        self.assertFalse((self.root / "bin").exists())

    def test_missing_part_does_not_touch_existing_output(self):
        output = self.root / "bin"
        output.mkdir()
        (output / "keep.txt").write_text("keep")
        (self.build / "bootloader/bootloader.bin").unlink()
        with self.assertRaises(FileNotFoundError): self.package()
        self.assertEqual(list(output.iterdir()), [output / "keep.txt"])

    def test_sd_preserves_assets_and_updates_manifests(self):
        source = self.root / "original.zip"
        output = self.root / "m5.zip"
        with zipfile.ZipFile(source, "w") as archive:
            archive.writestr("asset_packs/Hunter/Icons/example.bm", b"\x00\xffunchanged")
            archive.writestr("apps/Games/doom.fap", b"native320")
            archive.writestr("apps/Games/chess.fap", b"canvas128")
            archive.writestr("apps_data/doom/doom1.wad", b"wad")
            archive.writestr("README.md", b"old readme")
        with contextlib.redirect_stdout(io.StringIO()): sd_tool.prepare(source, output)
        with zipfile.ZipFile(output) as archive:
            self.assertIsNone(archive.testzip())
            self.assertEqual(archive.read("asset_packs/Hunter/Icons/example.bm"), b"\x00\xffunchanged")
            self.assertEqual(archive.read("apps/Games/chess.fap"), b"canvas128")
            self.assertNotIn("apps/Games/doom.fap", archive.namelist())
            self.assertNotIn("apps_data/doom/doom1.wad", archive.namelist())
            self.assertNotIn("doom.fap", archive.read("files.txt").decode())
            self.assertIn("apps/Games/chess.fap", archive.read("Manifest").decode())

    def test_sd_rejects_parent_paths(self):
        source = self.root / "bad.zip"
        with zipfile.ZipFile(source, "w") as archive:
            archive.writestr("../../escape.bin", b"bad")
        with self.assertRaises(ValueError): sd_tool.prepare(source, self.root / "out.zip")
        self.assertFalse((self.root / "out.zip").exists())


if __name__ == "__main__": unittest.main()
