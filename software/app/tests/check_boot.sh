#!/bin/bash
# check_boot.sh FREEDOS.img: starts FreeDOS from images of every size in QEMU (needs mtools, qemu-system-i386, g++). FREEDOS.img: a floppy with KERNEL.SYS and COMMAND.COM
set -e
d=$(mktemp -d); here=$(cd "$(dirname "$0")" && pwd)
for f in KERNEL.SYS COMMAND.COM; do mcopy -i "$1" ::$f "$d/$f"; done
printf '@ECHO OFF\r\nVER > COM1\r\nECHO STARTED FROM %%COMSPEC%% > COM1\r\n' > "$d/AUTOEXEC.BAT"
g++ -std=c++17 -O1 -o "$d/mk" "$here/boot_images.cpp" "$here/../src/fatimage.cpp"
"$d/mk" "$d/KERNEL.SYS" "$d/COMMAND.COM" "$d/AUTOEXEC.BAT" "$d" > "$d/list" || { cat "$d/list"; exit 1; }
bad=0
while read -r n c h s; do
    case $n in f*) a="-drive if=floppy,format=raw,file=$d/$n -boot a" ;; *) a="-drive if=none,id=x,format=raw,file=$d/$n -device ide-hd,drive=x,cyls=$c,heads=$h,secs=$s -boot c" ;; esac
    qemu-system-i386 -display none -m 16 $a -serial "file:$d/out" -net none >/dev/null 2>&1 & q=$!
    ok=FAIL
    for i in $(seq 60); do sleep 0.25; if grep -qa "STARTED FROM" "$d/out" 2>/dev/null; then ok="ok  "; break; fi; done
    kill $q; wait $q 2>/dev/null || true
    [ "$ok" = FAIL ] && bad=1
    echo "$ok $n $(tr -d '\r\n' < "$d/out" 2>/dev/null | tail -c 40)"; rm -f "$d/out"
    if command -v fsck.fat > /dev/null && [ "${n#f}" != "$n" ]; then fsck.fat -n "$d/$n" > "$d/fsck" || { echo "FAIL $n fsck"; bad=1; }; fi
done < "$d/list"
[ $bad = 0 ] && rm -rf "$d"; exit $bad
