#!/bin/bash
# showcase/screenshots.sh [OUTDIR [NAME:SCENE:TAB:DELAY ...]]: pictures of OmaTeams on the made-up company (showcase.json), for
# the README and the banners. Each shot is a showcase run (OMATEAMS_SHOWCASE) that saves its window
# and quits (OMATEAMS_SCREENSHOT), on a headless Hyprland output made for the occasion, so no window
# appears on the operator's screens and nothing takes the focus; the output is removed at the end.
#
# The headless output is 1920x1080 at scale 2 (960x540 for the app), so QT_SCALE_FACTOR=0.75 lays the
# window out at 1280x688 and draws it at 1.5x: the pictures are 1920 px wide. OMATEAMS_SHOWCASE_SCALE
# changes it: 1 gives a 960x516 window at 2x, the same pixels with everything bigger (the banners). A real output is needed:
# the offscreen platform cannot draw the round avatars (MultiEffect).
#
# Without a list of shots it takes the five of the README and banners; a shot names its picture, the
# scene of showcase.json, the tab by its name (chats, activity, teams, calendar) and the seconds to wait.
#
# OMATEAMS_SHOWCASE_THEME picks the Omarchy theme (default tokyo-night, to go with the icon's blues);
# OMATEAMS_BIN the binary (default the build folder's).
set -euo pipefail
here=$(cd "$(dirname "$0")" && pwd)
repo=$(dirname "$here")
out=${1:-$repo/docs/screenshots}
shift || true
shots=("$@")
[ ${#shots[@]} -gt 0 ] || shots=(chat:default:chats:7 one-to-one:mike:chats:7 channel-thread:incident:teams:7 calendar:default:calendar:7 activity:default:activity:7)
theme=${OMATEAMS_SHOWCASE_THEME:-tokyo-night}
scale=${OMATEAMS_SHOWCASE_SCALE:-0.75}
bin=${OMATEAMS_BIN:-$repo/native/build/omateams}
mkdir -p "$out"
out=$(cd "$out" && pwd) # absolute: the app starts in another folder

output=omateams-showcase-$$
hyprctl output create headless "$output" > /dev/null
trap 'hyprctl output remove "$output" > /dev/null' EXIT
sleep 1
ws=$(hyprctl monitors -j | jq -r --arg n "$output" '.[] | select(.name == $n) | .activeWorkspace.id')
[ -n "$ws" ] || { echo "no workspace on the headless output $output"; exit 1; }

# shot NAME SCENE TAB DELAY: the window on a scene of showcase.json, on a tab, after DELAY seconds.
shot() {
    local name=$1 scene=$2 tab=$3 delay=$4 file="$out/$1.png"
    rm -f "$file"
    local cmd="env OMATEAMS_SHOWCASE=$here OMATEAMS_SHOWCASE_SCENE=$scene OMATEAMS_SHOWCASE_THEME=$theme OMATEAMS_START_TAB=$tab"
    cmd+=" OMATEAMS_SCREENSHOT=$file OMATEAMS_SCREENSHOT_DELAY=$delay QT_SCALE_FACTOR=$scale DBUS_SESSION_BUS_ADDRESS=unix:path=/nonexistent $bin"
    # hyprctl dispatch takes Lua here; "silent" keeps the focus where it is.
    hyprctl dispatch "hl.dsp.exec_cmd(\"$cmd\", { workspace = \"$ws silent\" })" > /dev/null
    for _ in $(seq 1 30); do [ -f "$file" ] && break; sleep 1; done
    if [ -f "$file" ]; then echo "$file"; else echo "$name: no picture after 30 s"; fi
    sleep 1 # the run quits after saving: let it go before the next one starts
}

for spec in "${shots[@]}"; do
    IFS=: read -r name scene tab delay <<< "$spec"
    shot "$name" "$scene" "${tab:-chats}" "${delay:-7}"
done
