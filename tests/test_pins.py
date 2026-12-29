"""Plan Paint's pins (scripts/check_pins.py): the class is a GUI.Forms or harness
pin that is malformed, left behind in a second place, or drifted from the
resolved build. Each check is shown passing on the repository as it is, and
failing on a copy that drifted (the negative controls)."""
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

DEVKIT = "a" * 40
OTHER = "b" * 40
PIN = {"repository": "malkuth-software/gui_forms", "major": 1, "minimum": "1.0.6", "minimum_revision": OTHER,
       "channel": "main", "platforms": ["linux-x64", "macos-arm64"]}


def record(**changes):
    value = {"repository": PIN["repository"], "revision": DEVKIT, "version": "1.0.7",
             "minimum_revision": OTHER}
    value.update(changes)
    return value


class Repository(unittest.TestCase):
    def test_repository_pins_agree(self):
        self.assertEqual(PINS.repository_problems(ROOT), [])

    def copy(self, directory):
        target = Path(directory)
        for name in ("harness.lock", "devkit.toml"):
            shutil.copy(ROOT / name, target / name)
        shutil.copytree(ROOT / ".github", target / ".github")
        return target

    def test_a_source_pin_beside_the_devkit_pin_is_caught(self):
        for name in PINS.SOURCE_PINS:
            with self.subTest(name=name), tempfile.TemporaryDirectory() as directory:
                target = self.copy(directory)
                (target / name).parent.mkdir(parents=True, exist_ok=True)
                (target / name).write_text(json.dumps({"commit": OTHER}))
                self.assertEqual(len([p for p in PINS.repository_problems(target) if "source pin" in p]), 1)

    def test_a_missing_devkit_pin_is_caught(self):
        with tempfile.TemporaryDirectory() as directory:
            target = self.copy(directory)
            (target / "devkit.toml").unlink()
            self.assertTrue(any("devkit.toml: missing" in p for p in PINS.repository_problems(target)))

    def test_a_literal_gui_forms_checkout_is_caught_in_every_workflow_that_checks_it_out(self):
        with tempfile.TemporaryDirectory() as directory:
            target = self.copy(directory)
            changed = 0
            for workflow in (target / ".github/workflows").glob("*.yml"):
                text = workflow.read_text()
                lines = text.splitlines()
                for index, line in enumerate(lines):
                    if PINS.GUI_FORMS_CHECKOUT.match(line):
                        indent = line[:len(line) - len(line.lstrip())]
                        lines.insert(index + 1, indent + "ref: " + OTHER)
                        changed += 1
                        break
                workflow.write_text("\n".join(lines) + "\n")
            self.assertGreater(changed, 0, "no workflow checks GUI.Forms out; nothing to control")
            # The literal ref is inserted before the expression one, so the scan meets it first.
            problems = [p for p in PINS.repository_problems(target) if "checks GUI.Forms out" in p]
            self.assertEqual(len(problems), changed)

    def test_two_template_harness_commits_are_caught(self):
        with tempfile.TemporaryDirectory() as directory:
            target = self.copy(directory)
            calls = sum(len(PINS.HARNESS_USE.findall(path.read_text()))
                        for path in (target / ".github/workflows").glob("*.yml"))
            self.assertGreater(calls, 0, "the workflows call no template_harness workflow; nothing to control")
            self.assertEqual(PINS.repository_problems(target), [])
            extra = target / ".github/workflows/extra.yml"
            extra.write_text("jobs:\n  x:\n    uses: malkuth-software/template_harness/.github/workflows/y.yml@" +
                             OTHER + "\n")
            self.assertTrue(any("one commit for every call" in p for p in PINS.repository_problems(target)))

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
        self.assertEqual(PINS.lock_commit('commit = "' + DEVKIT + '"\n', "lock", []), DEVKIT)
        for text in ('commit = "' + DEVKIT[:39] + '"\n', 'commit = "' + DEVKIT.upper() + '"\n', "",
                     'commit = "' + DEVKIT + '"\ncommit = "' + DEVKIT + '"\n'):
            with self.subTest(text=text):
                problems = []
                self.assertEqual(PINS.lock_commit(text, "lock", problems), "")
                self.assertEqual(len(problems), 1)

    def test_harness_lock_names_the_devkit(self):
        good = 'repository = "' + PINS.DEVKIT_REPOSITORY + '"\ncommit = "' + DEVKIT + '"\n'
        self.assertEqual(PINS.harness_lock(good, []), DEVKIT)
        for text in (good.replace("gui_forms_devkit", "template_harness"), 'commit = "' + DEVKIT + '"\n'):
            with self.subTest(text=text):
                problems = []
                PINS.harness_lock(text, problems)
                self.assertEqual(len(problems), 1)

    def test_devkit_pin(self):
        def text(**changes):
            pin = dict(PIN, **changes)
            lines = ["[gui_forms]"]
            for key, value in pin.items():
                if value is not None:
                    lines.append(key + " = " + json.dumps(value))
            return "\n".join(lines) + "\n"
        problems = []
        self.assertEqual(PINS.devkit_pin(text(), problems)["minimum"], "1.0.6")
        self.assertEqual(problems, [])
        for changes in ({"repository": "gui_forms"}, {"major": "1"}, {"minimum": "1.0"}, {"minimum": "2.0.0"},
                        {"minimum_revision": OTHER[:12]}, {"channel": "nightly"}, {"platforms": []},
                        {"platforms": ["linux-x64", "haiku-x64"]}, {"platforms": ["macos-arm64"]}):
            with self.subTest(changes=changes):
                problems = []
                self.assertEqual(PINS.devkit_pin(text(**changes), problems), {})
                self.assertEqual(len(problems), 1)
        for broken in ("[gui_forms", "[other]\nmajor = 1\n"):
            with self.subTest(broken=broken):
                problems = []
                self.assertEqual(PINS.devkit_pin(broken, problems), {})
                self.assertEqual(len(problems), 1)

    def test_workflow(self):
        good = ("    uses: malkuth-software/template_harness/.github/workflows/x.yml@" + DEVKIT + "\n"
                "    uses: malkuth-software/gui_forms_devkit/.github/workflows/y.yml@" + DEVKIT + "\n"
                "      - uses: actions/checkout@v4\n"
                "        with:\n"
                "          repository: malkuth-software/gui_forms\n"
                "          path: gui_forms\n"
                "          ref: ${{ steps.resolved.outputs.revision }}\n"
                "      EMSDK_PYTHON: /usr/bin/python3\n"
                "      EMSDK_PYTHON: ${{ steps.python.outputs.path }}\n")
        self.assertEqual(PINS.workflow_problems("w", good, DEVKIT), [])
        self.assertEqual(len(PINS.workflow_problems("w", good, OTHER)), 1)
        for bad in (good.replace("x.yml@" + DEVKIT, "x.yml@main"),
                    good.replace("${{ steps.resolved.outputs.revision }}", OTHER),
                    good.replace("          ref: ${{ steps.resolved.outputs.revision }}\n", ""),
                    good.replace("EMSDK_PYTHON: /usr/bin/python3", "EMSDK_PYTHON: python3")):
            with self.subTest(bad=bad):
                self.assertEqual(len(PINS.workflow_problems("w", bad, DEVKIT)), 1)
        # A ref in the next step's with: block is not this checkout's.
        neighbour = ("        with:\n"
                     "          repository: malkuth-software/gui_forms\n"
                     "      - uses: actions/checkout@v4\n"
                     "        with:\n"
                     "          ref: ${{ steps.x.outputs.y }}\n")
        self.assertEqual(len(PINS.workflow_problems("w", neighbour, DEVKIT)), 1)

    def test_resolved_record(self):
        self.assertEqual(PINS.resolved_problems(record(), PIN), [])
        for changes in ({"revision": DEVKIT[:12]}, {"repository": "someone/gui_forms"}, {"version": "1.0.5"},
                        {"version": "2.0.0"}, {"version": "main"}, {"minimum_revision": DEVKIT}):
            with self.subTest(changes=changes):
                self.assertEqual(len(PINS.resolved_problems(record(**changes), PIN)), 1)


class Checkout(unittest.TestCase):
    def repository(self, path, files):
        path.mkdir()
        subprocess.run(["git", "init", "-q", str(path)], check=True)
        for name, text in files.items():
            (path / name).write_text(text)
        subprocess.run(["git", "-C", str(path), "add", "."], check=True)
        subprocess.run(["git", "-C", str(path), "-c", "user.name=t", "-c", "user.email=t@example.invalid",
                        "commit", "-q", "-m", "pin"], check=True)
        return subprocess.run(["git", "-C", str(path), "rev-parse", "HEAD"], capture_output=True, text=True,
                              check=True).stdout.strip()

    def test_the_source_checkout_and_its_harness_follow_the_resolution(self):
        with tempfile.TemporaryDirectory() as directory:
            workspace = Path(directory)
            harness = self.repository(workspace / "template_harness", {"README": "harness\n"})
            gui_forms = self.repository(workspace / "gui_forms",
                                        {"harness.lock": '[harness]\ncommit = "' + harness + '"\n'})
            self.assertEqual(PINS.checkout_problems(workspace / "gui_forms", gui_forms), [])
            self.assertEqual(len(PINS.checkout_problems(workspace / "gui_forms", OTHER)), 1)
            (workspace / "gui_forms/harness.lock").write_text('[harness]\ncommit = "' + OTHER + '"\n')
            subprocess.run(["git", "-C", str(workspace / "gui_forms"), "-c", "user.name=t", "-c",
                            "user.email=t@example.invalid", "commit", "-q", "-am", "move"], check=True)
            moved = subprocess.run(["git", "-C", str(workspace / "gui_forms"), "rev-parse", "HEAD"],
                                   capture_output=True, text=True, check=True).stdout.strip()
            problems = PINS.checkout_problems(workspace / "gui_forms", moved)
            self.assertEqual(len(problems), 1)
            self.assertIn("template_harness", problems[0])


if __name__ == "__main__":
    unittest.main()
