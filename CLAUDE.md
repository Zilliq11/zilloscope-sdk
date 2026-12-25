# Zilloscope SDK: instructions for Claude

One repository for the Zillo displays: the **core** at the root (everything but the drawing tied to a resolution),
the display **projects** in `projects/<name>/` (screens, animations, YAML, hardware, documents). Plans and studies:
out of git, see `CLAUDE.local.md`. Addresses of the installation (HA, PC): `.env`, keys in `.env.example`. A project
can have its own `CLAUDE.md` (Megazillo has one).

## Names

- **Zilloscope**: the generic name, that of the family of displays and of the shared core (prefix `zilloscope` in
  the code, card `zilloscope-card`). It is not a display.
- **Zillominee**: the 35 × 25 version (WS2815 at 12 V, with the WS2812's protocol; ESP32), a display project (`projects/zillominee/`).
- **Megazillo**: the 192 × 64 version (HUB75, ESP32-S3), another project.
- **Home Assistant integrations** of the project are named `zilloscope-<name>` (domain `zilloscope_<name>`), the
  first one `zilloscope-flights` (the aircraft around the home, read by the `flights` mode); every later one takes
  the same prefix (decision of 2026-12-11). They live in this repository, like the add-on, and are deployed by a
  skill of the project (`integration-deploy`, `tools/deploy_integration.py`).

## Language

- Code, identifiers, comments, file and folder names, scripts, YAML, commit messages, the `CLAUDE.md` files and
  the READMEs: **English**.
- The `setup` skill (`.claude/skills/setup/`) and the skill templates (`.claude/setup/templates/`) too, for any
  user.
- Replies: in the user's language, which `/setup` writes into `CLAUDE.local.md`.

## First time

- **No `CLAUDE.local.md` at the root: `/setup` has not been run on this machine.** Say so at the start of the
  session, in the user's language, and suggest running `/setup` before any other work. If the user declines, carry on
  and do not ask again in the session. Not in a git worktree (its `.git` is a file): `CLAUDE.local.md` is out of git,
  look for it in the main checkout.
- `/setup`: a survey of the machine, a few questions, then `.env`, a managed block in `CLAUDE.local.md` and the skills
  usable here, produced from `.claude/setup/templates/` (out of git). `/setup check` when a skill fails on the
  machine; `/setup` again after a `git pull` that changes a template.

## Working on a fork

- **Update `main` from the original repository before any change.** When `origin` is a fork (a remote `upstream` points
  to the original), before the first modification of the session: `git fetch upstream`, then bring `main` up to date by
  fast-forward only (`git switch main && git merge --ff-only upstream/main`). A new working branch starts from it; an
  existing one is never rebased nor force-pushed without asking (a pull request may be open on it). The same for
  `zilloscope-docs` before changing it.
- With uncommitted changes (work in progress): leave `main` and the files as they are, say so, and ask whether to carry
  on without the update.
- If the fast-forward is refused (`main` has commits of its own): stop and say so; never reset nor force `main`.

## Rules of the core

- Prefix of the core: `zilloscope` (`namespace zilloscope`, YAML block `zilloscope:`, components `zilloscope_*`).
- Shared code in C++17 **without platform dependency** (neither ESPHome, nor ESP-IDF, nor Emscripten); the ESPHome
  binding is in the `*_esphome.*` files, left out of the WebAssembly build.
- **Flat** ESPHome components: ESPHome only compiles the files at the root of a component.
- **No lambdas** in the YAML: the simulator and the mirror could not run them.
- **Determinism**: display steps of 33 ms, numbered from the epoch; randomness only through the `Rng` given to each
  scene; the device, the simulator and the card's mirror draw the same pixels at the same step.
- Nothing specific to a resolution in the core: screens and animations drawn for one size go in their project. The
  core provides no screen: each project implements them all, or its configuration is refused (decision of
  2026-11-27).
- **Extensions, the one way** (`components/zilloscope/extension.h`, `registry.register_extension`): whatever a
  component brings besides types (Home Assistant entities and services, settings, declared settings kept by the
  display, rules of the step, a setup assistant, a tab of the display's page) is declared by an extension, once, in
  Python; the core makes it on the device and in the simulator. **Never** an entity, a service nor a tab written by
  hand, in a binding or in the simulator. The capabilities are extensions bound to hardware (`capability.declare`, a
  binding in the hardware YAML). Effects, views and modes use them (`extensions=`), never declare one. The core is
  one too (`core`: its entities, services and Home tab), and `paint` (`components/zilloscope_paint`, compiled by its
  block `zilloscope_paint:`) is the complete example. Map and rule: `ARCHITECTURE.md`; docs:
  `dev/custom/component-extension`.
- **Guarantees** (`SPECS.md`): what must stay true between the device, the simulator, the mirrors, the page, the card
  and the add-on (determinism, fingerprint, the contracts' shared sources and vectors, the reference lists of Home
  Assistant), and the check of each. A deliberate change of a contract updates its check in the same commit.
- Never compile nor flash a firmware without an explicit request. Firmware: `tools/toolchain.py run esphome config`
  or `compile <yaml>`.
- Skills produced by `/setup` (`simulator`, `card-deploy`, `cast-addon`, `integration-deploy`, `new-display`,
  depending on the machine):
  load them before the task they cover. Change them in their template, not in `.claude/skills/`.
- `zilloscope-review` (`.claude/skills/zilloscope-review/`, in git, not produced by `/setup`): a read-only review
  of the repository by domain, one file per domain and an overview in `plans/`, the previous ones archived. Its
  section "Keeping the overview up to date while fixing" says how to mark a finding corrected.
- `new-effect` (`.claude/skills/new-effect/`, in git, not produced by `/setup`): load it before writing, porting,
  mocking up or speeding up an effect: mock-ups first, the drawing kits, the rules, the ESP32's render budget.
- `new-icon` (`.claude/skills/new-icon/`, in git, not produced by `/setup`): load it before drawing, changing or
  checking an icon of the tiles mode: one style for every icon, the shared kit `tools/icons/kit.py`, a module per
  icon, the GIFs in `projects/<name>/assets/icons/`, checked by `tests/icons/`.
- `components/zilloscope_fx/PERFORMANCE.md`: the core's sheet on fast effects (what costs on the ESP32, the ways to
  make it cheaper, the sine table, the measurement). Read it before designing, writing or porting any effect, of
  any project, and add to it what a new optimisation teaches.

## Documentation

- The documentation site (user guide and developer guide, in English and in French) is in a **separate public
  repository**, `zilloscope-docs`, placed next to this one: `../zilloscope-docs`, or the path of the `ZS_DOCS` key
  of `.env`. How to use it is in its `README.md`, and its table of contents in `.vitepress/toc.ts`.
- **Keep it up to date.** A change made here that touches what the documentation describes updates, in the same
  work, the pages concerned in `zilloscope-docs`, in both languages. This covers:
  - the services, the entities, the YAML options;
  - the behaviour of the modes, the effects, the notifications and the stream;
  - the card, the add-on;
  - the tools and their commands;
  - the display projects.
- In `zilloscope-docs`, `npm test` checks that both languages move together. A page not written yet is updated
  through its description in `toc.ts`.
- If Megazillo's pixels change, draw the illustrations again too: `npm run illustrate -- megazillo` in `web/`.
