#!/usr/bin/env bash
set -euo pipefail
HERE=$(cd -- "$(dirname -- "$0")" && pwd)
FD="$HERE/../fast_dialogue"
HP="$HERE/../speedrun_hp"
WINE_INC=${WINE_INC:-/usr/include/wine/windows}
CRT_INC=${WINE_CRT_INC:-/usr/include/wine/msvcrt}
KERNEL32_LIB=${KERNEL32_LIB:-/usr/lib/wine/x86_64-windows/libkernel32.a}
CFLAGS=(--target=x86_64-w64-windows-gnu -I"$WINE_INC" -I"$CRT_INC" -O2 -fno-stack-protector -fno-builtin
  -Wall -Wextra -Werror -Wno-inconsistent-dllimport)
B="$HERE/build"
mkdir -p -- "$B"

clang "${CFLAGS[@]}" -c "$FD/stubs.S" -o "$B/stubs.obj"
clang "${CFLAGS[@]}" -DFD_EMBED -c "$FD/fast_dialogue.c" -o "$B/fast_dialogue.obj"
clang "${CFLAGS[@]}" -DSRHP_EMBED -c "$HP/speedrun_hp.c" -o "$B/speedrun_hp.obj"
clang "${CFLAGS[@]}" -c "$HERE/speedrun_qol.c" -o "$B/speedrun_qol.obj"
lld-link /dll /machine:x64 /nodefaultlib /entry:DllMain /out:"$B/speedrun_qol.dll" \
  "$B/speedrun_qol.obj" "$B/fast_dialogue.obj" "$B/speedrun_hp.obj" "$B/stubs.obj" "$KERNEL32_LIB"

clang "${CFLAGS[@]}" -DFD_EMBED -DFD_TEST -c "$FD/fast_dialogue.c" -o "$B/t_fast_dialogue.obj"
clang "${CFLAGS[@]}" -DSRHP_EMBED -DSRHP_TEST -c "$HP/speedrun_hp.c" -o "$B/t_speedrun_hp.obj"
clang "${CFLAGS[@]}" -DQOL_TEST -c "$HERE/speedrun_qol.c" -o "$B/t_speedrun_qol.obj"
clang "${CFLAGS[@]}" -c "$HERE/test/harness.c" -o "$B/t_harness.obj"
lld-link /machine:x64 /nodefaultlib /entry:start /subsystem:console /out:"$B/harness.exe" \
  "$B/t_harness.obj" "$B/t_speedrun_qol.obj" "$B/t_fast_dialogue.obj" "$B/t_speedrun_hp.obj" "$B/stubs.obj" \
  "$KERNEL32_LIB"

sha256sum "$B/speedrun_qol.dll"
