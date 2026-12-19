#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# Copyright (C) 2026 Tommy McLeroy
#
# Makes small made-up ROM sets of three regions, zipped together, apart and as folders, and checks which one is read
# (tools/check_rom_sets.cpp). Run from anywhere.
set -eu
cd "$(dirname "$0")/.."
out=build/check-rom-sets
rm -rf $out
mkdir -p $out/sets $out/lzma
python3 - $out/sets > $out/crcs <<'PY'
import os, sys, zipfile, zlib
root = sys.argv[1]
files = {"own.03": b"E" * 64, "japan.03": b"J" * 64, "asia.03": b"A" * 64, "both.04": b"b" * 64}
def zipped(name, *inside):
    os.makedirs(os.path.dirname(f"{root}/{name}"), exist_ok=True)
    with zipfile.ZipFile(f"{root}/{name}", "w", zipfile.ZIP_DEFLATED) as z:
        for one in inside:
            z.writestr(one, files[one])
def folder(name, *inside):
    os.makedirs(f"{root}/{name}")
    for one in inside:
        open(f"{root}/{name}/{one}", "wb").write(files[one])
zipped("merged/game.zip", *files)
for n in range(4):
    files["g%d" % n] = b"%d" % n * 32
for n in range(8):
    files["j%d" % n] = b"abcdefgh"[n:n + 1] * 16
files["even.03"], files["odd.03"] = b"x" * 32, b"y" * 32
japan = ["even.03", "odd.03", "both.04"] + ["j%d" % n for n in range(8)]
folder("graphics/game", "own.03", "both.04", "g0", "g1", "g2", "g3")
folder("graphics/gamej", *japan)
folder("lacking/gamej", *japan[:-1])
folder("renamed/gamej", "japan.03", "both.04")
os.rename(f"{root}/renamed/gamej/japan.03", f"{root}/renamed/gamej/another.name")
zipped("split/game.zip", "own.03", "both.04")
zipped("split/gamej.zip", "japan.03")
folder("folders/game", "own.03", "both.04")
folder("folders/gamej", "japan.03", "both.04")
zipped("one/gamej.zip", "japan.03", "both.04")
files["rc1.03"], files["rc2.03"] = b"1" * 64, b"2" * 64
zipped("rc1/gamex.zip", "rc1.03", "both.04")
zipped("rc2/gamex.zip", "rc2.03", "both.04")
zipped("rc1/game.zip", "own.03", "both.04")
zipped("rc2/game.zip", "own.03", "both.04")
folder("rcboth/gamex", "rc1.03", "rc2.03", "both.04")
# Another dump of a graphics file, of a samples file, of the sound program and of the program; one too short; one missing
files["s0"], files["z0"] = b"s" * 32, b"z" * 32
dumps = ["own.03", "both.04", "g0", "g1", "g2", "g3", "s0", "z0"]
zipped("dumps/right/game.zip", *dumps)
with open(f"{root}/../romsizes.h", "w") as f:
    sizes = sorted((zlib.crc32(files[one]), len(files[one])) for one in dumps)  # (the program's and sound program's too)
    f.write("#include <cstdint>\nnamespace cps2recomp { struct RomSize { uint32_t crc, size; }; constexpr RomSize kRomSizes[] = {"
            + ", ".join("{0x%08x, %d}" % one for one in sizes) + "}; }\n")
for name, one, data in (("picture", "g1", b"X" * 32), ("samples", "s0", b"Y" * 32), ("sound", "z0", b"Z" * 32),
                        ("program", "own.03", b"P" * 64), ("short", "g1", b"X" * 16)):
    right, files[one] = files[one], data
    zipped(f"dumps/{name}/game.zip", *dumps)
    folder(f"dumps/{name}/folder/game", *dumps)
    files[one] = right
zipped("dumps/missing/game.zip", *(one for one in dumps if one != "g1"))
print(*(f"{zlib.crc32(files[f]):08x}" for f in ("own.03", "japan.03", "asia.03")))
PY
for f in recomp-common/lzma/*.c; do
    "${CC:-cc}" -O1 -DZ7_PPMD_SUPPORT -DZ7_EXTRACT_ONLY -c "$f" -o "$out/lzma/$(basename "$f" .c).o"
done
"${CXX:-c++}" -std=c++20 -Wall -Wextra "-DCPS2RECOMP_ROM_SIZES=\"$PWD/$out/romsizes.h\"" -I machine -I recomp-common tools/check_rom_sets.cpp machine/romset.cpp machine/cps2crypt.cpp \
    machine/kabuki.cpp recomp-common/archive.cpp $out/lzma/*.o -lz -o $out/check
# shellcheck disable=SC2046
$out/check $out/sets $(cat $out/crcs)
echo "ok: the region's set chosen is the one read"
