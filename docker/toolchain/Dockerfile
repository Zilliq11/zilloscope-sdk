# The build tools of the zilloscope repository, for ZS_TOOLCHAIN=docker (see tools/zstool/toolchain.py): ESPHome and
# the tools' Python packages, emsdk, Node.js, CMake and Ninja, Rust with the musl target, ffmpeg, and the Python 3.14
# venv of the Home Assistant integrations' tests.
#
#     tools/toolchain.py build-image
#
# The versions come from tools/toolchain.versions (build arguments: the base image by its digest, rustup's installer
# by its checksum, emsdk by its tag, the integrations' tests' Python by its checksum), tools/requirements.lock (the
# tools' venv, every package with its hashes), integrations/zilloscope-flights/requirements_test.lock (the venv of the
# integrations' tests, the same) and addon/rust-toolchain.toml (Rust); the tag is a digest of these files and of this
# one (zstool.toolchain.IMAGE_FILES). Debian's packages follow the base image's release (no versions: its point
# releases only fix). The repository is not in the image: the relay mounts it, runs as this machine's user, and keeps the caches (npm, cargo, ESP-IDF) and
# web/node_modules in volumes.

ARG DEBIAN=trixie
ARG DEBIAN_DIGEST
FROM debian:${DEBIAN}-slim@${DEBIAN_DIGEST}

ARG EMSDK
ARG HA_PYTHON
ARG HA_PYTHON_BUILD
ARG HA_PYTHON_SHA256_AMD64
ARG HA_PYTHON_SHA256_ARM64
ARG NODE
ARG RUSTUP
ARG RUSTUP_SHA256_AMD64
ARG RUSTUP_SHA256_ARM64
# Given by Docker (BuildKit): the architecture the image is built for, amd64 or arm64. Each download below takes the
# file of this architecture, checked against its own checksum.
ARG TARGETARCH

SHELL ["/bin/bash", "-o", "pipefail", "-c"]

# Debian's tools: compilers, CMake, Ninja, Python, ffmpeg (GIF and video streams), git (ESPHome, emsdk).
RUN apt-get update \
 && apt-get install -y --no-install-recommends \
      bash bzip2 ca-certificates cmake curl ffmpeg file g++ gcc git libc6-dev make ninja-build procps \
      python3 python3-venv xz-utils \
 && rm -rf /var/lib/apt/lists/* \
 && git config --system --add safe.directory '*'

# Node.js, the exact version of toolchain.versions, checked against nodejs.org's checksums.
RUN test -n "$NODE" \
 && case "$TARGETARCH" in amd64) node=x64;; arm64) node=arm64;; *) echo "unsupported: $TARGETARCH"; exit 1;; esac \
 && cd /tmp \
 && curl -fsSLO "https://nodejs.org/dist/v${NODE}/node-v${NODE}-linux-${node}.tar.xz" \
 && curl -fsSL "https://nodejs.org/dist/v${NODE}/SHASUMS256.txt" | grep " node-v${NODE}-linux-${node}.tar.xz\$" \
      | sha256sum -c - \
 && mkdir /opt/node \
 && tar -xJf "node-v${NODE}-linux-${node}.tar.xz" -C /opt/node --strip-components=1 \
 && rm "node-v${NODE}-linux-${node}.tar.xz"
ENV PATH=/opt/node/bin:$PATH

# Rust as addon/rust-toolchain.toml gives it (version, clippy, rustfmt, the musl target), also the default toolchain;
# the add-on's two musl targets on top (amd64 and aarch64 Home Assistants, tools/build_addon.py), which a machine with
# the local tools only installs when it deploys to one (decision D-A1 of the arm64 plan).
# The toolchains stay in /opt/rustup; the registry and the build caches go to CARGO_HOME in the home volume, at run
# time.
ENV RUSTUP_HOME=/opt/rustup
COPY addon/rust-toolchain.toml /opt/zs-rust/rust-toolchain.toml
RUN case "$TARGETARCH" in \
      amd64) triple=x86_64-unknown-linux-gnu; sum=$RUSTUP_SHA256_AMD64;; \
      arm64) triple=aarch64-unknown-linux-gnu; sum=$RUSTUP_SHA256_ARM64;; \
      *) echo "unsupported: $TARGETARCH"; exit 1;; esac \
 && test -n "$RUSTUP" && test -n "$sum" \
 && curl -fsSL -o /tmp/rustup-init "https://static.rust-lang.org/rustup/archive/${RUSTUP}/${triple}/rustup-init" \
 && echo "${sum}  /tmp/rustup-init" | sha256sum -c - \
 && chmod +x /tmp/rustup-init \
 && CARGO_HOME=/opt/cargo /tmp/rustup-init -y --no-modify-path --profile minimal --default-toolchain none \
 && rm /tmp/rustup-init \
 && cd /opt/zs-rust \
 && CARGO_HOME=/opt/cargo /opt/cargo/bin/rustup toolchain install \
 && version=$(sed -n 's/^channel = "\(.*\)"$/\1/p' rust-toolchain.toml) \
 && CARGO_HOME=/opt/cargo /opt/cargo/bin/rustup default "$version" \
 && CARGO_HOME=/opt/cargo /opt/cargo/bin/rustup target add --toolchain "$version" \
      x86_64-unknown-linux-musl aarch64-unknown-linux-musl \
 && chmod -R a+rX /opt/rustup /opt/cargo
ENV PATH=/opt/cargo/bin:$PATH CARGO_HOME=/home/zs/.cargo

# emsdk, and the system libraries the simulators link with, built once here: a container is thrown away after
# each command, so a library built at run time would be built again every time. The flags are the repository's
# (CMakeLists.txt: Release, -fno-exceptions -fno-rtti, the sim and web link lines).
RUN test -n "$EMSDK" \
 && git clone --quiet --depth 1 --branch "$EMSDK" https://github.com/emscripten-core/emsdk.git /opt/emsdk \
 && cd /opt/emsdk \
 && ./emsdk install "$EMSDK" \
 && ./emsdk activate "$EMSDK" \
 && rm -rf /opt/emsdk/downloads /opt/emsdk/.git \
 && source /opt/emsdk/emsdk_env.sh >/dev/null 2>&1 \
 && cd /tmp \
 && printf '%s\n' '#include <cmath>' '#include <cstdio>' '#include <cstring>' '#include <string>' \
      '#include <vector>' '#include <algorithm>' \
      'std::vector<std::string> names;' \
      'extern "C" int run(int n) { names.emplace_back(std::to_string(n)); std::sort(names.begin(), names.end());' \
      '  char text[32]; std::snprintf(text, sizeof text, "%f", std::sin(n * 0.5));' \
      '  return (int) (std::strlen(text) + names.size()); }' \
      'int main() { return run(1); }' > warm.cpp \
 && common='-O3 -DNDEBUG -std=c++17 -fno-exceptions -fno-rtti -ffp-contract=off -sMODULARIZE=1 -sEXPORT_ES6=1 \
      -sFILESYSTEM=0 -sALLOW_MEMORY_GROWTH=0 -sINITIAL_MEMORY=8388608 -sSTACK_SIZE=65536' \
 && em++ $common warm.cpp -o warm_sim.mjs -sENVIRONMENT=node -sSTACK_OVERFLOW_CHECK=1 \
      "-sEXPORTED_FUNCTIONS=['_malloc','_free']" "-sEXPORTED_RUNTIME_METHODS=['ccall','UTF8ToString','HEAPU8']" \
 && em++ $common warm.cpp -o warm_web.mjs -sENVIRONMENT=web -sSINGLE_FILE=1 \
      "-sEXPORTED_FUNCTIONS=['_malloc','_free']" "-sEXPORTED_RUNTIME_METHODS=['ccall','HEAPU8']" \
 && rm -f warm* \
 && chmod -R a+rwX /opt/emsdk/upstream/emscripten/cache

# The tools' venv: tools/requirements.txt as tools/requirements.lock resolves it, every package checked by its hash.
COPY tools/requirements.lock /opt/zs-requirements.lock
RUN python3 -m venv /opt/zs-venv \
 && /opt/zs-venv/bin/pip install --no-cache-dir --quiet --require-hashes -r /opt/zs-requirements.lock

# The Home Assistant integrations' tests (tools/run_tests.py): Home Assistant needs Python 3.14.2 or later, which
# Debian trixie does not have. python-build-standalone's CPython of toolchain.versions, checked against its checksum,
# in /opt/python; the venv is requirements_test.txt as requirements_test.lock resolves it, every package checked by
# its hash.
COPY integrations/zilloscope-flights/requirements_test.lock /opt/zs-ha-test-requirements.lock
RUN case "$TARGETARCH" in \
      amd64) machine=x86_64; sum=$HA_PYTHON_SHA256_AMD64;; \
      arm64) machine=aarch64; sum=$HA_PYTHON_SHA256_ARM64;; \
      *) echo "unsupported: $TARGETARCH"; exit 1;; esac \
 && test -n "$HA_PYTHON" && test -n "$HA_PYTHON_BUILD" && test -n "$sum" \
 && archive="cpython-${HA_PYTHON}+${HA_PYTHON_BUILD}-${machine}-unknown-linux-gnu-install_only_stripped.tar.gz" \
 && curl -fsSL -o "/tmp/${archive}" \
      "https://github.com/astral-sh/python-build-standalone/releases/download/${HA_PYTHON_BUILD}/${archive//+/%2B}" \
 && echo "${sum}  /tmp/${archive}" | sha256sum -c - \
 && mkdir /opt/python \
 && tar -xzf "/tmp/${archive}" -C /opt/python --strip-components=1 \
 && rm "/tmp/${archive}" \
 && test "$(/opt/python/bin/python3 -c 'import platform; print(platform.python_version())')" = "$HA_PYTHON" \
 && /opt/python/bin/python3 -m venv /opt/zs-ha-test-venv \
 && /opt/zs-ha-test-venv/bin/pip install --no-cache-dir --quiet --require-hashes -r /opt/zs-ha-test-requirements.lock

# Open to whatever user the relay runs as: the home volume takes these rights when it is created.
RUN mkdir -p -m 1777 /home/zs

ENV HOME=/home/zs \
    ZS_IN_TOOLCHAIN=1 \
    ZS_PYTHON=/opt/zs-venv/bin/python \
    ZS_HA_TEST_PYTHON=/opt/zs-ha-test-venv/bin/python \
    EMSDK_DIR=/opt/emsdk \
    PYTHONUTF8=1
WORKDIR /home/zs
CMD ["bash"]

# The version people see (tools/toolchain.versions), last: raising it rebuilds nothing else.
ARG IMAGE_VERSION
LABEL org.opencontainers.image.title="zilloscope-toolchain" \
      org.opencontainers.image.version="${IMAGE_VERSION}"
