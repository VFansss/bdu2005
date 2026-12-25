"""Tests for build.py: commands, menu, workflows, server ranges, release helpers."""

import contextlib
import io
import re
import shlex
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path
from unittest import mock

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT))

import build  # noqa: E402


class BuildCliTests(unittest.TestCase):
    def test_dev_servers_open_to_others_only_when_asked(self) -> None:
        parser = build.build_parser()
        self.assertFalse(parser.parse_args(["run", "dev"]).lan)
        self.assertTrue(parser.parse_args(["run", "dev-lan"]).lan)

    def test_tailscale_names(self) -> None:
        answer = mock.Mock(stdout='{"Self": {"DNSName": "pc.example.ts.net.", "TailscaleIPs": ["100.64.0.1", "fd7a::1"]}}')
        with mock.patch.object(build.shutil, "which", return_value="tailscale"), mock.patch.object(build.subprocess, "run", return_value=answer):
            self.assertEqual(build.tailscale_names(), ["pc.example.ts.net", "100.64.0.1"])
        with mock.patch.object(build.shutil, "which", return_value=None):
            self.assertEqual(build.tailscale_names(), [])

    def test_chains_use_existing_commands(self) -> None:
        parser = build.build_parser()
        for category, commands in build.all_commands().items():
            for command in commands:
                self.assertNotEqual(bool(command.func), bool(command.chain), command.name)
                for step in command.chain:
                    parser.parse_args(step.split())

    def test_menu_shows_only_this_system(self) -> None:
        for category, commands in build.menu_sections().items():
            self.assertLess(len(commands), 10, f"{category}: two-digit numbers end at 9")
            self.assertTrue(all(build.works_here(c) for c in commands), category)
        self.assertEqual(list(build.COMMANDS)[-1], "chain", "chains are the last numbered section")
        self.assertFalse(any(command.internal for _, command in build.menu_entries().values()))
        self.assertEqual(build.menu_entries()["11"][1].name, build.SYSTEM)

    def test_menu_shows_every_command(self) -> None:
        with contextlib.redirect_stdout(io.StringIO()) as out:
            build.print_menu()
        for category, commands in build.all_commands().items():
            for command in filter(build.in_menu, commands):
                self.assertRegex(out.getvalue(), rf"build\.py {category} {command.name}\n")

    def test_steps_are_described_from_the_chain(self) -> None:
        self.assertEqual(build.describe(["build web", "run web"]), "BUILD > RUN")
        self.assertEqual(build.describe(["check legal", "check cpp"]), "CHECK legal + cpp")
        self.assertEqual(build.describe(["chain check-all", "build web", "build android"]),
                         "CHECK all > BUILD web + android")

    def test_a_command_for_another_system_is_refused(self) -> None:
        other = next(s for s in build.SYSTEMS if s != build.SYSTEM)
        with contextlib.redirect_stderr(io.StringIO()) as err:
            self.assertEqual(build.main(["build", other]), 1)
        self.assertIn("works only on", err.getvalue())

    def test_build_groups_keep_private_and_public_apart(self) -> None:
        builds = [build.Command("web", "", print), build.Command("web-private", "", print, private=True)]
        made = build.group_commands({"release": ["web"], "private": ["web-private"], "testing": []}, builds)
        self.assertEqual({c.name: c.chain for c in made}, {
            "for-release": ("chain check-all", "build web"), "for-private": ("build web-private",)})
        for wrong in ({"release": ["web-private"]}, {"testing": ["web-private"]}, {"private": ["web"]},
                      {"testing": ["typo"]}):
            with self.subTest(wrong), self.assertRaises(build.ToolError):
                build.group_commands(wrong, builds)

    def test_gradle_can_run_after_a_checkout(self) -> None:
        """Windows does not mind, but on Linux a file without this mark is refused."""
        try:
            listed = subprocess.run(["git", "ls-files", "-s", "android/gradlew"], cwd=build.ROOT, capture_output=True, text=True, check=True).stdout
        except (OSError, subprocess.CalledProcessError):
            self.skipTest("not a git checkout")
        self.assertTrue(listed.startswith("100755"), listed)

    def test_local_file_changes_only_testing(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            path = Path(tmp) / "build-for.local.json"
            self.assertEqual(build.read_groups(path, ["testing"]), {})
            for text in ('{"release": ["web"]}', "[]", '{"testing": "web"}', "{"):
                path.write_text(text, encoding="utf-8")
                with self.subTest(text), self.assertRaises(build.ToolError):
                    build.read_groups(path, ["testing"])

    def test_chain_reports_what_this_system_cannot_build(self) -> None:
        other = build.Command("other", "", print, systems=("elsewhere",))
        here = build.Command("here", "", print)
        out = io.StringIO()
        with contextlib.redirect_stdout(out), mock.patch.object(build, "main", return_value=0) as steps, \
                mock.patch.object(build, "find_command", side_effect=lambda s: other if "other" in s else here):
            self.assertEqual(build.run_chain(["build other", "build here"]), 0)
            self.assertIn("SKIPPED build other", out.getvalue())
            with self.assertRaises(build.ToolError):
                build.run_chain(["check here", "build other"])  # the check alone would look like a success
        self.assertEqual(steps.call_count, 1)

    def test_menu_dispatches_and_quits(self) -> None:
        answers = iter(["nope", "1", "19", "11", "q"])
        calls: list[list[str]] = []
        with contextlib.redirect_stdout(io.StringIO()):
            build.run_menu(lambda _: next(answers), lambda argv: calls.append(argv) or 0)
        self.assertEqual(calls, [["build", build.SYSTEM]])

    def test_chain_stops_at_the_first_failure(self) -> None:
        with contextlib.redirect_stdout(io.StringIO()), contextlib.redirect_stderr(io.StringIO()), \
                mock.patch.object(build, "main", side_effect=[0, 3]) as steps:
            self.assertEqual(build.run_chain(["check legal", "check python", "check cpp"]), 3)
        self.assertEqual(steps.call_count, 2)

    def test_a_category_alone_is_not_a_success(self) -> None:
        with contextlib.redirect_stdout(io.StringIO()):
            self.assertEqual(build.main(["check"]), 2)

    def test_workflows_use_existing_commands(self) -> None:
        parser = build.build_parser()
        for path in sorted((ROOT / ".github").rglob("*.yml")):
            for line in path.read_text(encoding="utf-8").splitlines():
                match = re.search(r"python3? build\.py ([^|&;>#)]+)", line)
                if match and not line.lstrip().startswith("#"):
                    with self.subTest(file=path.name, line=line.strip()):
                        try:
                            parser.parse_args(shlex.split(match[1]))
                        except SystemExit:
                            self.fail("build.py does not accept this command")

    def test_the_release_workflow_makes_the_release_builds(self) -> None:
        text = (ROOT / ".github" / "workflows" / "release.yml").read_text(encoding="utf-8")
        wanted = build.read_groups(ROOT / "config" / "build-for.json", ["testing", "release"])["release"]
        self.assertEqual(sorted(re.findall(r"build\.py build (\S+)", text)), sorted(wanted))

    def test_each_build_has_its_own_folder(self) -> None:
        self.assertEqual(build.output_dir(build.Command("web", "", print)), ROOT / "dist" / "web")
        self.assertEqual(build.output_dir(build.Command("web-private", "", print, private=True)),
                         ROOT / "private" / "web-private")

    def test_only_the_last_build_stays(self) -> None:
        with tempfile.TemporaryDirectory() as tmp, mock.patch.object(build, "DIST_DIR", Path(tmp)):
            for command in ("web", "windows"):
                (Path(tmp) / command).mkdir()
                (Path(tmp) / command / "old.zip").write_bytes(b"old")
            self.assertEqual(list(build.new_output(build.Command("web", "", print)).iterdir()), [])
            self.assertTrue((Path(tmp) / "windows" / "old.zip").is_file(), "other builds are not touched")

    def test_package_names(self) -> None:
        name = f"{build.NAME}-{build.project_version()}-windows-x64"
        self.assertEqual(build.package_name("windows", "x64"), name)
        self.assertEqual(build.package_name("windows", "x64", "debug"), f"{name}-debug")

    def test_bump(self) -> None:
        self.assertEqual(build.bumped("1.2.3", "patch"), "1.2.4")
        self.assertEqual(build.bumped("1.2.3", "minor"), "1.3.0")
        with self.assertRaises(build.ToolError):
            build.bumped("1.2.3-rc.1", "patch")

    def test_ranges(self) -> None:
        cases = {"bytes=0-9": (0, 9), "bytes=90-": (90, 99), "bytes=-10": (90, 99), "bytes=5-500": (5, 99),
                 "bytes=100-": None, "bytes=-0": None, "bytes=-": None, "junk": None}
        for header, expected in cases.items():
            self.assertEqual(build.parse_range(header, 100), expected, header)

    def test_version_gate(self) -> None:
        self.assertEqual(build.main(["project", "check-version", f"v{build.project_version()}"]), 0)
        self.assertEqual(build.main(["project", "check-version", "v999.0.0"]), 1)

    def test_stable_release_skips_prerelease_tags(self) -> None:
        tags = ["v1.0.0", "v1.0.0-rc.1", "v0.9.0"]
        self.assertEqual(build.previous_tag("v1.0.0", tags), "v0.9.0")
        self.assertEqual(build.previous_tag("v1.0.0-rc.1", tags[1:]), "v0.9.0")

    def test_notes_group_commits_and_skip_prs(self) -> None:
        notes = build.render_notes([("a1", "feat(web): portal"), ("b2", "fix: crash (#4)"), ("c3", "tidy"),
                                    ("d4", "Merge pull request #7 from me/x"), ("e5", "Merge branch 'fix/y'")])
        self.assertIn("#### Features\n- **web:** portal (`a1`)", notes)
        self.assertIn("#### Other\n- tidy (`c3`)", notes)
        self.assertIn("- Merge branch 'fix/y' (`e5`)", notes)
        self.assertNotIn("b2", notes)
        self.assertNotIn("d4", notes)

    def test_android_refuses_unknown_processors(self) -> None:
        with contextlib.redirect_stderr(io.StringIO()) as err, mock.patch.object(build, "run") as run:
            self.assertEqual(build.main(["build", "android", "--abis", "arm64-v8a,mips"]), 1)
        self.assertIn("--abis accepts", err.getvalue())
        run.assert_not_called()

    def test_android_signing_file(self) -> None:
        with tempfile.TemporaryDirectory() as folder:
            file = Path(folder) / "signing.properties"
            with mock.patch.object(build, "SIGNING_FILE", file), mock.patch.dict("os.environ", clear=True):
                self.assertEqual(build.signing_values(), {}, "no key: an unsigned package")
                file.write_text("bomb2k5.android.keystore.path=my.jks\nbomb2k5.android.keystore.password=a=b\n", encoding="utf-8")
                with self.assertRaisesRegex(build.ToolError, "key.alias"):
                    build.signing_values()
                with file.open("a", encoding="utf-8") as f:
                    f.write("bomb2k5.android.key.alias=me\nbomb2k5.android.key.password=c\n")
                with self.assertRaisesRegex(build.ToolError, "not found"):
                    build.signing_values()
                (Path(folder) / "my.jks").touch()
                values = build.signing_values()
        self.assertEqual(values["BOMB2K5_ANDROID_KEYSTORE_PASSWORD"], "a=b")
        self.assertEqual(Path(values["BOMB2K5_ANDROID_KEYSTORE_PATH"]).name, "my.jks")

    def test_android_backs_up_the_saves_but_not_the_disc(self) -> None:
        for name, times in (("backup_rules", 1), ("data_extraction_rules", 2)):
            text = (ROOT / f"android/app/src/main/res/xml/{name}.xml").read_text(encoding="utf-8")
            for folder in ("disc/", "disc_new/", "ms0_debug/"):
                self.assertEqual(text.count(f'path="{folder}"'), times, f"{name}: {folder}")
            self.assertNotIn('path="ms0/"', text)

    def test_building_guide_covers_every_command(self) -> None:
        guide = (ROOT / "BUILDING.md").read_text(encoding="utf-8")
        for category, commands in build.all_commands().items():
            for command in commands:
                if command.systems and build.SYSTEM not in command.systems:
                    continue
                name = command.name.replace(build.SYSTEM, "windows")  # the guide shows one system as the example
                self.assertRegex(guide, rf"build\.py {category} {name}[ `]", "document it in BUILDING.md")
        self.assertIn("(BUILDING.md)", (ROOT / "README.md").read_text(encoding="utf-8"))


if __name__ == "__main__":
    unittest.main()
