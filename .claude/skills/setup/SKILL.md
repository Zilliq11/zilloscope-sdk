---
name: setup
description: Set up this repository for this user and this machine — survey the machine, ask what cannot be detected (displays, build tools, Home Assistant, how to deploy to it, the rules for visible changes and mDNS, the language), write .env, the managed block of CLAUDE.local.md and the skills this user can use, from the templates of .claude/setup/templates/. `/setup check` only surveys and says what would change.
disable-model-invocation: true
argument-hint: "[check]"
---

# Set up the repository for this machine

The user started `/setup` (or `/setup check`). Everything below runs from the repository's root. Speak with the
user in the language of their messages; the files written stay in English.

```
survey ─► questions ─► .env, answers ─► recap (dry run) ─► write ─► check
```

Rules, all along:
- **Nothing changes in Home Assistant**: the survey only reads (with the token, `/api/config`). No mDNS, no
  firmware, no simulator started.
- **Secrets never pass through the conversation**: the token (`ZS_HA_TOKEN`) and the Samba password
  (`ZS_HA_SMB_PASSWORD`) are pasted into `.env` by the user; `tools/setup/settings.py` only says "set" or "not set".
  Never read `.env` with a file tool or `cat`; never read `secrets.yaml`.
- **Nothing is overwritten silently**: `.env` keys with another value change only with `--replace`, once the user
  agreed; files the user edited are refused by `render.py` (`--force` only on their agreement).
- Python is started by the survey's `python` (`python3`, or `py` / `python` on Windows): written `python3` below.

## `/setup check`

```bash
python3 tools/setup/render.py --check --mcp <servers>
```

`<servers>`: the MCP servers of this session, the `<server>` part of your `mcp__<server>__…` tools, comma-separated
(none: leave `--mcp` out, `claude mcp list` is read). It surveys again in memory and shows what `/setup` would
change with the saved answers (a tool that appeared or went away, a template changed by a `git pull`, a file edited
by hand). Report it in short; it writes nothing. Without a profile, say that `/setup` has not run yet. Stop there.

## 1. Survey

```bash
python3 tools/setup/survey.py --mcp <servers> --save     # into .claude/setup/profile.json, answers kept
python3 tools/setup/profile.py show                      # the survey in short, and the answers already given
```

Show the user a short summary: one line per tool (✓ / ✗, and where: this machine or the image), Docker, Home
Assistant (reachable, its kind if the token told it, the copy methods possible here), the MCP servers. A missing
tool: its hint is in the survey (`tools/doctor.py` gives the same lines).

With a previous profile (`answers` not empty): ask only what is new or no longer holds (a project added, a tool
gone, Home Assistant moved), and show the rest in the recap, where the user can change it.

## 2. Questions

`AskUserQuestion`, four questions at most per call; a question the survey answers is not asked, it goes into the
recap. Put the recommended option first.

**Call 1**
1. **Displays**: which projects of `projects/` they use (multiple choice, from the survey's `projects`).
2. **Real devices**: which of those exist as hardware (multiple choice, "none: simulators only").
3. **Build tools**: this machine's, or the repository's Docker image. Recommend Docker when tools are missing and
   Docker runs; this machine's when everything is there. Docker means `ZS_TOOLCHAIN=docker` in `.env`, the image
   built once (`python3 tools/toolchain.py build-image`, several GB, long the first time) and, with Docker Desktop,
   no mDNS for the simulators. Not asked on Windows and macOS (`toolchain.docker_only` true): only the image is
   supported there; record Docker, and say that Docker Desktop is needed if the survey did not find it.
4. **Home Assistant**: none / HA OS or Supervised / Container or Core (skip it if the survey found the kind). Its
   address: the survey's `ha.host` as the proposal.

**Call 2, only with Home Assistant**
1. **Copying the files** (the card, the mirror modules, the add-on): only the methods possible here
   (`doctor.ha.copy_methods`) and with this Home Assistant, the simplest first. Say what each asks for:

   | Method | In Home Assistant | In `.env` |
   |---|---|---|
   | `unc` (Windows) | the add-on "Samba share", the share opened once in Windows' Explorer | `ZS_HA_SAMBA` |
   | `smb` | the add-on "Samba share", a user and a password; `smbprotocol` here | `ZS_HA_SAMBA`, `ZS_HA_SMB_USER`, `ZS_HA_SMB_PASSWORD` (**a password in `.env`**: only if they accept it) |
   | `ssh` | the add-on "Advanced SSH & Web Terminal", their public key in its options | `ZS_HA_SSH` (`user@host:port`) |
   | `mount` | nothing more, or the Samba add-on behind their mount | `ZS_HA_MOUNT` (the folder holding `config/` and `addons/`) |
   | `manual` | nothing | nothing: the skills build the files and say what to copy where |

   Say clearly that **no automatic method is required**: with `manual`, they deploy by hand following the
   documentation (Home Assistant: The card, `user/home-assistant/card`; The Cast add-on,
   `user/home-assistant/cast-addon`).
2. **Acting in Home Assistant** (the card's resource version, the add-on's update, options, log): a long-lived token
   (their profile in Home Assistant, Security, "Long-lived access tokens") in `.env` — **only if they accept a token
   in `.env`** —, or the MCP servers of this session if any (Home Assistant, a driven browser), or by hand. Without
   any, the skills give the steps and wait for the user.
3. **Changes visible in Home Assistant**: only when they ask for that change explicitly (`request`) / within the
   tasks they start, such as deploying the card (`tasks`).
4. **mDNS of the simulators**: never without asking (`ask`, recommended) / allowed (`allowed`). Say that mDNS makes
   Home Assistant discover each simulator as a new device. Not asked with the Docker image on Docker Desktop
   (`toolchain.docker.host_network` false): no mDNS is possible there; record `ask`.

**Call 3, if needed**: anything the user wants Claude to know about this installation (dashboards' paths, devices
already added to Home Assistant, a browser to start a certain way): free text, kept as `notes`. Optional.

The language of the exchanges: the one of the conversation; ask only if unclear.

## 3. Write `.env`, then survey again

```bash
python3 tools/setup/settings.py show                                   # the keys now: value and origin
python3 tools/setup/settings.py set ZS_HA_HOST=<host> ZS_HA_COPY=<method> ZS_TOOLCHAIN=<local|docker> ...
```

The keys follow the answers: `ZS_TOOLCHAIN`; with Home Assistant `ZS_HA_HOST`, `ZS_HA_COPY`, and the method's own
(`ZS_HA_SAMBA`, `ZS_HA_SMB_USER`, `ZS_HA_SSH`, `ZS_HA_MOUNT`); `ZS_LANG` (`fr` when the user's language is French, else
`en`: the language of the dashboards' labels); `ZS_PC_HOST` (this PC's address on the network, for
the cards' test bench: ask for it, or propose the one `ip addr` / `ipconfig` gives); with HA OS or Supervised,
`ZS_HA_ARCH` (the processor the add-on's programs are built for: the survey's `ha.arch`, else ask: `amd64` for a PC or
a virtual machine, `aarch64` for a Raspberry Pi 4 or 5 or a Home Assistant Green or Yellow; no 32-bit). A refusal ("`.env` has …"):
show the current value and the new one, and add `--replace` only if the user wants the change.

Secrets: `python3 tools/setup/settings.py set ZS_HA_TOKEN=` (or `ZS_HA_SMB_PASSWORD=`) adds the empty line; then
ask the user to paste the value after the `=` in `.env` themselves and to say when it is done;
`python3 tools/setup/settings.py show ZS_HA_TOKEN` checks it is set, without showing it.

**Python's packages** (`tools/requirements.txt`), in a virtual environment: the system's `pip install` is refused on
recent distributions and Homebrew (PEP 668).
- This machine's tools (`ZS_TOOLCHAIN=local`) and no `esphome` in the survey: propose
  ```bash
  python3 -m venv ~/.venvs/zilloscope && ~/.venvs/zilloscope/bin/pip install -r tools/requirements.txt
  python3 tools/setup/settings.py set ZS_PYTHON=~/.venvs/zilloscope/bin/python
  ```
  (on Windows, `py -m venv` and `Scripts\python.exe`). A venv found elsewhere than `~/esphome/venv` (the user names
  it, or `esphome` is found in another one): `ZS_PYTHON` to its Python, else the tools do not see it.
- The Docker image with the copy method `smb`: the copy scripts run on this machine, never in the image, so
  `smbprotocol` is needed here; propose a small venv (`pip install smbprotocol psutil`) and `ZS_PYTHON` to it.
- **emsdk** found elsewhere than `~/sdk/emsdk` and `~/emsdk` (the survey's `emsdk` path, or the user names it):
  `python3 tools/setup/settings.py set EMSDK_DIR=<its folder>`.

Run each command only on their agreement (the venv takes a few minutes: ESPHome is large).

Docker chosen and the image absent (`toolchain.image.present`): propose
`python3 tools/toolchain.py build-image`; start it (in the background, it takes long) only on their agreement.

Then survey again, so that the profile has what `.env` now says:

```bash
python3 tools/setup/survey.py --mcp <servers> --save
```

With a token, the survey now tells Home Assistant's kind; if it differs from the user's answer, say so and keep
Home Assistant's.

## 4. Record the answers

Write them with your file tool to `.claude/setup/answers.json` (out of git), then record them:

```json
{"language": "French", "projects": ["zillominee"], "devices": ["zillominee"],
 "ha": {"kind": "supervised", "changes": "tasks"}, "mdns": "ask", "notes": ["…"]}
```

```bash
python3 tools/setup/profile.py answers .claude/setup/answers.json
```

(A file, not the JSON as an argument: PowerShell 5 drops the double quotes of an argument.)

`ha.kind`: `supervised` (HA OS or Supervised), `core` (Container or Core) or `none`. The script checks the answers
(unknown project, a device not among the projects, Home Assistant's own kind) and sets the date.

## 5. Recap, then write

```bash
python3 tools/setup/render.py --dry-run
```

Show the user, in short: the skills produced, the skills left out and why (the `skipped` lines), the files created
or changed (`new`, `changed`, `removed`), the `.env` keys set, what stays by hand. Offer to show the full diff. They
validate, or go back to an answer (then step 3 or 4 again).

```bash
python3 tools/setup/render.py
```

`REFUSED`: a file `/setup` did not write (a skill of the same name, written by hand) or edited by hand since. Show
which; `--force` only if the user wants it replaced. The rest of `CLAUDE.local.md`, outside its managed block, is
never touched.

Optional, on agreement: allow the tools in `.claude/settings.local.json` (out of git), e.g.
`"permissions": {"allow": ["Bash(python3 tools/simulator.py:*)", "Bash(python3 tools/deploy_card.py:*)"]}`; read
the file first and keep what it has.

## 6. Check and report

```bash
python3 tools/setup/render.py --check --mcp <servers>     # nothing left to change: exit code 0
```

Then a first check of each skill produced, nothing visible in Home Assistant:
- `simulator`: `python3 tools/simulator.py list`;
- `card-deploy`: `python3 tools/deploy_card.py --dry-run` (builds, compares, copies nothing);
- `cast-addon`, with a token: `python3 tools/ha_api.py addon info` (reads only);
- `integration-deploy`: `python3 tools/deploy_integration.py --dry-run` (compares, copies nothing).

Report: the skills produced and how to use them (each is loaded by its description, or by its name), the ones left
out and what would bring them (a tool to install, Home Assistant), what stays by hand. New skills show in a new
Claude Code session if they do not appear in this one. `/setup` again after a `git pull` that changes a template,
or when the machine changes; `/setup check` when a skill fails on this machine.
