#!/bin/sh
# The images of test_fatimage read by other people's programs (mtools, dosfstools): sh check_fat.sh FOLDER
cd "$1" || exit 1; bad=0; export MTOOLS_SKIP_CHECK=1
for i in f*.img h*.img; do
    o=0; case $i in h*) o=32256;; full.img) continue;; esac
    dd if="$i" of=part.tmp bs=32256 skip=$((o / 32256)) 2>/dev/null
    fsck.fat -n part.tmp > fsck.txt 2>&1 || { echo "$i: fsck.fat"; cat fsck.txt; bad=1; }
    rm -rf mt; mkdir mt; mcopy -s -n -i "$i@@$o" ::* mt/ || bad=1
    diff -r in mt || { echo "$i: files differ"; bad=1; }
done
rm -rf part.tmp mt fsck.txt; [ $bad = 0 ] && echo "mtools and fsck.fat: ok"; exit $bad
