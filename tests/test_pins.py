"""Pins that must repeat one another (scripts/check_pins.py): the class is a pin
moved in one place and left behind in another. Each check is shown passing on
the repository as it is, and failing on a copy that drifted (the negative
controls)."""
import importlib.util
import json
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
SPEC = importlib.util.spec_from_file_location("check_pins", ROOT / "scripts/check_pins.py")
PINS = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(PINS)

HARNESS = "a" * 40
OTHER = "b" * 40


class Repository(unittest.TestCase):
    def test_repository_pins_agree(self):
        self.assertEqual(PINS.repository_problems(ROOT), [])

    def copy(self, directory):
        target = Path(directory)
        (target / ".github/workflows").mkdir(parents=True)
        (target / "third_party").mkdir()
        for name in ("harness.lock", "third_party/gui-forms.lock.json"):
            shutil.copy(ROOT / name, target / name)
        for workflow in (ROOT / ".github/workflows").glob("*.yml"):
            shutil.copy(workflow, target / ".github/workflows" / workflow.name)
        return target

    def test_a_moved_harness_lock_is_caught_in_every_reusable_workflow_call(self):
        with tempfile.TemporaryDirectory() as directory:
            target = self.copy(directory)
            lock = target / "harness.lock"
            lock.write_text(PINS.LOCK_LINE.sub('commit = "' + OTHER + '"', lock.read_text()))
            calls = sum(len(PINS.HARNESS_USE.findall(path.read_text()))
                        for path in (target / ".github/workflows").glob("*.yml"))
            self.assertGreater(calls, 0, "the workflows call no template_harness workflow; nothing to control")
            problems = PINS.repository_problems(target)
            self.assertEqual(len([p for p in problems if "calls template_harness" in p]), calls)

    def test_a_relative_emsdk_python_is_caught(self):
        with tempfile.TemporaryDirectory() as directory:
            target = self.copy(directory)
            web = target / ".github/workflows/web.yml"
            text = web.read_text()
            self.assertIn("EMSDK_PYTHON:", text, "web.yml sets no EMSDK_PYTHON; nothing to control")
            web.write_text(PINS.EMSDK_PYTHON.sub("      EMSDK_PYTHON: python3", text))
            self.assertTrue(any("EMSDK_PYTHON" in p for p in PINS.repository_problems(target)))


class Texts(unittest.TestCase):
    def test_lock_commit(self):
        self.assertEqual(PINS.lock_commit('commit = "' + HARNESS + '"\n', "lock", []), HARNESS)
        for text in ('commit = "' + HARNESS[:39] + '"\n', 'commit = "' + HARNESS.upper() + '"\n', "",
                     'commit = "' + HARNESS + '"\ncommit = "' + HARNESS + '"\n'):
            with self.subTest(text=text):
                problems = []
                self.assertEqual(PINS.lock_commit(text, "lock", problems), "")
                self.assertEqual(len(problems), 1)

    def test_gui_forms_commit(self):
        self.assertEqual(PINS.gui_forms_commit(json.dumps({"commit": HARNESS}), []), HARNESS)
        for text in ("{", json.dumps({"commit": "main"}), json.dumps([HARNESS])):
            with self.subTest(text=text):
                problems = []
                self.assertEqual(PINS.gui_forms_commit(text, problems), "")
                self.assertEqual(len(problems), 1)

    def test_workflow(self):
        good = ("    uses: malkuth-software/template_harness/.github/workflows/x.yml@" + HARNESS + "\n"
                "      EMSDK_PYTHON: /usr/bin/python3\n"
                "      EMSDK_PYTHON: ${{ steps.python.outputs.path }}\n")
        self.assertEqual(PINS.workflow_problems("w", good, HARNESS), [])
        self.assertEqual(len(PINS.workflow_problems("w", good, OTHER)), 1)
        for value in ("python3", "'python3'", "bin/python3"):
            with self.subTest(value=value):
                text = "      EMSDK_PYTHON: " + value + "\n"
                self.assertEqual(len(PINS.workflow_problems("w", text, HARNESS)), 1)


class Checkout(unittest.TestCase):
    def checkout(self, directory, harness):
        path = Path(directory)
        subprocess.run(["git", "init", "-q", str(path)], check=True)
        (path / "harness.lock").write_text('[harness]\ncommit = "' + harness + '"\n')
        subprocess.run(["git", "-C", str(path), "add", "harness.lock"], check=True)
        subprocess.run(["git", "-C", str(path), "-c", "user.name=t", "-c", "user.email=t@example.invalid",
                        "commit", "-q", "-m", "pin"], check=True)
        head = subprocess.run(["git", "-C", str(path), "rev-parse", "HEAD"], capture_output=True, text=True,
                              check=True).stdout.strip()
        return path, head

    def test_checkout_harness_and_commit(self):
        with tempfile.TemporaryDirectory() as directory:
            path, head = self.checkout(directory, HARNESS)
            self.assertEqual(PINS.checkout_problems(path, head, HARNESS), [])
            self.assertEqual(len(PINS.checkout_problems(path, head, OTHER)), 1)
            self.assertEqual(len(PINS.checkout_problems(path, OTHER, HARNESS)), 1)


if __name__ == "__main__":
    unittest.main()
