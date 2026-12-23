import os
from pathlib import Path
import runpy
import subprocess
import sys
import tempfile
import unittest
from unittest.mock import patch

import littlefs


class FakeEnv(dict):
    def PioPlatform(self):
        return self

    def BoardConfig(self):
        return {}

    def get_package_dir(self, name):
        return ""

    def GetProjectOption(self, name, default):
        return self.get(name, default)

    def subst(self, value):
        return self["BUILD_DIR"] if value == "$BUILD_DIR" else value

    def AddCustomTarget(self, **kwargs):
        pass


class DownloadFilesystemTests(unittest.TestCase):
    def setUp(self):
        self.temporary = tempfile.TemporaryDirectory()
        self.addCleanup(self.temporary.cleanup)
        self.root = Path(self.temporary.name)
        self.output = self.root / "unpacked"
        self.env = FakeEnv(
            PROJECT_DIR=str(self.root),
            BUILD_DIR=str(self.root / "build"),
            PYTHONEXE=sys.executable,
            UPLOAD_PORT="test",
            custom_unpack_dir=str(self.output),
        )
        self.script = runpy.run_path(
            str(Path(__file__).resolve().parents[1] / "download_fs.py"),
            init_globals={"Import": lambda name: None, "env": self.env},
        )
        self.info = self.script["FS_Info"](0, 65536, 256, 4096)
        self.image = self.root / "image.bin"
        fs = littlefs.LittleFS(block_size=4096, block_count=16, filename_encoding="latin-1")
        with fs.open("/preset.json", "wb") as file:
            file.write(b'{"name":"preset"}')
        with fs.open("/unusual-\xf0.txt", "wb") as file:
            file.write(b"content")
        fs.unmount()
        self.image.write_bytes(fs.context.buffer)

    def test_extracts_and_preserves_previous_backup(self):
        self.output.mkdir()
        (self.output / "old.txt").write_text("previous")
        result = self.script["unpack_fs"](self.info, str(self.image))
        self.assertEqual(result, str(self.output))
        self.assertEqual((self.output / "preset.json").read_bytes(), b'{"name":"preset"}')
        self.assertEqual((self.output / "unusual-\xf0.txt").read_bytes(), b"content")
        backups = list(self.root.glob("unpacked.previous-*/unpacked/old.txt"))
        self.assertEqual(len(backups), 1)
        self.assertEqual(backups[0].read_text(), "previous")

    def test_invalid_image_leaves_previous_backup_untouched(self):
        self.output.mkdir()
        (self.output / "old.txt").write_text("previous")
        self.image.write_bytes(b"\xff" * self.info.length)
        with self.assertRaisesRegex(RuntimeError, "Filesystem extraction failed"):
            self.script["unpack_fs"](self.info, str(self.image))
        self.assertEqual((self.output / "old.txt").read_text(), "previous")
        self.assertFalse(list(self.root.glob("unpacked.previous-*")))

    def test_valid_utf8_filenames_are_preserved(self):
        fs = littlefs.LittleFS(block_size=4096, block_count=16)
        with fs.open("/caf\u00e9.txt", "wb") as file:
            file.write(b"content")
        fs.unmount()
        self.image.write_bytes(fs.context.buffer)
        self.script["unpack_fs"](self.info, str(self.image))
        self.assertEqual((self.output / "caf\u00e9.txt").read_bytes(), b"content")

    def test_failed_download_preserves_existing_image(self):
        build = self.root / "build"
        build.mkdir()
        previous = build / "downloaded_fs_0x0_0x10000.bin"
        previous.write_bytes(b"previous")
        with patch("subprocess.run", side_effect=subprocess.CalledProcessError(1, "esptool")):
            with self.assertRaises(subprocess.CalledProcessError):
                self.script["download_fs"](self.info)
        self.assertEqual(previous.read_bytes(), b"previous")

    def test_short_download_preserves_existing_image(self):
        build = self.root / "build"
        build.mkdir()
        previous = build / "downloaded_fs_0x0_0x10000.bin"
        previous.write_bytes(b"previous")

        def short_read(command, **kwargs):
            Path(command[-1]).write_bytes(b"partial")

        with patch("subprocess.run", side_effect=short_read):
            with self.assertRaisesRegex(RuntimeError, "unexpected size"):
                self.script["download_fs"](self.info)
        self.assertEqual(previous.read_bytes(), b"previous")

    def test_failed_partition_read_does_not_use_stale_table(self):
        (self.root / "partition_table_from_flash.bin").write_bytes(b"stale")
        with patch("subprocess.run", side_effect=subprocess.CalledProcessError(1, "esptool")):
            with self.assertRaises(subprocess.CalledProcessError):
                self.script["get_partition_table"]()
        self.assertNotIn("FS_START", self.env)

    def test_missing_dependency_stops_before_reading_device(self):
        with patch("subprocess.run", side_effect=subprocess.CalledProcessError(1, "python")) as run:
            with self.assertRaisesRegex(RuntimeError, "requirements-downloadfs.txt"):
                self.script["command_download_fs"]()
        self.assertEqual(run.call_count, 1)

    def test_rejects_project_directory_as_output(self):
        self.env["custom_unpack_dir"] = str(self.root)
        with self.assertRaises(ValueError):
            self.script["unpack_fs"](self.info, str(self.image))


if __name__ == "__main__":
    unittest.main()
