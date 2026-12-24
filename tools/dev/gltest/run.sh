#!/usr/bin/env bash
# run.sh -- draw GLTest's scenes with OpenGLDrv and with OpenGL4Drv (OpenGL 4.1, OpenGL ES 3.0; every
# pass's own program and the general one; the DXT textures transcoded to ASTC and to ETC2) and compare them.
#
#   tools/dev/gltest/run.sh <build dir> <out dir>     (a build configured with -DUE_BUILD_GLTEST=ON)
#
# The devices run one after the other: the scenes are read from the window, and a window that another covers does not
# own its pixels. Needs a display (or xvfb-run) and python3 with numpy. The images go to <out dir>/{old,gl4,es3,gl4general,es3general,es3astc,es3etc2}, the logs beside them.
set -u
HERE="$(cd "$(dirname "$0")" && pwd)"
BIN="$(cd "${1:?usage: run.sh <build dir> <out dir>}" && pwd)/Source/GLTest/GLTest.bin"
mkdir -p "${2:?usage: run.sh <build dir> <out dir>}"
OUT="$(cd "$2" && pwd)"
for device in old gl4 es3 gl4general es3general es3astc es3etc2; do
    # A System folder for each: the engine writes its inis and its log there.
    mkdir -p "$OUT/$device" "$OUT/$device-run/System"
    rm -f "$OUT/$device"/*.ppm
    cp "$HERE"/../../../Engine/Config/{Default,DefUser}.ini "$OUT/$device-run/System/"
    (cd "$OUT/$device-run/System" && exec "$BIN" $device "$OUT/$device" > "$OUT/$device.log" 2>&1) \
        || { echo "$device failed:"; tail -20 "$OUT/$device.log"; exit 1; }
done
# With NV_texture_env_combine4 OpenGLDrv multiplies where a masked add should add the alphas, and keeps the lightmaps
# of the passes that use it bilinear.
known=()
grep -q "supports: GL_NV_texture_env_combine4" "$OUT/old.log" && known=(combiner_6_2 shader_specular_lightmap)
status=0
for device in gl4 es3; do
    echo "== $device against OpenGLDrv"
    python3 "$HERE/compare.py" "$OUT/old" "$OUT/$device" "${known[@]}" || status=1
done
for pair in "gl4 es3" "gl4 gl4general" "es3 es3general" "es3 es3astc" "es3 es3etc2"; do
    set -- $pair
    echo "== $2 against $1"
    python3 "$HERE/compare.py" "$OUT/$1" "$OUT/$2" || status=1
done
exit $status
