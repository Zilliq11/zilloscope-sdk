#!/usr/bin/env python3
"""The repository's Docker image of the build tools (ZS_TOOLCHAIN=docker; see zstool.toolchain).

    tools/toolchain.py build-image [--label KEY=VALUE...]   builds the image of the expected tag (long the first time)
    tools/toolchain.py tag [--published|--named]   the expected tag; --published: its copy on ghcr.io; --named:
                                       the names people read there, <version>-<arch> and latest-<arch>
    tools/toolchain.py run <command>   runs a command with the build tools: in the image in docker mode, here in
                                       local mode, the tools' venv first on PATH (esphome compile <yaml>,
                                       npm run dev, npx tsc, npm run illustrate -- megazillo...); ESPHome
                                       builds in build/esphome/
    tools/toolchain.py shell           a shell in the image
    tools/toolchain.py version         the image's version (and the newest published), its tools and their versions,
                                       as tools/doctor.py sees them
    tools/toolchain.py prune [--volumes]   removes the image's older tags; --volumes also its caches and
                                           web/node_modules (they come back on the next use)

The tag is a digest of docker/toolchain/Dockerfile, tools/toolchain.versions, tools/requirements.lock,
integrations/zilloscope-flights/requirements_test.lock and addon/rust-toolchain.toml (zstool.toolchain.IMAGE_FILES),
then the architecture: zilloscope-toolchain:<digest>-amd64. GitHub Actions publishes it on ghcr.io under the same tag
(.github/workflows/toolchain-image.yml), and under the names people read: its version (IMAGE_VERSION of
tools/toolchain.versions), 1.0-amd64, and latest-amd64 for the newest; the tools download it from there when it is
missing here."""
import os
import subprocess
import sys
from pathlib import Path

import zstool
from zstool import ROOT, toolchain
from zstool.locate import esphome_python

USAGE = __doc__.split("\n\n")[1]


def build_image(argv) -> None:
    labels = []
    while argv[:1] == ["--label"] and len(argv) >= 2 and "=" in argv[1]:  # GitHub Actions: the image's source
        labels += ["--label", argv[1]]
        argv = argv[2:]
    if argv:
        raise SystemExit(USAGE)
    dockerfile = toolchain.dockerfile()
    if not dockerfile.is_file():
        raise SystemExit(f"no {dockerfile.relative_to(ROOT).as_posix()}: the image cannot be built yet")
    tag = toolchain.image()
    arguments = [item for key, value in sorted(toolchain.versions().items())
                 for item in ("--build-arg", f"{key}={value}")]
    command = [toolchain.docker(), "build", "-f", str(dockerfile), "-t", tag, "--label", f"zilloscope.toolchain={tag}",
               *labels, *arguments, str(ROOT)]
    if subprocess.run(command).returncode != 0:
        raise SystemExit("FAILED: docker build")
    print(f"image {tag}")


def run(argv) -> None:
    if argv[:1] == ["--"]:
        argv = argv[1:]
    if not argv:
        raise SystemExit(USAGE)
    if toolchain.elsewhere():
        sys.exit(subprocess.run(toolchain.command(argv, Path.cwd())).returncode)
    toolchain.prepare()  # in the image: web/node_modules first, when package-lock.json changed
    python = esphome_python()  # the tools' venv first: esphome, as the image or this machine has it
    if python:
        os.environ["PATH"] = str(python.parent) + os.pathsep + os.environ.get("PATH", "")
    if Path(argv[0]).name.startswith("esphome"):
        # ESPHome's builds in build/esphome/ rather than in a .esphome/ next to each YAML; started again from scratch
        # when other tools built them (the local ones, or another image), as build/native.
        os.environ["ESPHOME_DATA_DIR"] = str(toolchain.build_dir(ROOT / "build" / "esphome"))
    if toolchain.inside():  # the command takes this process's place: docker stop's signal reaches it
        try:
            os.execvp(argv[0], argv)
        except FileNotFoundError:
            raise SystemExit(f"{argv[0]}: not found")
    try:
        sys.exit(subprocess.run(argv).returncode)
    except FileNotFoundError:
        raise SystemExit(f"{argv[0]}: not found")


def in_image(command, tty=None) -> int:
    tag = toolchain.require_image()
    return subprocess.run(toolchain.docker_args(Path.cwd(), tty=tty) + [tag, *command]).returncode


def version() -> None:
    tag = toolchain.require_image()
    wanted, newest = toolchain.image_version(), toolchain.latest_version()
    state = ("" if newest is None else "; the newest published" if newest == wanted
             else f"; the newest published is {newest}: git pull, or this branch is older")
    print(f"image {tag}, version {wanted}{state}")
    from zstool.doctor import tool_line

    for name, tool in toolchain.image_tools().items():
        print("  " + tool_line(name, tool, where=False))


def prune(argv) -> None:
    if argv not in ([], ["--volumes"]):
        raise SystemExit(USAGE)
    docker, keep = toolchain.docker(), toolchain.image()
    tags = subprocess.run([docker, "image", "ls", toolchain.NAME, "--format", "{{.Repository}}:{{.Tag}}"],
                          capture_output=True, text=True).stdout.split()
    old = [tag for tag in tags if tag != keep]
    if old:
        subprocess.run([docker, "image", "rm", *old], check=False)
    print(f"removed {len(old)} older image(s); kept {keep if keep in tags else 'none'}")
    if argv:
        volumes = [toolchain.HOME_VOLUME, toolchain.node_volume()]
        subprocess.run([docker, "volume", "rm", "-f", *volumes], check=False, capture_output=True)
        print(f"removed the volumes {' '.join(volumes)}")


def main(argv) -> None:
    zstool.start(sys.argv, host=True)
    command, rest = (argv[0], argv[1:]) if argv else ("", [])
    if command == "build-image":
        build_image(rest)
    elif command == "tag" and rest in ([], ["--published"], ["--named"]):
        tag = toolchain.image()
        print({(): tag, ("--published",): toolchain.published(tag),
               ("--named",): " ".join(toolchain.named())}[tuple(rest)])
    elif command == "run":
        run(rest)
    elif command == "shell" and not rest:
        sys.exit(in_image(["bash"], tty=True))
    elif command == "version" and not rest:
        version()
    elif command == "prune":
        prune(rest)
    else:
        raise SystemExit(USAGE)


if __name__ == "__main__":
    main(sys.argv[1:])
