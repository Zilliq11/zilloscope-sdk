# Zilloscope Cast add-on: the relay and the cast service, static binaries built on the PC (tools/build_addon.py), with
# ffmpeg from Alpine. run.sh starts as root, for what needs it only (the options, which the Supervisor writes readable
# by root alone; the casts' CIDs; the gallery's owner), then runs the relay and the cast under users of their own
# (su-exec), ffmpeg and ffprobe under the cast's. apparmor.txt confines the whole, ffmpeg and ffprobe further.
# Alpine 3.22 pinned by its digest (the index of every architecture): the same base on every installation. Its ffmpeg
# is the branch's at the build (Alpine keeps one version per branch): run.sh writes it in the log.
FROM alpine:3.22@sha256:49340b346798875b5592e5d420241f2f9cfba5f47e62ebb1446a1b34734e898f
RUN apk add --no-cache ffmpeg su-exec \
 && addgroup -S -g 7101 zs-relay && adduser -S -D -H -u 7101 -G zs-relay -s /sbin/nologin zs-relay \
 && addgroup -S -g 7102 zs-cast && adduser -S -D -H -u 7102 -G zs-cast -s /sbin/nologin zs-cast
# The programs of this Home Assistant's architecture (the Supervisor gives BUILD_ARCH: amd64, aarch64), built on the
# PC for it (tools/build_addon.py, ZS_HA_ARCH) in bin/<arch>/.
ARG BUILD_ARCH
COPY bin/ /tmp/zs-bin/
# Executable whatever the copy kept: a copy by ssh (cat > file) or by hand gives 0644.
RUN if [ ! -f "/tmp/zs-bin/${BUILD_ARCH}/zilloscope-relay" ] || [ ! -f "/tmp/zs-bin/${BUILD_ARCH}/zilloscope-cast" ]; then \
      echo "no programs for ${BUILD_ARCH:-this architecture} in bin/: build them with ZS_HA_ARCH=${BUILD_ARCH}" \
           "(tools/build_addon.py), then deploy again"; exit 1; fi \
 && install -m 0755 "/tmp/zs-bin/${BUILD_ARCH}/zilloscope-relay" "/tmp/zs-bin/${BUILD_ARCH}/zilloscope-cast" \
      /usr/local/bin/ \
 && rm -rf /tmp/zs-bin
COPY run.sh /run.sh
EXPOSE 5568/udp 8771/tcp 8772/tcp 1900/udp
ENTRYPOINT ["/bin/sh", "/run.sh"]
