#!/usr/bin/env python3
"""The survey of /setup: what this machine has (tools/doctor.py --json), completed with what doctor does not look at:
the MCP servers of Claude Code, the kind of Home Assistant (with the token: a Supervisor or not), whether the token
and the PC's address are set (never their values), the command that starts Python here, the display projects of
the repository, a previous profile and CLAUDE.local.md. It changes nothing, in Home Assistant either.

    tools/setup/survey.py [--mcp NAME,NAME...] [--offline] [--save]

--mcp: the MCP servers of the session, as Claude sees them (the names of its mcp__<server>__ tools); without it,
`claude mcp list` (its connected servers), else unknown. --offline: Home Assistant is not reached. --save: writes
the survey into .claude/setup/profile.json, keeping its answers; otherwise prints it as JSON.

Shape (the doctor part is described in zstool.doctor):

    {"doctor": {...tools/doctor.py --json...},
     "python": "python3",                          the command the skills write before tools/<script>.py
     "mcp": {"servers": [names] | null, "home_assistant", "chrome", "firefox", "browser"},   true / false / null
     "ha": {"token": bool, "kind": "supervised" | "core" | null, "version", "arch"},   kind: core = Container or
                                                   Core; arch: the Supervisor's (amd64, aarch64), for ZS_HA_ARCH
     "env": {"pc_host": bool, "docs": bool},      pc_host: set in .env or the environment; docs: the folder is there
     "paths": {"root": the repository, "cache": the tools' logs, "tools_python": the tools' venv Python or null},
     "projects": [names of projects/<name>/ with a display YAML],
     "claude_local": bool, "profile": bool}
"""
import argparse
import json
import re
import shutil
import subprocess
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

import zstool  # noqa: E402
from zstool import ROOT, env  # noqa: E402
from zstool.locate import WINDOWS, cache_dir, esphome_python  # noqa: E402

PROFILE = ROOT / ".claude" / "setup" / "profile.json"
# MCP servers by what they drive; a server's name is the user's choice, so a keyword in it is all there is.
MCP_KINDS = {"home_assistant": ("home-assistant", "home_assistant", "homeassistant", "hass"),
             "chrome": ("chrome",), "firefox": ("firefox",)}


def python_command() -> str:
    """The command that starts Python 3 on this machine, as a person would type it."""
    if WINDOWS:
        return "py" if shutil.which("py") else "python"
    return "python3" if shutil.which("python3") else "python"


def mcp_servers(names: str | None) -> list | None:
    """The MCP servers: the ones given, else the connected ones of `claude mcp list`, else None (unknown)."""
    if names is not None:
        return sorted({name.strip() for name in names.split(",") if name.strip()})
    claude = shutil.which("claude")
    if claude is None:
        return None
    try:
        output = subprocess.run([claude, "mcp", "list"], capture_output=True, text=True, encoding="utf-8",
                                errors="replace", timeout=90).stdout
    except (OSError, subprocess.TimeoutExpired):
        return None
    return sorted({match.group(1) for match in re.finditer(r"^(.+?): .* - \S+ Connected\s*$", output, re.M)})


def mcp(names: str | None) -> dict:
    servers = mcp_servers(names)
    found = {}
    for kind, words in MCP_KINDS.items():
        found[kind] = None if servers is None else any(word in server.lower() for server in servers
                                                       for word in words)
    found["browser"] = None if servers is None else bool(found["chrome"] or found["firefox"])
    return {"servers": servers, **found}


def home_assistant(offline: bool, reachable: bool | None) -> dict:
    """The token's presence and, with it, the kind of Home Assistant: its /api/config lists the integration hassio
    only with a Supervisor (HA OS or Supervised), whose /info gives the processor. Read only."""
    token = bool(env.get("ZS_HA_TOKEN"))
    kind = version = arch = None
    if token and not offline and reachable:
        from zstool import ha_api
        try:
            config = json.loads(ha_api.rest("/api/config", timeout=10))
            kind = "supervised" if "hassio" in config.get("components", []) else "core"
            version = config.get("version")
        except (SystemExit, OSError, ValueError) as error:
            print(f"Home Assistant's /api/config did not answer ({error}): its kind stays unknown", file=sys.stderr)
        if kind == "supervised":
            arch = ha_api.supervisor_arch()
    return {"token": token, "kind": kind, "version": version, "arch": arch}


def projects() -> list:
    return sorted(path.parent.parent.parent.name
                  for path in ROOT.glob("projects/*/esphome/devices/*.simulator.json")
                  if path.name == f"{path.parent.parent.parent.name}.simulator.json")


def survey(names: str | None = None, offline: bool = False) -> dict:
    from zstool.doctor import report
    doctor = report(offline=offline)
    python = esphome_python()
    docs = env.get("ZS_DOCS")
    return {
        "doctor": doctor,
        "python": python_command(),
        "mcp": mcp(names),
        "ha": home_assistant(offline, doctor["ha"]["reachable"]),
        "env": {"pc_host": env.origin("ZS_PC_HOST") in ("environment", ".env"),  # .env.example's is an example
                "docs": bool(docs) and (ROOT / docs).expanduser().is_dir()},
        "paths": {"root": str(ROOT), "cache": str(cache_dir()), "tools_python": str(python) if python else None},
        "projects": projects(),
        "claude_local": (ROOT / "CLAUDE.local.md").is_file(),
        "profile": PROFILE.is_file(),
    }


def save(data: dict, path: Path = PROFILE) -> None:
    profile = json.loads(path.read_text(encoding="utf-8")) if path.is_file() else {"version": 1}
    profile["survey"] = data
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text(json.dumps(profile, indent=2, ensure_ascii=False) + "\n", encoding="utf-8")


def main() -> None:
    zstool.start(sys.argv, host=True)
    parser = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    parser.add_argument("--mcp", help="the session's MCP servers, comma-separated")
    parser.add_argument("--offline", action="store_true", help="do not reach Home Assistant")
    parser.add_argument("--save", action="store_true", help=f"write it into {PROFILE.relative_to(ROOT).as_posix()}")
    args = parser.parse_args()
    data = survey(args.mcp, args.offline)
    if args.save:
        save(data)
        print(f"survey saved in {PROFILE.relative_to(ROOT).as_posix()}")
    else:
        print(json.dumps(data, indent=2, ensure_ascii=False))


if __name__ == "__main__":
    main()
