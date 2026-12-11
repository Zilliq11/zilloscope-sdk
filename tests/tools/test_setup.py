"""Unit tests of /setup's scripts (tools/setup): the template engine, the profile's context, the skills each kind of
installation gets, every template rendered for every combination, the refusal to overwrite.

    python3 -m unittest discover -s tests/tools
"""
import copy
import itertools
import os
import sys
import unittest
from pathlib import Path

from helpers import temporary_folder

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "tools" / "setup"))

import profile as setup_profile  # noqa: E402
import render  # noqa: E402
import settings  # noqa: E402
from render import TemplateError, evaluate  # noqa: E402
from zstool import env  # noqa: E402

TOOLS = ("node", "npm", "cmake", "ninja", "git", "cargo", "ffmpeg", "ssh", "pixel-cast", "esphome", "emsdk",
         "rust_musl", "docker", "smbprotocol")


def profile(*, os="linux", wsl=False, mode="local", desktop=False, missing=(), kind="supervised", copy_="smb",
            token=True, servers=("home-assistant", "chrome-devtools"), mdns="ask",
            changes="tasks") -> dict:
    """A profile as /setup would write it, for an imaginary machine."""
    return {"version": 1, "survey": {
        "doctor": {
            "platform": {"os": os, "wsl": wsl, "arch": "x86_64", "python": "3.12.3"},
            "tools": {name: {"found": name not in missing, "where": "image" if mode == "docker" else "local"}
                      for name in TOOLS},
            "toolchain": {"mode": mode, "docker": {"found": True, "running": True, "version": "28.4.0",
                                                   "desktop": desktop, "host_network": not desktop},
                          "image": {"expected": "zilloscope-toolchain:x", "present": True}},
            "ha": {"host": "ha.example", "port": 8123, "reachable": True, "copy_methods": [copy_], "copy": copy_},
            "env": {"file": True, "from_example": [], "unset": []}},
        "python": "py" if os == "windows" else "python3",
        "mcp": {"servers": list(servers), "home_assistant": "home-assistant" in servers,
                "chrome": "chrome-devtools" in servers, "firefox": False, "browser": "chrome-devtools" in servers},
        "ha": {"token": token, "kind": None, "version": None},
        "env": {"pc_host": True, "docs": True},
        "paths": {"root": "/home/me/zilloscope-sdk", "cache": "/home/me/.cache/zilloscope",
                  "tools_python": "/home/me/venv/bin/python"},
        "projects": ["zillominee"], "claude_local": False, "profile": False},
        "answers": {"date": "2026-11-29", "language": "English", "projects": ["zillominee"], "devices": [],
                    "ha": {"kind": kind, "changes": changes}, "mdns": mdns, "notes": ["a note"]}}


class Engine(unittest.TestCase):
    context = {"a": True, "b": False, "copy": "smb", "name": "Zillo", "none": None}

    def test_values(self):
        self.assertEqual(render.render("hello {{name}} / {{ name }}", self.context), "hello Zillo / Zillo")

    def test_blocks_alone_on_their_line_take_it(self):
        text = "1\n<!-- if a -->\nyes\n<!-- else -->\nno\n<!-- end -->\n2\n"
        self.assertEqual(render.render(text, self.context), "1\nyes\n2\n")

    def test_inline_blocks_and_nesting(self):
        text = 'x<!-- if b --> b<!-- elif copy == "smb" --> smb<!-- if a -->+a<!-- end --><!-- else --> c<!-- end -->y'
        self.assertEqual(render.render(text, self.context), "x smb+ay")

    def test_conditions(self):
        self.assertTrue(evaluate('a and copy == "smb"', self.context))
        self.assertTrue(evaluate('b or not b', self.context))
        self.assertFalse(evaluate('copy != "smb" or b and a', self.context))
        self.assertTrue(evaluate("not b and a", self.context))

    def test_unknown_keys_and_missing_values_are_errors(self):
        for text in ("{{nope}}", "<!-- if nope -->x<!-- end -->", "{{none}}", "<!-- if a -->x",
                     "x<!-- end -->", "<!-- if a -->1<!-- else -->2<!-- else -->3<!-- end -->"):
            with self.subTest(text=text), self.assertRaises(TemplateError):
                render.render(text, self.context)

    def test_values_only_where_their_block_is_kept(self):
        self.assertEqual(render.render("<!-- if b -->{{none}}<!-- end -->ok", self.context), "ok")

    def test_home_assistant_templates_pass_through(self):
        text = "`{{ states.update | list }}` {{ state_attr('x','y') }}"
        self.assertEqual(render.render(text, self.context), text)


class Skills(unittest.TestCase):
    def produced(self, **options):
        files, excluded = render.outputs(profile(**options))
        return {path.split("/")[2] for path in files if path.startswith(".claude/skills/")}, excluded

    def test_this_kind_of_pc_gets_the_five(self):
        produced, excluded = self.produced()
        self.assertEqual(produced, {"simulator", "new-display", "card-deploy", "cast-addon", "integration-deploy"})
        self.assertEqual(excluded, {})

    def test_without_home_assistant(self):
        produced, excluded = self.produced(kind="none")
        self.assertEqual(produced, {"simulator", "new-display"})
        self.assertIn("no Home Assistant", excluded["card-deploy"])
        self.assertIn("no Home Assistant", excluded["integration-deploy"])

    def test_home_assistant_container_has_no_add_on(self):
        produced, excluded = self.produced(kind="core", copy_="mount")
        self.assertIn("card-deploy", produced)
        self.assertIn("no add-ons", excluded["cast-addon"][0])

    def test_without_build_tools(self):
        produced, excluded = self.produced(missing=("node", "npm", "emsdk", "esphome", "cargo", "rust_musl"))
        self.assertEqual(produced, {"new-display", "integration-deploy"})  # a copy of Python files, nothing to build
        self.assertEqual(len(excluded["cast-addon"]), 2)

    def test_manual_without_token_nor_browser(self):
        files, _ = render.outputs(profile(copy_="manual", token=False, servers=()))
        card = files[".claude/skills/card-deploy/SKILL.md"][1]
        self.assertIn("the user, who copies them", card)
        self.assertIn("Without a token or a driven browser, the user does it", card)
        self.assertNotIn("ha_api.py", card)
        integration = files[".claude/skills/integration-deploy/SKILL.md"][1]
        self.assertIn("the user, who copies the folder", integration)
        self.assertNotIn("ha_api.py", integration)
        self.assertNotIn("{{", integration)
        self.assertIn("by hand", files["CLAUDE.local.md"][1])

    def test_docker_desktop(self):
        files, _ = render.outputs(profile(mode="docker", desktop=True))
        simulator = files[".claude/skills/simulator/SKILL.md"][1]
        self.assertIn("zs-sim-<project>", simulator)
        self.assertIn("No mDNS with the Docker image here", simulator)

    def combinations(self):
        """The profiles worth rendering: the choices that nest together are crossed, the others are not, and
        impossible ones are left out (unc outside Windows, Docker Desktop without Docker, a copy method without
        Home Assistant)."""
        servers = ((), ("home-assistant",), ("firefox-devtools",), ("home-assistant", "chrome-devtools"))
        # This machine: system, build tools, mDNS; with and without Home Assistant.
        for os_, (mode, desktop), mdns, kind in itertools.product(
                ("linux", "windows"), (("local", False), ("docker", False), ("docker", True)),
                ("ask", "allowed"), ("supervised", "none")):
            yield dict(os=os_, mode=mode, desktop=desktop, mdns=mdns, kind=kind)
        # Home Assistant: its kind, the copy method, the token, the MCP servers.
        for os_, copies in (("linux", ("smb", "ssh", "mount", "manual")), ("windows", ("unc",))):
            for kind, copy_, token, servers_ in itertools.product(("supervised", "core"), copies, (False, True),
                                                                  servers):
                yield dict(os=os_, kind=kind, copy_=copy_, token=token, servers=servers_)

    def test_every_combination_renders(self):
        """No combination leaves a value without its guard, or a block open."""
        count = 0
        for options in self.combinations():
            count += 1
            with self.subTest(**options):
                files, _ = render.outputs(profile(**options))
                for path, (_, text) in files.items():
                    self.assertNotRegex(text, r"<!-- (if|elif|else|end)\b", path)
                    self.assertNotIn("{{python}}", text)
        self.assertEqual(count, 104)


class Writing(unittest.TestCase):
    def setUp(self):
        self.folder = Path(temporary_folder())
        self.profile = profile()

    def plan(self, force=False):
        return render.plan(self.profile, self.folder, force)

    def write(self):
        writes, removals, refused, records, _ = self.plan()
        self.assertEqual(refused, [])
        for path, (_, new) in writes.items():
            (self.folder / path).parent.mkdir(parents=True, exist_ok=True)
            (self.folder / path).write_text(new, encoding="utf-8")
        for path in removals:
            (self.folder / path).unlink()
        self.profile["outputs"] = records

    def test_same_profile_same_files(self):
        self.write()
        writes, removals, refused, _, _ = self.plan()
        self.assertEqual((writes, removals, refused), ({}, [], []))

    def test_refuses_a_file_it_did_not_write(self):
        skill = self.folder / ".claude/skills/simulator/SKILL.md"
        skill.parent.mkdir(parents=True)
        skill.write_text("mine")
        refused = self.plan()[2]
        self.assertEqual(refused, [".claude/skills/simulator/SKILL.md: not written by /setup"])
        self.assertEqual(self.plan(force=True)[2], [])

    def test_refuses_a_file_edited_by_hand(self):
        self.write()
        skill = self.folder / ".claude/skills/simulator/SKILL.md"
        skill.write_text(skill.read_text() + "edited\n")
        self.assertIn("edited by hand", self.plan()[2][0])

    def test_keeps_the_rest_of_claude_local(self):
        (self.folder / "CLAUDE.local.md").write_text("# My notes\n\nkeep this\n")
        self.write()
        text = (self.folder / "CLAUDE.local.md").read_text()
        self.assertTrue(text.startswith(render.BEGIN))
        self.assertTrue(text.endswith("# My notes\n\nkeep this\n"))
        self.profile["answers"]["language"] = "French"
        self.write()
        text = (self.folder / "CLAUDE.local.md").read_text()
        self.assertIn("Reply in French", text)
        self.assertEqual(text.count(render.BEGIN), 1)
        self.assertTrue(text.endswith("keep this\n"))

    def test_removes_a_skill_no_longer_produced(self):
        self.write()
        self.profile["answers"]["ha"]["kind"] = "none"
        writes, removals, refused, _, excluded = self.plan()
        self.assertEqual(sorted(removals),
                         [".claude/skills/card-deploy/SKILL.md", ".claude/skills/cast-addon/SKILL.md",
                          ".claude/skills/integration-deploy/SKILL.md"])
        self.assertEqual(refused, [])

    def test_ha_kind_must_match_home_assistant(self):
        changed = copy.deepcopy(self.profile)
        changed["survey"]["ha"]["kind"] = "core"
        with self.assertRaises(SystemExit):
            render.context(changed)

    def test_a_block_without_its_end_is_refused_plainly(self):
        (self.folder / "CLAUDE.local.md").write_text(f"{render.BEGIN}\nhalf a block\n")
        with self.assertRaises(SystemExit) as raised:
            self.plan()
        self.assertIn("without", str(raised.exception))

    def test_an_interrupted_run_can_be_resumed(self):
        # The files written, the profile not (a run stopped before its end): the next run does not refuse them
        writes, _, _, _, _ = self.plan()
        for path, (_, new) in writes.items():
            (self.folder / path).parent.mkdir(parents=True, exist_ok=True)
            (self.folder / path).write_text(new, encoding="utf-8")
        self.assertEqual(self.plan()[2], [])

    def test_replace_text_leaves_no_temporary_file(self):
        target = self.folder / "out.md"
        render.replace_text(target, "one\n")
        render.replace_text(target, "two\n")
        self.assertEqual((target.read_text(), sorted(p.name for p in self.folder.iterdir())), ("two\n", ["out.md"]))


class Settings(unittest.TestCase):
    def setUp(self):
        self.root = Path(temporary_folder())
        (self.root / ".env.example").write_text(
            "# Home Assistant's host\n# second line\nZS_HA_HOST=homeassistant.local\nZS_HA_COPY=auto\nZS_HA_TOKEN=\n")

    def env(self):
        return (self.root / ".env").read_text()

    def test_a_value_on_two_lines_is_refused(self):
        with self.assertRaises(SystemExit):
            settings.update([("ZS_HA_HOST", "ha.lan\nZS_TOOLCHAIN=docker")], root=self.root)
        self.assertFalse((self.root / ".env").exists())

    def test_creates_env_with_the_comments(self):
        report = settings.update([("ZS_HA_HOST", "ha.lan")], root=self.root)
        self.assertEqual(report, ["ZS_HA_HOST           added = ha.lan"])
        self.assertIn("# Home Assistant's host\n# second line\nZS_HA_HOST=ha.lan\n", self.env())

    @unittest.skipIf(os.name == "nt", "Windows: the rights of the user's folder")
    def test_env_created_for_this_account_only(self):
        settings.update([("ZS_HA_TOKEN", "")], root=self.root)
        self.assertEqual((self.root / ".env").stat().st_mode & 0o777, 0o600)
        self.assertFalse(env.exposed(self.root))  # no secret set yet
        (self.root / ".env").write_text("ZS_HA_TOKEN=pasted\n")
        self.assertFalse(env.exposed(self.root))
        (self.root / ".env").chmod(0o644)
        self.assertTrue(env.exposed(self.root))  # doctor.py warns

    def test_refuses_another_value_without_replace(self):
        (self.root / ".env").write_text("# mine\nZS_HA_HOST=old\nOTHER=1\n")
        with self.assertRaises(SystemExit):
            settings.update([("ZS_HA_HOST", "new"), ("ZS_HA_COPY", "smb")], root=self.root)
        self.assertEqual(self.env(), "# mine\nZS_HA_HOST=old\nOTHER=1\n")  # nothing written
        settings.update([("ZS_HA_HOST", "new")], replace=True, root=self.root)
        self.assertEqual(self.env(), "# mine\nZS_HA_HOST=new\nOTHER=1\n")

    def test_never_writes_a_secret(self):
        with self.assertRaises(SystemExit):
            settings.update([("ZS_HA_TOKEN", "abc")], root=self.root)
        settings.update([("ZS_HA_TOKEN", "")], root=self.root)
        self.assertIn("ZS_HA_TOKEN=\n", self.env())
        (self.root / ".env").write_text("ZS_HA_TOKEN=secret-value\n")
        lines = settings.show(["ZS_HA_TOKEN", "ZS_HA_HOST"], root=self.root)
        self.assertNotIn("secret-value", "".join(lines))
        self.assertIn("set (.env)", lines[0])


class Answers(unittest.TestCase):
    def test_checks_and_dates(self):
        base = profile()
        merged = setup_profile.merge(base, {"projects": ["zillominee"], "language": "French"}, today="2026-12-01")
        self.assertEqual(merged["answers"]["date"], "2026-12-01")
        self.assertEqual(merged["answers"]["ha"]["kind"], "supervised")  # kept from before
        for wrong in ({"projects": ["nope"]}, {"devices": ["megazillo"]}, {"mdns": "always"}, {"colour": 1},
                      {"ha": {"kind": "attic"}}):
            with self.subTest(wrong=wrong), self.assertRaises(SystemExit):
                setup_profile.merge(base, wrong, today="2026-12-01")

if __name__ == "__main__":
    unittest.main()
