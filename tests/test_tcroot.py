"""Host-only contract checks. Never runs a privileged mount or chroot."""
import itertools
import pathlib
import subprocess
import tempfile
import unittest

ROOT = pathlib.Path(__file__).resolve().parents[1]
SOURCE = ROOT / "app/src/main/cpp/root/tcroot.c"


class ParserTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.tmp = tempfile.TemporaryDirectory()
        cls.exe = pathlib.Path(cls.tmp.name) / "tcroot"
        subprocess.run(["cc", "-std=c11", "-Wall", "-Wextra", "-Werror", "-O2",
                        str(SOURCE), "-o", str(cls.exe)], check=True)

    @classmethod
    def tearDownClass(cls):
        cls.tmp.cleanup()

    def call(self, *args):
        return subprocess.run([str(self.exe), *args], capture_output=True, text=True, timeout=5)

    def test_valid_codes_and_uids(self):
        for code, uid in itertools.product(["a", "XFCE-01", "a_b", "Z" * 64], ["10000", "12345", "19999"]):
            with self.subTest(code=code, uid=uid):
                self.assertEqual(self.call("validate", code, uid).returncode, 0)

    def test_reject_paths_reserved_and_shell_meta(self):
        for code in ["", ".", "..", "/etc", "../xfce", "a/b", "a\\b", "a;id", "a$(id)",
                     "a\n", "a b", "-a", "a" * 65, "é", "files", "cache",
                     "shared_prefs", "databases", "no_backup", "code_cache"]:
            with self.subTest(code=code):
                self.assertEqual(self.call("validate", code, "10001").returncode, 2)

    def test_reject_privileged_and_other_user_uids(self):
        for uid in ["0", "9999", "1000", "2000", "20000", "1010001", "+10001", "10001x",
                    "10001\n", "010001", "-10001", "999999999999999999999"]:
            with self.subTest(uid=uid):
                self.assertEqual(self.call("validate", "xfce", uid).returncode, 2)

    def test_only_fixed_operations_and_arguments(self):
        for args in [(), ("validate",), ("exec", "xfce", "10001"),
                     ("validate", "xfce", "10001", "/bin/sh"),
                     ("shell", "../etc", "10001"), ("check", "xfce", "0")]:
            self.assertEqual(self.call(*args).returncode, 2)

    def test_mountpoint_open_rejects_symlinks(self):
        # Exercise the production descriptor-opening boundary on harmless fixtures.
        fixture = pathlib.Path(self.tmp.name) / "mountpoint-fixture"
        fixture.mkdir(exist_ok=True)
        (fixture / "real").mkdir(exist_ok=True)
        (fixture / "link").symlink_to("real", target_is_directory=True)
        (fixture / "file").write_text("not a directory")
        harness = pathlib.Path(self.tmp.name) / "mountpoint_test.c"
        harness.write_text(
            '#define main tcroot_main\n'
            '#include "' + str(SOURCE) + '"\n'
            '#undef main\n'
            'int main(int argc, char **argv) {\n'
            '  if (argc != 3) return 2;\n'
            '  int root = dir_at(AT_FDCWD, argv[1]);\n'
            '  int fd = dir_at(root, argv[2]);\n'
            '  close(fd); close(root); return 0;\n'
            '}\n'
        )
        exe = pathlib.Path(self.tmp.name) / "mountpoint_test"
        subprocess.run(["cc", "-std=c11", "-Wall", "-Wextra", "-Werror",
                        str(harness), "-o", str(exe)], check=True)
        for name, expected in [("real", 0), ("link", 1), ("file", 1), ("missing", 1)]:
            result = subprocess.run([str(exe), str(fixture), name], capture_output=True, timeout=5)
            self.assertEqual(result.returncode, expected, name)


if __name__ == "__main__":
    unittest.main(verbosity=2)
