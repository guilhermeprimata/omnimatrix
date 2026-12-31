#!/bin/sh
# Build omnimatrix Firmware for M-VAVE FM-1 (build/omnimatrix.fwsc, product FM-1_756) - NEVER flashes hardware
set -e

TC="${JIELI_TOOLCHAIN:?JIELI_TOOLCHAIN must point at the JieLi Linux x86-64 toolchain}"
SDK="${AC79_SDK:?AC79_SDK must point at the JieLi AC79 SDK checkout}"
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
BSP="$ROOT/third_party/felucca-bsp"
OUT="$ROOT/build/fm1"
rm -rf "$OUT"
mkdir -p "$OUT"

CC="$TC/pi32v2/bin/clang -target pi32v2"
CFLAGS_CORE="-Os -mcpu=r3 -mfprev1 -ffp-contract=off -DOMX_TARGET_FM1=1 -std=c11 -ffunction-sections -fno-builtin -Wall -Wextra -Werror"
CFLAGS_DSP="-O2 -mcpu=r3 -mfprev1 -ffp-contract=off -DOMX_TARGET_FM1=1 -std=c11 -ffunction-sections -fno-builtin -Wall -Wextra -Werror"
CFLAGS_HAL="-Os -mcpu=r3 -mfprev1 -ffp-contract=off -DOMX_TARGET_FM1=1 -std=c11 -ffunction-sections -fno-builtin -Wall -Wextra -Wno-unused-function"
INC="-I$ROOT/platform/fm1/include -I$ROOT/core/include -I$ROOT/hal"

echo "[1/5] Assembling BSP startup & IRQ vectors..."
$CC -c "$BSP/chip/crt0.S" -o "$OUT/crt0.o"
$CC -c "$BSP/chip/fm1_vec.S" -o "$OUT/vec.o"
$CC -c "$BSP/chip/fm1_isr.S" -o "$OUT/isr.o"
OBJS="$OUT/crt0.o $OUT/vec.o $OUT/isr.o"

echo "[2/5] Compiling portable OMX_core & freestanding math..."
for src in $(find "$ROOT/core" -name '*.c' | sort); do
    base="$(basename "$src" .c)"
    obj="$OUT/$base.o"
    case "$base" in
        omx_voice|omx_gen|omx_chop|omx_fx|omx_engine|omx_vis|omx_rom_data)
            $CC $CFLAGS_DSP $INC -c "$src" -o "$obj"
            ;;
        *)
            $CC $CFLAGS_CORE $INC -c "$src" -o "$obj"
            ;;
    esac
    OBJS="$OBJS $obj"
done

$CC $CFLAGS_CORE $INC -c "$ROOT/platform/fm1/fm1_libc_math.c" -o "$OUT/fm1_libc_math.o"
$CC $CFLAGS_HAL  $INC -I"$BSP/chip" -I"$BSP/boards/fm1" -c "$ROOT/platform/fm1/omx_hal_fm1.c" -o "$OUT/omx_hal_fm1.o"
$CC $CFLAGS_CORE $INC -c "$ROOT/platform/fm1/main_fm1.c" -o "$OUT/main_fm1.o"
OBJS="$OBJS $OUT/fm1_libc_math.o $OUT/omx_hal_fm1.o $OUT/main_fm1.o"

echo "[3/5] Linking omnimatrix.elf..."
"$TC/pi32v2/bin/ld" --gc-sections -e _start -T "$ROOT/platform/fm1/app.ld" $OBJS -o "$OUT/omnimatrix.elf"
"$TC/common/bin/objdump" -h "$OUT/omnimatrix.elf"
"$TC/common/bin/objcopy" -O binary -j .text     "$OUT/omnimatrix.elf" "$OUT/text.bin"
"$TC/common/bin/objcopy" -O binary -j .data     "$OUT/omnimatrix.elf" "$OUT/data.bin"
"$TC/common/bin/objcopy" -O binary -j .ram_text "$OUT/omnimatrix.elf" "$OUT/rt.bin"

python3 - "$TC" "$OUT" "$OUT/omnimatrix.bin" <<'PY'
import re, subprocess, sys
tc, out, dest = sys.argv[1:]
syms = subprocess.run([f"{tc}/common/bin/objdump", "-t", f"{out}/omnimatrix.elf"], capture_output=True, text=True, check=True).stdout
for bad in ("__adddf3", "__subdf3", "__muldf3", "__divdf3", "__extendsfdf2", "__truncdfsf2"):
    assert bad not in syms, f"unexpected soft-double symbol in omnimatrix.elf: {bad}"
def sym(name):
    m = re.search(rf"^([0-9a-f]+) .*\s{re.escape(name)}$", syms, re.M)
    assert m, f"missing symbol: {name}"
    return int(m.group(1), 16)
load = sym("_data_load"); rt_load = sym("_rt_load"); start = sym("_start")
data_start = sym("_data_start"); data_end = sym("_data_end")
bss_start = sym("_bss_start"); bss_end = sym("_bss_end")
assert start == 0x02000120, f"unexpected _start: {hex(start)}"
img = bytearray(open(f"{out}/text.bin", "rb").read())
data = open(f"{out}/data.bin", "rb").read()
rt = open(f"{out}/rt.bin", "rb").read()
for at, part in sorted([(rt_load, rt), (load, data)]):
    if part:
        assert at - 0x02000120 >= len(img), f"sections overlap at {hex(at)} vs {len(img)}"
        img += b"\xff" * (at - 0x02000120 - len(img)) + part
img += b"\xff" * (-len(img) % 4)
open(dest, "wb").write(img)
ram_used = (data_end - data_start) + (bss_end - bss_start)
print(f"omnimatrix.bin (XIP Flash): {len(img)} bytes / 581564 max ({len(img)*100.0/581564.0:.1f}%)")
print(f"omnimatrix.elf (Static SRAM): {ram_used} bytes / 442368 max ({ram_used*100.0/442368.0:.1f}%)")
print(f"omnimatrix.elf (RAMTEXT ISR): {len(rt)} bytes / 24576 max ({len(rt)*100.0/24576.0:.1f}%)")
assert len(img) <= 540000, f"Flash image exceeds 540 KB budget: {len(img)}"
assert ram_used <= 410000, f"SRAM usage exceeds 410 KB budget: {ram_used}"
assert len(rt) <= 24576, f"RAMTEXT exceeds 24 KiB budget: {len(rt)}"
PY

echo "[4/5] Building felucca-bsp update loader (loader.bin -> LZ4 ota.bin)..."
$CC -c "$BSP/loader/crt0_ldr.S" -o "$OUT/crt0_ldr.o"
$CC -Os -ffunction-sections -fno-builtin -DLDR_SLOT_SWITCH=1 -DLDR_APP_NAME=\"OMNIMATRIX\" -DLDR_ACCENT=0xFEA0u -Wall -Wno-unused-function \
    -I"$BSP/chip" -I"$BSP/boards/fm1" -I"$BSP/loader" \
    -c "$BSP/loader/loader.c" -o "$OUT/loader.o"
"$TC/pi32v2/bin/ld" --gc-sections -e _start -T "$BSP/loader/loader.ld" \
    "$OUT/crt0_ldr.o" "$OUT/loader.o" -o "$OUT/loader.elf"
"$TC/common/bin/objcopy" -O binary -j .text "$OUT/loader.elf" "$OUT/loader.bin"
python3 "$ROOT/tools/pack_ota.py" "$OUT/loader.bin" "$OUT/ota.bin"

echo "[5/5] Packaging build/omnimatrix.fwsc (FM-1_756)..."
AC79_SDK="$SDK" python3 "$BSP/tools/fm1pkg.py" \
    "$OUT/omnimatrix.bin" "$OUT/ota.bin" "$ROOT/build/omnimatrix.fwsc" \
    --product FM-1_756
cp "$OUT/omnimatrix.bin" "$ROOT/build/omnimatrix.bin"
(cd "$ROOT/build" && sha256sum omnimatrix.fwsc > omnimatrix.fwsc.sha256)
ls -lh "$ROOT/build/omnimatrix.fwsc" "$ROOT/build/omnimatrix.bin"
cat "$ROOT/build/omnimatrix.fwsc.sha256"
echo "FM-1 build complete: build/omnimatrix.fwsc"
