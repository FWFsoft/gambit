"""Run cmake/MakeWindowsZip.cmake on stand-in files (no Windows, no build)."""

import os
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest
import zipfile


ROOT = Path(__file__).resolve().parents[1]
CMAKE = os.environ.get("CMAKE_COMMAND") or shutil.which("cmake")
GIT = shutil.which("git")


def git(repo, *args):
    subprocess.run(["git", "-C", str(repo), "-c", "user.name=t",
                    "-c", "user.email=t@example.com", *args],
                   check=True, capture_output=True)


@unittest.skipUnless(CMAKE and GIT, "cmake and git are required")
class WindowsZipTests(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory(prefix="gambit zip test ")
        self.addCleanup(temp.cleanup)
        self.root = Path(temp.name).resolve()
        # A fake repository: tracked assets and readme, plus stray files.
        self.src = self.root / "src"
        (self.src / "assets/maps").mkdir(parents=True)
        (self.src / "docs/windows").mkdir(parents=True)
        (self.src / "assets/maps/a.tmx").write_text("map")
        (self.src / "assets/hero.png").write_text("png")
        (self.src / "docs/windows/README.txt").write_text("readme")
        git(self.src, "init", "-q")
        git(self.src, "add", ".")
        git(self.src, "commit", "-q", "-m", "x")
        # A fake Release folder and Visual C++ runtime.
        self.rel = self.root / "Release"
        self.rel.mkdir()
        for n in ("Client.exe", "Server.exe", "SDL2.dll", "enet.dll",
                  "libsodium.dll", "tmxlite.dll"):
            (self.rel / n).write_text(n)
        self.crt = self.root / "crt"
        self.crt.mkdir()
        self.crt_list = self.root / "crt.txt"
        self.set_crt("vcruntime140.dll", "msvcp140.dll")
        self.out = self.root / "dist"

    def set_crt(self, *names):
        paths = []
        for n in names:
            (self.crt / n).write_text(n)
            paths.append(str(self.crt / n))
        self.crt_list.write_text("\n".join(paths) + "\n")

    def run_script(self, **extra_env):
        env = os.environ.copy()
        env.pop("GITHUB_SHA", None)
        env.pop("GITHUB_ENV", None)
        env.update(extra_env)
        return subprocess.run(
            [CMAKE, f"-DSOURCE_DIR={self.src}", f"-DRELEASE_DIR={self.rel}",
             f"-DCRT_LIST={self.crt_list}", f"-DOUT_DIR={self.out}",
             "-P", str(ROOT / "cmake/MakeWindowsZip.cmake")],
            capture_output=True, text=True, env=env)

    def head(self):
        r = subprocess.run(["git", "-C", str(self.src), "rev-parse", "HEAD"],
                           capture_output=True, text=True, check=True)
        return r.stdout.strip()

    def test_builds_the_zip_from_an_explicit_list(self):
        # Stray files in the working folder and the Release folder.
        (self.src / "settings.ini").write_text("host=secret")
        (self.src / "assets/settings.ini").write_text("host=secret")
        (self.src / "assets/test_output").mkdir()
        (self.src / "assets/test_output/frame.png").write_text("x")
        (self.rel / "settings.ini").write_text("host=secret")
        r = self.run_script()
        self.assertEqual(r.returncode, 0, r.stderr)
        name = f"AlienArena-windows-{self.head()[:7]}"
        zf = zipfile.ZipFile(self.out / f"{name}.zip")
        files = sorted(n for n in zf.namelist() if not n.endswith("/"))
        self.assertEqual(files, sorted(
            f"{name}/{p}" for p in (
                "Client.exe", "Server.exe", "SDL2.dll", "enet.dll",
                "libsodium.dll", "tmxlite.dll", "vcruntime140.dll",
                "msvcp140.dll", "README.txt",
                "VERSION.txt", "assets/hero.png", "assets/maps/a.tmx")))
        version = zf.read(f"{name}/VERSION.txt").decode()
        self.assertIn(f"commit {self.head()}\r\n", version)
        self.assertIn("built ", version)

    def test_dirty_tree_is_marked(self):
        (self.src / "assets/hero.png").write_text("changed")
        r = self.run_script()
        self.assertEqual(r.returncode, 0, r.stderr)
        name = f"AlienArena-windows-{self.head()[:7]}-dirty"
        zf = zipfile.ZipFile(self.out / f"{name}.zip")
        self.assertIn(f"commit {self.head()}-dirty",
                      zf.read(f"{name}/VERSION.txt").decode())

    def test_github_sha_names_the_zip_and_is_exported(self):
        env_file = self.root / "github_env"
        sha = "0123456789abcdef0123456789abcdef01234567"
        r = self.run_script(GITHUB_SHA=sha, GITHUB_ENV=str(env_file))
        self.assertEqual(r.returncode, 0, r.stderr)
        self.assertTrue((self.out / "AlienArena-windows-0123456.zip").exists())
        self.assertEqual(env_file.read_text(),
                         "ZIP_NAME=AlienArena-windows-0123456\n")

    def assert_fails(self, text):
        r = self.run_script()
        self.assertNotEqual(r.returncode, 0)
        # CMake wraps FATAL_ERROR text at a width that depends on the path.
        self.assertIn(text, " ".join(r.stderr.split()))
        self.assertEqual(list(self.out.glob("*.zip")) if self.out.exists() else [], [])

    def test_missing_runtime_dll_file(self):
        (self.crt / "msvcp140.dll").unlink()
        self.assert_fails("Visual C++ runtime DLL not found")

    def test_missing_required_runtime_dll(self):
        self.set_crt("vcruntime140.dll")
        self.assert_fails("msvcp140.dll is not among")

    def test_empty_runtime_list(self):
        self.crt_list.write_text("")
        self.assert_fails("no Visual C++ runtime DLLs")

    def test_missing_readme(self):
        (self.src / "docs/windows/README.txt").unlink()
        self.assert_fails("README.txt is missing")

    def test_missing_exe(self):
        (self.rel / "Server.exe").unlink()
        self.assert_fails("Server.exe is missing")

    def test_missing_libsodium(self):
        (self.rel / "libsodium.dll").unlink()
        self.assert_fails("libsodium.dll did not make it")

    def test_missing_tmxlite(self):
        (self.rel / "tmxlite.dll").unlink()
        self.assert_fails("tmxlite.dll did not make it")

    def test_no_vcpkg_dlls(self):
        (self.rel / "SDL2.dll").unlink()
        (self.rel / "enet.dll").unlink()
        (self.rel / "libsodium.dll").unlink()
        (self.rel / "tmxlite.dll").unlink()
        self.assert_fails("no DLLs")


if __name__ == "__main__":
    unittest.main()
