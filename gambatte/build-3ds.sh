#!/usr/bin/env bash
set -euo pipefail

here="$(cd "$(dirname "$0")" && pwd)"
repo="$(cd "$here/.." && pwd)"
build="${XTREME_GAMBATTE_BUILD:-$here/build}"
dist="${XTREME_GAMBATTE_DIST:-$here/dist}"
: "${DEVKITPRO:=/opt/devkitpro}"
: "${DEVKITARM:=$DEVKITPRO/devkitARM}"
: "${BANNERTOOL:=bannertool}"
: "${MAKEROM:=makerom}"
export DEVKITPRO DEVKITARM
export PATH="$DEVKITPRO/tools/bin:$DEVKITARM/bin:$PATH"

for command in make git node arm-none-eabi-g++ tex3ds raw2c 3dsxtool "$BANNERTOOL" "$MAKEROM"; do
    if ! command -v "$command" >/dev/null; then
        printf 'Herramienta no disponible: %s\n' "$command" >&2
        exit 1
    fi
done

mkdir -p "$build" "$dist"
core="$build/core"
if [[ ! -d "$core" ]]; then
    cp -R "$here/vendor/gambatte" "$core"
fi
core_patch="$here/gambatte-display.patch"
(
    cd "$core"
    export GIT_CEILING_DIRECTORIES="$(dirname "$core")"
    if git apply --check "$core_patch" 2>/dev/null; then
        git apply "$core_patch"
    else
        git apply --reverse --check "$core_patch"
    fi
)
make -C "$core" -f Makefile.libretro platform=ctr -j "${JOBS:-8}"

mgba="$repo/mgba-0.10.5"
quickjs="$repo/quickjs-2025-09-13"
common="$core/libgambatte/libretro-common"
sdk="$DEVKITPRO/libctru"
flags=(-march=armv6k -mtune=mpcore -mfloat-abi=hard -mtp=soft -mword-relocations -O2)
includes=(-I"$sdk/include" -I"$common/include" -I"$mgba/include" -I"$mgba/src/platform/3ds" -I"$quickjs" -I"$build")
objects=()

build_texture() {
    local name="xtreme_$1" input="$repo/menu-assets/$2"
    (
        cd "$build"
        tex3ds -f rgba8 -o "$name.t3x" "$input"
        raw2c "$name.t3x"
    )
    arm-none-eabi-gcc "${flags[@]}" -c "$build/$name.c" -o "$build/$name.o"
    objects+=("$build/$name.o")
}

build_texture background "Fondo.png"
build_texture bar "botones inferiores.png"
build_texture weapons "menusuparmastnkesc.png"
build_texture weapon_icons "iconosarmas.png"
build_texture armor "menuarmadura.png"
build_texture shotokan "icono-sf.png"
build_texture config_normal "config-normal.png"
build_texture config_simple "config-simple.png"
build_texture boots "boots.png"
build_texture arms "buster.png"
build_texture body "armor.png"
build_texture helmet "helmet.png"
build_texture tanks "tanks.png"
build_texture zero_icons "zero-icons.png"
build_texture keys_button "boton-llaves.png"
build_texture checkpoints_button "boton-checkpoints.png"
build_texture stage_log_button "boton-objetos.png"
build_texture launch_header "encabezado-selector.png"
build_texture launch_logo "logo-selector-superior.png"
build_texture running_x "x-corriendo.png"

node "$mgba/src/platform/3ds/embed-randomizer.mjs" "$repo/randomizer" "$build/xtreme-randomizer-data.h"
for file in "$here"/{main,inventory,checkpoints,touch-menu,launcher}.c \
    "$mgba"/src/platform/3ds/{xtreme-randomizer,xtreme-seeds,xtreme-refill-patch}.c "$mgba/src/util/crc32.c"; do
    unit="${file##*/}"
    object="$build/${unit%.c}.o"
    arm-none-eabi-gcc "${flags[@]}" "${includes[@]}" -D__3DS__ -c "$file" -o "$object"
    objects+=("$object")
done

for unit in compat/compat_posix_string compat/compat_snprintf compat/compat_strcasestr compat/compat_strl \
    compat/fopen_utf8 encodings/encoding_utf file/file_path file/file_path_io streams/file_stream \
    streams/file_stream_transforms string/stdstring time/rtime vfs/vfs_implementation; do
    object="$build/${unit##*/}.o"
    arm-none-eabi-gcc "${flags[@]}" "${includes[@]}" \
        -D_3DS -D__3DS__ -DHAVE_STDINT_H -DHAVE_INTTYPES_H -c "$common/$unit.c" -o "$object"
    objects+=("$object")
done

for unit in quickjs cutils dtoa libregexp libunicode; do
    object="$build/quickjs-$unit.o"
    arm-none-eabi-gcc "${flags[@]}" -O3 -flto -DNDEBUG -D__3DS__ -D_GNU_SOURCE '-DCONFIG_VERSION="2025-09-13"' \
        -fno-strict-aliasing -Wno-error=incompatible-pointer-types -I"$quickjs" -I"$sdk/include" \
        -c "$quickjs/$unit.c" -o "$object"
    objects+=("$object")
done

elf="$build/MegaManXtremeDS-Gambatte.elf"
smdh="$build/MegaManXtremeDS-Gambatte.smdh"
banner="$build/MegaManXtremeDS-Gambatte.bnr"
arm-none-eabi-g++ "${flags[@]}" -specs=3dsx.specs "${objects[@]}" "$core/gambatte_libretro_ctr.a" \
    -L"$sdk/lib" -lcitro2d -lcitro3d -lctru -lm -o "$elf"
"$BANNERTOOL" makesmdh -s "Mega Man Xtreme DS" -l "Mega Man Xtreme DS para Old 2DS" \
    -p "Basado en Gambatte" -i "$here/gambatte-icon.png" -o "$smdh"
"$BANNERTOOL" makebanner -i "$repo/empaquetado/banner.png" -a "$repo/empaquetado/silencio.wav" -o "$banner"
3dsxtool "$elf" "$dist/MegaManXtremeDS-Old2DS-Gambatte.3dsx" --smdh="$smdh"
arm-none-eabi-strip -o "$build/gambatte-stripped.elf" "$elf"
"$MAKEROM" -f cia -o "$dist/MegaManXtremeDS-Old2DS-Gambatte.cia" -rsf "$here/MegaManXtremeDS-Gambatte.rsf" \
    -target t -exefslogo -elf "$build/gambatte-stripped.elf" -icon "$smdh" -banner "$banner" -major 0 -minor 1 -micro 1
