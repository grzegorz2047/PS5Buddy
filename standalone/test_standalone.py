# SPDX-License-Identifier: MIT
"""Unit tests for PS5Buddy standalone (PPSA83602) staging, packaging, and metadata."""

import json
from pathlib import Path
import struct
import sys
from tempfile import TemporaryDirectory
import unittest
from unittest.mock import patch
import zipfile

from standalone import image, stage


ROOT = Path(__file__).resolve().parent.parent


def make_fake_runtime(root: Path) -> Path:
    rt = root / "runtime"
    rt.mkdir(parents=True)
    for name in stage.RUNTIME_FILES:
        (rt / name).write_bytes(b"MZ" + name.encode("ascii") + b"\x00" * 64)
    lic = rt / "licenses"
    lic.mkdir()
    (lic / "OpenSSL.txt").write_text("Apache-2.0\n", encoding="utf-8")
    return rt


def make_fake_prefix_seed(root: Path) -> Path:
    seed = root / "prefix-seed"
    (seed / "dosdevices").mkdir(parents=True)
    (seed / "drive_c/windows/system32").mkdir(parents=True)
    (seed / "drive_c/windows/system32/cryptbase.dll").write_bytes(b"MZCRYPTBASE")
    (seed / "dosdevices/.pw-symlinks").write_text(
        "c:\t../drive_c\nd:\t/mnt/ext1\ne:\t/mnt/usb0\nf:\t/data\nz:\t/\n",
        encoding="utf-8",
    )
    for reg in ("system.reg", "user.reg", "userdef.reg"):
        (seed / reg).write_text("WINE REGISTRY Version 2\n", encoding="utf-8")
    return seed


def make_fake_runner(root: Path) -> Path:
    runner = root / "runner"
    (runner / "sce_sys").mkdir(parents=True)
    (runner / "sce_module").mkdir(parents=True)
    (runner / "win/wine/lib/wine/x86_64-unix").mkdir(parents=True)
    (runner / "eboot.bin").write_bytes(b"\x4f\x15\x3d\x1dRUNNER")
    (runner / "lapy.elf").write_bytes(b"\x7fELFLAPY")
    (runner / "sce_module/libc.prx").write_bytes(b"\x4f\x15\x3d\x1dLIBC")
    (runner / "win/wine/lib/wine/x86_64-unix/ntdll.prx").write_bytes(b"\x4f\x15\x3d\x1dNTDLL")
    (runner / "win/wine/lib/wine/x86_64-unix/wineps5.prx").write_bytes(b"\x4f\x15\x3d\x1dWINEPS5")
    (runner / "win/wine/lib/wine/x86_64-unix/wineserver.prx").write_bytes(b"\x4f\x15\x3d\x1dSERVER")
    (runner / "SOURCES.txt").write_text("prospero-win\n", encoding="utf-8")
    (runner / "sce_sys/icon0.png").write_bytes((ROOT / "standalone/assets/icon0.png").read_bytes())
    (runner / "sce_sys/param.json").write_text(json.dumps({
        "titleId": stage.TITLE_ID,
        "conceptId": stage.TITLE_ID[4:],
        "contentId": f"UP9000-{stage.TITLE_ID}_00-PS5BUDDYVOICE001",
        "contentVersion": "01.000.001",
        "localizedParameters": {
            "defaultLanguage": "en-US",
            "en-US": {"titleName": "OldName"},
        },
    }), encoding="utf-8")
    return runner


class StandaloneTests(unittest.TestCase):
    def test_sce_sys_metadata_and_icon(self) -> None:
        param = json.loads((ROOT / "sce_sys/param.json").read_text(encoding="utf-8-sig"))
        self.assertEqual(param["titleId"], "PPSA83602")
        self.assertEqual(param["localizedParameters"]["en-US"]["titleName"], "PS5Buddy")
        for icon in (ROOT / "sce_sys/icon0.png", ROOT / "standalone/assets/icon0.png"):
            png = icon.read_bytes()
            self.assertTrue(png.startswith(b"\x89PNG\r\n\x1a\n"))
            w, h = struct.unpack(">II", png[16:24])
            self.assertEqual((w, h), (512, 512))

    def test_stage_data_seed_and_runtime_stamp(self) -> None:
        with TemporaryDirectory() as tmp:
            root = Path(tmp)
            rt = make_fake_runtime(root)
            seed = make_fake_prefix_seed(root)
            out = root / "PPSA83602-seed"
            stage.stage(rt, out, seed=seed)

            app = out / stage.APP_SUBDIR
            for name in stage.RUNTIME_FILES:
                self.assertTrue((app / name).is_file())
            self.assertTrue((app / stage.APP_ARGS).is_file())
            stamp = (app / "runtime-stamp.txt").read_text(encoding="ascii").strip()
            self.assertEqual(len(stamp), 64)
            self.assertEqual(
                (out / "profiles/profiles.lst").read_text(encoding="ascii").splitlines(),
                [stage.APP_PROFILE],
            )
            self.assertTrue((out / "profiles" / stage.APP_PROFILE).is_file())
            self.assertTrue((app / "licenses/PS5Buddy-MIT.txt").is_file())
            self.assertTrue((app / "licenses/OpenSSL.txt").is_file())

    def test_build_image_and_prosperostore_zip(self) -> None:
        with TemporaryDirectory() as tmp:
            root = Path(tmp)
            rt = make_fake_runtime(root)
            seed = make_fake_prefix_seed(root)
            runner = make_fake_runner(root)
            launcher = root / "eboot-mit.bin"
            launcher.write_bytes(b"\x4f\x15\x3d\x1dMITLAUNCHER")
            data_seed = root / "seed-stage"
            stage.stage(rt, data_seed, seed=seed)

            fake_ufs2 = root / "UFS2Tool.exe"
            fake_ufs2.write_bytes(b"fake")
            ffpkg_out = root / "dist/PPSA83602.ffpkg"
            zip_out = root / "dist/PPSA83602.zip"
            recorded: list[list[str]] = []

            def fake_run(cmd: list[str], check: bool = True) -> None:
                self.assertTrue(check)
                recorded.append(cmd)
                if "newfs" in cmd:
                    Path(cmd[-2]).write_bytes(b"UFS2FAKEIMAGE")

            with patch.object(image.subprocess, "run", side_effect=fake_run):
                digest = image.build_image(
                    runner, ffpkg_out, fake_ufs2,
                    launcher=launcher, data_seed=data_seed,
                    content_version="01.000.002", zip_output=zip_out,
                )

            self.assertEqual(len(digest), 64)
            self.assertTrue(ffpkg_out.is_file())
            self.assertTrue(zip_out.is_file())

            with zipfile.ZipFile(zip_out, "r") as zf:
                names = set(zf.namelist())
                self.assertIn("PPSA83602/eboot.bin", names)
                self.assertIn("PPSA83602/runtime/pw_runner.bin", names)
                self.assertIn("PPSA83602/lapy.elf", names)
                self.assertIn("PPSA83602/data-seed/prefix/drive_c/PS5Buddy/ps5buddy.exe", names)
                self.assertIn("PPSA83602/data-seed/prefix/drive_c/PS5Buddy/runtime-stamp.txt", names)
                self.assertIn("PPSA83602/data-seed/profiles/ps5buddy-haru.profile", names)
                self.assertEqual(zf.read("PPSA83602/eboot.bin"), b"\x4f\x15\x3d\x1dMITLAUNCHER")
                self.assertEqual(zf.read("PPSA83602/runtime/pw_runner.bin"), b"\x4f\x15\x3d\x1dRUNNER")
                param = json.loads(zf.read("PPSA83602/sce_sys/param.json").decode("utf-8"))
                self.assertEqual(param["contentVersion"], "01.000.002")
                self.assertEqual(param["localizedParameters"]["en-US"]["titleName"], "PS5Buddy")
                eboot_mode = (zf.getinfo("PPSA83602/eboot.bin").external_attr >> 16) & 0o777
                runner_mode = (zf.getinfo("PPSA83602/runtime/pw_runner.bin").external_attr >> 16) & 0o777
                lapy_mode = (zf.getinfo("PPSA83602/lapy.elf").external_attr >> 16) & 0o777
                param_mode = (zf.getinfo("PPSA83602/sce_sys/param.json").external_attr >> 16) & 0o777
                self.assertEqual(eboot_mode, 0o755)
                self.assertEqual(runner_mode, 0o755)
                self.assertEqual(lapy_mode, 0o755)
                self.assertEqual(param_mode, 0o644)

            self.assertTrue(any("fsck_ufs" in cmd for cmd in recorded))
            self.assertTrue(any("/eboot.bin" in cmd and "755" in cmd for cmd in recorded))


if __name__ == "__main__":
    unittest.main()
