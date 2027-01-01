#!/bin/bash
# Windows package without a Windows machine: cross compiled app + Qt DLLs -> zip. Needs Qt for MinGW in $QTW (default /opt/qtw/out) and the
# mingw-w64 posix compiler with the CMake toolchain file $QTW/../qtc.cmake.   usage: package_windows_from_linux.sh OUTDIR [folder with video BIOS files]
set -e
app=$(cd "$(dirname "$0")/.." && pwd); out=$(mkdir -p "$1" && cd "$1" && pwd); vb=$2
qt=${QTW:-/opt/qtw/out}; b=${BUILD:-/tmp/bw}
cmake -S "$app" -B "$b" -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_TOOLCHAIN_FILE="$qt/../qtc.cmake" -DCMAKE_PREFIX_PATH="$qt" -DQt6_DIR="$qt/lib/cmake/Qt6" > "$b.log" 2>&1 || { tail -20 "$b.log"; exit 1; }
cmake --build "$b" --parallel 3 | grep -E "error|FAILED|undefined|Linking CXX executable atx" || true
[ -e "$b/atxovp.exe" ]
v=$(sed -n 's/.*VERSION \([0-9.]*\) LANG.*/\1/p' "$app/CMakeLists.txt" | head -1); n=BUSRANGER-app-$v-windows-x64; d=$out/$n
[ -e "$d" ] && { echo "$d exists"; exit 1; }
mkdir -p "$d/platforms" "$d/sqldrivers" "$d/styles" "$d/imageformats"
cp "$b/atxovp.exe" "$b/busranger-ai.exe" "$d/"; x86_64-w64-mingw32-strip "$d/atxovp.exe" "$d/busranger-ai.exe"
cp "$app/ai/BUSRANGER_FOR_AI.md" "$d/"
for m in Core Gui Widgets Network Sql SerialPort; do cp "$qt/bin/Qt6$m.dll" "$d/"; done
cp "$qt/plugins/platforms/qwindows.dll" "$d/platforms/"; cp "$qt/plugins/sqldrivers/qsqlite.dll" "$d/sqldrivers/"
cp "$qt/plugins/styles/"*.dll "$d/styles/"; cp "$qt/plugins/imageformats/"q{ico,jpeg,gif}.dll "$d/imageformats/"
for l in libstdc++-6 libgcc_s_seh-1 libwinpthread-1; do
    f=$(x86_64-w64-mingw32-g++-posix -print-file-name=$l.dll)
    [ -e "$f" ] || f=$(find /usr/x86_64-w64-mingw32 /usr/lib/gcc/x86_64-w64-mingw32 -name $l.dll | grep -v win32 | head -1)
    cp "$f" "$d/"
done
find "$d" -name '*.dll' -exec x86_64-w64-mingw32-strip --strip-unneeded {} +
cp -r "$app/demo/." "$d/"; cp "$app/tools/README_LICENCES_mingw.txt" "$d/licences/README_LICENCES.txt"; cp -r "$app/post-codes-public" "$d/post-codes"
[ -n "$vb" ] && cp -r "$vb" "$d/video-bios"
# every Qt or compiler DLL the files ask for must be in the folder
miss=0
for l in $(find "$d" \( -name '*.dll' -o -name '*.exe' \) -exec x86_64-w64-mingw32-objdump -p {} \; | sed -n 's/.*DLL Name: //p' | sort -uf | grep -iE '^(Qt6|lib|zlib|icu)'); do [ -e "$d/$l" ] || { echo "MISSING $l"; miss=1; }; done
[ $miss = 0 ]
(cd "$out" && python3 -c "import shutil,sys; shutil.make_archive(sys.argv[1],'zip','.',sys.argv[1])" "$n")
ls -la "$out/$n.zip"
