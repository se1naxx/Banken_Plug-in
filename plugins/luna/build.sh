#!/bin/sh
# tool_luna.dll（ルナ：マップタイルデバッガ）を clang + lld で作り、記録と印の試験を動かす。
# libc なし。/Brepro で、同じソースからは毎回同じ DLL ができる。出力先は OUT（省略すると ../../dist/plugins）。
set -e
cd "$(dirname "$0")"
OUT=${OUT:-../../dist/plugins}
mkdir -p "$OUT"
TMP=$(mktemp -d)
for d in user32 gdi32 kernel32; do llvm-dlltool -m i386:x86-64 -d ${d}_min.def -l "$TMP/${d}_min.lib"; done
clang --target=x86_64-pc-windows-msvc -std=c11 -O2 -ffreestanding -fno-builtin -nostdlib -fuse-ld=lld -shared \
      -mno-stack-arg-probe -Wall -Wextra -Werror -Wl,/entry:_DllMainCRTStartup -Wl,/Brepro -Wl,/subsystem:windows \
      -o "$OUT/tool_luna.dll" luna_win.c luna_core.c \
      "$TMP/user32_min.lib" "$TMP/gdi32_min.lib" "$TMP/kernel32_min.lib"
rm -rf "$OUT/tool_luna.lib"
cc -std=c11 -O1 -Wall -Wextra -Werror -o "$TMP/luna_test" luna_test.c luna_core.c && "$TMP/luna_test"
rm -r "$TMP"
