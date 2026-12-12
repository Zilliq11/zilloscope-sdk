---
name: zilloscope-review
description: Review the repository by domain, read-only — either in full (one review file per domain, `plans/REVIEW-<DOMAIN>.md`, and one overview, `plans/REVIEWS.md`, that also tracks the corrections; the previous reviews and their fix plan are archived first) or targeted (one or more domains redone on their own, or one theme across the domains, `plans/REVIEW-<THEME>.md`). Use it for "review the project by domain", "redo the reviews", "new code review of the repository", "a fresh review of every part", and for "review the add-on and the web", "redo the review of the tools", "a review of the refactorings", "a security review", "a review of the tests". Also holds the convention for marking findings corrected while fixing.
---

# Review the repository by domain

The user asked for a new review of the repository, one file per domain. Run the steps below **in this order**,
from the repository's root. Speak with the user in their language; write the review files and the overview in that
language too (the one `CLAUDE.local.md` names for replies; if it names none, ask, or use English). Code,
identifiers, paths and commands quoted in them stay exactly as written.

**The language of the questions.** Every question this skill asks the user (the confirmation "The review will
cover: … Start the review?", abandon or continue, full or targeted, form A or a cross-domain theme, and any other)
follows the user's language when `CLAUDE.local.md`, at the root of the repository where the skill runs, names one:
the question is then written in that language, its answers included. Otherwise it stays in English, as written in
this skill. The questions below are given in English; translate them by this rule.

**Full or targeted?** A request that names only some domains ("review the add-on and the web") or a theme ("the
refactorings", "security", "the tests") is a **targeted review**: go to the section "Targeted review" below, which
reuses the steps here within a narrower scope. When unsure, ask (one short question: full or targeted).

```
full review:
1 state of the previous overview ─► 2 domains ─► 3 confirmation ("Start the review?") ─► 4 archive
  ─► 5 reviews (one agent, in series) ─► 6 overview (second agent) ─► 7 report

targeted review (form A, domains; form B, a theme):
T1 scope, then the confirmation of step 3 ─► T2 previous version archived (form A)
  ─► T3 review (one reviewer, or groups in series) ─► T4 overview updated (main session, or a fresh agent)
  ─► T5 report; then, on request, the fix plan
```

Rules for the whole skill, and for every agent it starts (repeat them in each brief):
- **Read-only.** No change to the code or to any tracked file; no `git add`, `git mv`, commit, stash, checkout or
  reset. The only files written are the review files and the overview in `plans/`, and the moves of step 4 (T2
  for a targeted review).
- **No firmware compiled nor flashed**, no deployment (card, modules, add-on), no request to Home Assistant that
  changes anything, nothing that announces itself on the network (mDNS, SSDP) or listens on the LAN.
- **Never read** `.env`, `secrets.yaml` or `web/simulator/.state/`; never print a secret (token, password, key).
- Code, identifiers, comments and scratch scripts in **English**, as `CLAUDE.md` requires.
- Questions to the user go through `AskUserQuestion` (load it with `ToolSearch` if it is deferred), in the
  language of the questions (above).

## 1. State of the previous overview

`plans/` is out of git (`.gitignore` has `/plans/`): open the files by their path, a repository search skips them.

```bash
ls plans/REVIEWS.md plans/REVIEW-*.md plans/plan-review-fixes*.md plans/PLAN-REVIEW-FIXES*.md 2>/dev/null
grep -nE '^### [A-Z]+[0-9]+[a-z]?(, [A-Z]+[0-9]+[a-z]?)*\. ' plans/REVIEW-*.md
```

If none of these exist, say there is no previous review and go to step 2.

Otherwise read `plans/REVIEWS.md` (its reviews table, its progress table, its "Corrected: N out of M" line) and
count, for each review file (the domains' files, and the theme files written by a targeted review: they belong to the
series), from its finding headings (`### <PREFIX><n>. <title> …`, or a grouped heading
`### <PREFIX><n>, <PREFIX><m>. …` that counts once for each of its ids, its mark valid for all of them):
- **corrected**: the heading ends with ` — <word> (`<hash>`…)`, the word meaning *corrected* in the file's language;
- **partly**: same, the word meaning *partly*;
- **open**: no such suffix. `✓` alone only means *verified*, not corrected.
A review that keeps a tracking table of its own (an older form: Id, state) is counted from that table; a row
"partly, the rest set aside" (a decision of the user, written in the row) counts as closed, and is listed as such.

Check the marks while counting, and report what does not follow the convention below ("Keeping the overview up to
date while fixing") before going on:
- a heading with two marks (` — partly (…) — corrected`), or a mark without a commit hash: fix it to one mark, with
  every hash, in the review file (only the mark, nothing else), and say so;
- a heading with an id that is not a finding (a "verified without finding" item): not counted, and said;
- the overview's reviews table or its count line disagreeing with the headings: said, the headings win.

Report to the user: one line per review (file, findings, corrected, partly, open), then the progress table of the
overview as it stands. If any finding is open or partly corrected, ask (in the language of the questions):
**abandon** (stop here, change nothing) or **continue**. If everything is corrected, say so and continue.

Keep, for step 5's brief: the ids still open or partly corrected in the archive, sorted by domain of the new series
(a theme file's finding goes to the domain of the files it names), and those set aside by a decision of the user,
with the decision (the reviewer would otherwise read the marks again, and could take a decision for an
open finding).

## 2. Domains: proposed

- **Previous overview**: reuse its domains, their scopes and their finding prefixes, unless a prefix breaks the
  rule below (an older review gave one domain several one-letter prefixes, B, P, W, R, C, T, which start PR, WB,
  CT, TL): then propose one new prefix for that domain, and say why in the confirmation (step 3), where the user can
  change it.
- **No overview**: derive them from the repository. Read `CLAUDE.md`, `README.md` and the READMEs of the top
  folders, and `git ls-files | cut -d/ -f1 | sort | uniq -c`. One domain per part with its own language or runtime
  (here, for instance: core components, display projects, web, add-on, tools), plus one cross-cutting domain for
  the formats written in one language and read in another (contracts). Every tracked top folder is either in a
  domain or named as out of scope. Prefixes: two capital letters, distinct, not the start of another prefix.
- **Skills and templates in git** (`.claude/skills/<name>/`, `.claude/setup/` and its templates) are reviewed as
  code: name them in the scope of a domain (the tools, here), not as part of a top folder seen in passing. Their
  commands, paths and script names must match the repository as it is; the templates must hold no fact of one
  installation; this skill is reviewed too.
- Order them: the most useful first (what can break for the user today), cross-cutting contracts early.

Build a table (#, domain, folders and files covered, prefix, review file `plans/REVIEW-<DOMAIN>.md` with the domain
in capitals). It is not validated on its own: it goes into the confirmation of step 3, whose details can change it.

## 3. Confirmation before starting

**Before the first reviewer, and always** (full or targeted review, domains or a theme), ask one question with
`AskUserQuestion`, in the language of the questions (the rule at the top), its answers included; in English:
"The review will cover: <what it covers>. Start the review?" What it covers is said plainly, in this order:

1. **the form**: full, domains (form A) or a theme (form B);
2. **the domains and their scopes** (the table of step 2, or its rows for a targeted review), **or the theme and
   what it looks for** (the text of "Proposed themes", or the one the session wrote for a new theme), with its
   domains;
3. **the number of reviewers** (and their groups for a large targeted review), and the overview agent if there is
   one; the existing tests, throwaway trials outside the repository;
4. **the files that will be written**: the `plans/REVIEW-*.md` and `plans/REVIEWS.md`; for a targeted review, its
   files and the rows of `plans/REVIEWS.md` it changes (or a minimal overview);
5. **what will be archived or moved**, and where: full review, `plans/REVIEWS.md`, every `plans/REVIEW-*.md` (domains
   and themes) and the fix plan made from them if one exists (a `plans/plan-review-fixes*.md`, or an older `plans/PLAN-REVIEW-FIXES*.md`, or a plan the overview
   names as its order of corrections), to `plans/history/reviews-<date>/` (step 4); form A, the previous version of
   each redone domain, to `plans/history/reviews-<date of the series>/REVIEW-<DOMAIN>-v<N>.md`; form B, nothing.
   Nothing is deleted;
6. **the details the user already gave** (or "none").

Three answers:

- **Yes**: the review starts as it stands. This is the user's agreement for everything the question says.
- **No**: the review does not start; nothing is written nor moved.
- **Add details to the requested review**: the user specifies, in the free answer or in a following message (a
  domain or a prefix to change, a point to look at closely, a folder to leave out…). The details are added to the
  brief of the reviewer or reviewers, or change it, and the header of each review recalls them ("Details of your
  request: …", in the language of the review files); a change of domain, prefix or file is applied to the table. Then the question comes
  back, with what it covers updated, until a Yes or a No.

This confirmation is **the only question about what the review covers**: it validates the domains, announces the
archive and, for a theme, says what it looks for. Only the questions whose answer changes what the review covers
come before it, short. The order of the questions at the start:

- **full review**: abandon or continue, only if the previous series has findings open or partly corrected (step 1);
  then the confirmation;
- **targeted review**: full or targeted, only if the request does not say; for a theme named like a domain, form A
  for that domain or the theme across the other domains (T1); then the confirmation.

## 4. Archive

First check that `git check-ignore -q plans/REVIEWS.md` succeeds: if `plans/` is not ignored in this clone, stop
and ask the user before moving or writing anything there. Then:

```bash
date=<date of the reviews being archived: the overview's header, or the files' modification date>
dest=plans/history/reviews-$date        # then reviews-$date-2, -3 … if it exists
mkdir -p "$dest" && mv plans/REVIEWS.md plans/REVIEW-*.md <fix plan> "$dest"/
```

If `plans/history/reviews-$date/` already exists: when it holds only replaced versions of this same series
(`REVIEW-<DOMAIN>-v<N>.md`, left there by a targeted review), it is this series' folder and the files go into it;
when it holds a `REVIEWS.md` (another series of the same day), use `reviews-$date-2`, `-3` …. `plans/REVIEW-*.md`
also takes the theme files of targeted reviews: they belong to the series.

Plain `mv`, never `git mv` nor `git add`; nothing deleted.

## 5. Reviews: one background agent, in series

Note the state first: `git rev-parse --short HEAD` and `git status --short` (another session may be editing: the
reviews then describe the working tree, and say so).

Start **one** agent (`general-purpose`, in the background) with the reviewer brief of `briefs.md`, filled in. It
reviews the domains one after the other, in the order of step 2, and writes each `plans/REVIEW-<DOMAIN>.md` as
soon as that domain is done, in the format of `review-format.md`. One agent, not one per domain: the user's choice,
so that each review knows what the earlier ones already reported and refers to it instead of repeating it.

Wait for its notification; do not poll, do not review in parallel yourself. If it stops before the last domain
(context exhausted, error), keep the files written, tell the user, and start a new agent with the same brief for
the remaining domains only.

## 6. Overview: a second agent

When the reviews are written, start a **second, fresh agent** with the overview brief of `briefs.md`; it writes
`plans/REVIEWS.md` in the format of `overview-format.md`. A second agent rather than the reviewer, because:
- the reviewer's context is full after all the domains, and an overview written from memory drifts from the files;
- the overview must count and quote what the review files actually say: a fresh reader builds it from them, and
  catches what disagrees (a summary row without its section, an id twice, a count that does not add up), which it
  reports instead of fixing silently.

## 7. Report to the user

- The files written (`plans/REVIEW-*.md`, `plans/REVIEWS.md`) and the archive folder.
- Per review: findings, verified (`✓`), confirmed by a trial; the total.
- The high-priority findings (id and one line each), and the recommended order of correction lots.
- What the agents reported as inconsistent or not checkable (Windows, macOS, hardware, Home Assistant).
- If the local instructions keep an index of plans and studies (`CLAUDE.local.md`), update its review rows: the
  new files, the archive folder.

## Targeted review

A targeted review follows **the same rules** (the rules at the top), **the same brief** for the reviewer
(`briefs.md`, narrowed to its scope: "For a targeted review") and **the same format** of review file
(`review-format.md`) as the full review. It does not archive the series nor ask to abandon it: it adds to it. Two
forms:

- **Form A, one or more domains** ("review the add-on and the web"): it redoes the review files of these domains only.
  Their previous version, if there is one, goes to the series' archive folder; the reviews of the other domains do
  not move.
- **Form B, a theme** ("the refactorings", "security", "the tests"): it writes one file, `plans/REVIEW-<THEME>.md`,
  across every domain or only those it is given. It needs no existing series, and moves nothing. If a series exists,
  it does not repeat its findings: it quotes them by id. It goes to the archive with the series, at the next full
  review (step 4: `plans/REVIEW-*.md` takes it). For the refactorings, the format already requires what matters:
  each finding states its **gain**, its **risk** and its **guard**, and goes into **a lot of its own**, never with a
  fix (`review-format.md`, "A refactoring").

### T1. Scope, then the confirmation

Read the state as in step 1: the `ls`, then, if it exists, `plans/REVIEWS.md` (its domains, scopes and prefixes) and
the count of each review file. For each domain to redo (form A), keep from its previous version: its last id number,
its ids still open or partly corrected, its corrected ones, those set aside with the decision. With no series, the
domains and prefixes come from step 2, derived again.

**Name and prefix of a theme** (form B): `plans/REVIEW-<THEME>.md`, the theme in English capitals, as every file name
of the repository (`REVIEW-REFACTORING.md`, `REVIEW-TESTS.md`). If that name is a domain's file (`REVIEW-CONTRACTS.md`),
propose form A for that domain first; if the user does want the theme across the other domains, its file takes a
name that cannot be mistaken for it, `REVIEW-<THEME>-CROSS.md`. Its prefix: two capital letters, distinct, not the
start of another prefix of the series, and not an id already used in the repository nor in the live plans
(`plans/` is out of git, so search it on its own; the archive is left out, prefixes are reused from one series to
the next):

```bash
git grep -IwE '<XX>[0-9]+'
grep -rlwE '<XX>[0-9]+' plans --exclude-dir=history
```

**Proposed themes.** A proposal, not a closed list. The prefixes were checked free on 2026-12-04 with the commands
above (`RF` is taken by the fix plan's firmware appointments, `RF1`, `RF2`); check them again before starting.

| Theme | Prefix | File |
|---|---|---|
| Refactorings | `RE` | `plans/REVIEW-REFACTORING.md` |
| Security | `SC` | `plans/REVIEW-SECURITY.md` |
| Tests | `TE` | `plans/REVIEW-TESTS.md` |
| Documentation | `DO` | `plans/REVIEW-DOCUMENTATION.md` |
| Cost on the ESP32 | `CU` | `plans/REVIEW-COST.md` |
| Performance | `PF` | `plans/REVIEW-PERFORMANCE.md` |

What the reviewer looks for, for each (the text that goes into the question and into the brief):

- **Refactorings**: files too large (`git ls-files components addon web tools projects | xargs wc -l | sort -n |
  tail -20` to find them; first `components/`, `addon/`, `web/`), responsibilities mixed in one module, a missing
  abstraction (the same pattern copied in several modes, effects or projects) or one too many, dead code (exports or
  components nothing uses), home-made code a library would replace (and what it would cost: size, dependencies,
  licence, upkeep, footprint on the ESP32). Each finding states its gain, its risk and its guard, and goes into a lot
  of its own, never with a fix (`review-format.md`, "A refactoring"); no refactoring for taste.
- **Security**: what is exposed on the network (the web server and the page of the device, the simulator and its
  WebSocket, the add-on's relay, DLNA and its services: who can reach them, from where, with which origin, and what
  they let do), tokens and secrets (`.env`, `secrets.yaml`, the simulator's API key, the Home Assistant token used by
  the tools: where they live, who reads them, whether a log, an error or a file served could show them; never read
  them), closed lists and bounds (protocols accepted by ffmpeg, accepted origins, sizes and counts) and what gets
  around them. First `addon/`, `components/zilloscope_web/`, `web/simulator/`, `sim/`, `tools/`.
- **Tests**: what is not tested (a protocol, a mode, an effect, an add-on path, a tool command, a rule of `CLAUDE.md`
  no test checks), weak tests (that would pass on broken code), fragile timings (fixed waits, wall clocks), slow
  suites and what slows them (`python3 tools/run_tests.py`, `cargo test`, `npm run check`), the determinism witnesses
  (the same pixels on the device, the simulator and the mirrors). First `tests/`, then the code they should cover.
- **Documentation**: what no longer says what the code does: the READMEs, `CLAUDE.md`, the skills and their
  templates, the header comments of the modules, and the documentation repository `../zilloscope-docs` if it exists
  (read-only, both languages); a service, an entity, a YAML option, a command or a path that no longer exists, or
  that is missing. Start from the code (`components/`, `addon/`, `web/`, `tools/`, `projects/`) and look for what the
  documents say about it.
- **Cost on the ESP32**: memory (RAM and PSRAM, buffers per frame, allocations in the display loop, fragmentation),
  computing time (the render budget of one 33 ms step, the effects and modes that exceed it; `tools/effect_bench/`
  and the `new-effect` skill's budget), firmware size (what each component adds, what could be left out of a
  project that does not use it). First `components/`, `projects/*/`; measure with `esphome config` and the bench, never
  a compile or a flash without the user's request.
- **Performance**: the device (frame time, network handling while drawing), the simulator and the mirrors (frame
  time in WebAssembly and in the card, what is recomputed every frame instead of once), the add-on (CPU and memory
  per stream, per display), memory that grows without bound in a long-running process. First `components/`,
  `sim/`, `web/`, `addon/`; measure with a throwaway trial outside the repository when possible.

A theme outside this list is still possible: the session then writes itself what it looks for (a few precise lines,
with the folders to look at first), chooses its prefix and file by the same rules, and goes to the same confirmation.

**The question, before starting**: the confirmation of step 3, and only it. For a theme, "what it covers" holds
what the theme looks for (the text above) and its domains; for form A, the redone domains and the previous version of
each, moved in T2. The details it gathers go into the brief (`briefs.md`) and into the review's header.

### T2. Previous version (form A only)

```bash
date=<date of the series, YYYY-MM-DD: the header of plans/REVIEWS.md>
dest=plans/history/reviews-$date
mkdir -p "$dest" && mv plans/REVIEW-ADDON.md "$dest"/REVIEW-ADDON-v1.md   # -v2, -v3 … if one is already there
```

Check first that `plans/` is ignored, as in step 4. Plain `mv`, nothing deleted. The `-v<N>` suffix leaves room for the
file under its own name for the day the whole series joins this folder (step 4). A domain with no review yet, or no
series at all: nothing to move.

### T3. The review

**One reviewer if the scope fits in about 30 000 lines** (`git ls-files <folders> | xargs cat | wc -l`), started as in
step 5 with the brief changed as "For a targeted review" says. Beyond that, groups of domains reviewed in series, one
agent per group, one after the other (same wait, same restart if one stops): the full review keeps its single agent
(the user's choice), but a targeted review that large would exhaust it.

- Form A: each writes the files of its domains.
- Form B: one file for all. The first reviewer writes it for its domains; each following one reads it again, adds its
  rows to the summary, its sections and its lots, its ids after the last one, without changing what is there; the
  file stays whole between two reviewers, and its header says the groups and what each covered.

### T4. Overview updated

**Who updates it.** The main session itself, when the targeted review wrote **at most two files and about thirty
findings in all, with one reviewer**: it only has their summary tables and lots to read, and a few rows of
`plans/REVIEWS.md` to change; it counts from the headings (step 1), never from the reviewer's report. Beyond that
(three files or more, more than about thirty findings, several reviewers, or a minimal overview of three domains or
more), **a fresh agent** with the overview brief narrowed ("For a targeted review" in `briefs.md`): for the same
reason as step 6, the main session would have to read those files in full, and an overview written from memory
drifts from them.

**What changes**, for the rows of the targeted review only (`overview-format.md`, "A targeted review"):

- **Form A**: in the reviews table, the row of each redone domain ("redone on <date>: …" and its previous version);
  the synthesis (total, high-priority ids of these prefixes); in the recommended order, the lots not yet done that
  touch these domains, rewritten from the new "Proposed order" (old ids replaced by the new ones). **The progress
  table keeps its rows**: their ids are read in the previous version. The count line counts the files in `plans/`:
  the previous version's findings leave it, the new ones enter it.
- **Form B**: one "targeted" row added to the reviews table; its findings enter the synthesis, the counts and the
  "Corrected" line; its lots enter the recommended order, in their place.
- **No series yet**: form A, the files start a series, with a **minimal overview** (`plans/REVIEWS.md` in the format of
  `overview-format.md`, its reviews table limited to the domains reviewed, previous reviews "none", the progress table
  empty; the series takes its date). Form B, no overview: the theme file stands on its own (its summary, its lots); a
  series started later adds it to its table as a "targeted" row.

### T5. Report

As step 7, for what changed only: the files written and moved; findings, verified, confirmed by a trial; the
high-priority ones; the lots; for form A, what became of the previous version's ids. If `CLAUDE.local.md` keeps an
index of plans and studies, update its review rows (the theme file, the replaced versions in the archive folder).

### The fix plan

For a full or a targeted review: when the user says which lots to do, the fix plan is `plans/plan-review-fixes.md`,
written in the **common plan format** of the user's plans. When the machine has the `etude-plan` skill, load it:
`plans.py new plan review-fixes "<title>"` creates the file, and its `mark`, `log` and `set-section` keep it up to date;
otherwise write the same form by hand:
- a front matter: `kind: plan`, `status` (`planned`, `in-progress`, `done`), `created`, `updated`;
- the sections of that format, in the language of the plans (`CLAUDE.local.md`; in French: Objectif, Décisions,
  Règles, Étapes, Suivi, Reprise);
- one heading per step, `### ○ F1 — <title>`, its mark in front (○ to do, ● in progress, ✓ done, ✗ dropped), then
  what it does and a verifiable "done when" line: fixes as F steps, improvements as AM steps, the deliveries to the
  device or Home Assistant grouped in appointment steps (`RF1`, `RF2`);
- the tracking section: one short line per step (its result, the commit); the detail goes to `plans/journal.md`
  when the repository keeps one.

Give it a step in the umbrella plan `plans/PLAN.md` if the repository's plans have one, or its row in the index of
`CLAUDE.local.md` if it keeps one. If one already exists, the targeted review's steps are added to it, in a part of their own ("Targeted
review of <date>: <scope>"), their numbers continuing after the last F and AM; otherwise it is written. Form A: a step
not started yet that only quoted replaced ids is removed in favour of the new ones (tell the user); a step started or
done keeps its tracking line.

Marking a finding corrected does not change: "Keeping the overview up to date while fixing", below, applies to a
theme file and to a "targeted" row too.

## Keeping the overview up to date while fixing

The convention of this repository, for any session that fixes findings (one commit per lot or step). Step 1 reads
exactly these marks, so keep them exact. After each fix commit:

1. **The review**: append to the finding's heading ` — corrected (`<hash>`)`, or ` — partly (`<hash>`: what was
   done; what remains)`, the word in the review's language. A later commit for the rest rewrites the whole mark
   as ` — corrected (`<first hash>`, `<last hash>`: what each did)`: one mark per heading, never a second one
   appended after the first. A grouped heading (`### TL4, TL5. …`) whose findings are not corrected together
   is split first into one heading per finding, each with its own mark. A finding confirmed or refuted on the way
   says so before the mark (e.g.
   ` — confirmed by a trial, corrected (`<hash>`)`).
2. **The overview** (`plans/REVIEWS.md`):
   - add or update the lot's row of the progress table (lot, findings, commit and documentation commit, delivered
     to the device or Home Assistant, or when it will be);
   - update the count line: "Corrected: N findings out of M (and X, Y partly)";
   - update the state column of the reviews table: "corrected: …", "(… partly)".
3. **The fix plan**, if one was written from the reviews: the step's mark (✓ when done) and its line in the
   tracking section (commit, verification).

A finding is counted corrected only with its commit; a fix not yet delivered to a device or Home Assistant is
still corrected, and the progress table says when it will be delivered.
