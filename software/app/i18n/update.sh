#!/bin/bash
# After changing texts in src: adds the new ones to busranger_de.ts (fill them in there, by hand or with Qt Linguist), then makes the .qm
# that is built into the app. Prints how many texts have no German yet. Needs Qt's lupdate and lrelease.
set -e
cd "$(dirname "$0")"; q=${QTBIN:-/usr/lib/qt6/bin}
"$q/lupdate" -no-obsolete -locations none -source-language en -target-language de ../src -ts busranger_de.ts
"$q/lrelease" busranger_de.ts -qm busranger_de.qm
