#!/bin/bash
# showcase/themes.sh [THEME ...]: docs/screenshots/themes.png, the chat window in several Omarchy
# themes at once: one screenshot per theme (screenshots.sh, the same scene), cut into slanted bands
# side by side, each band named after its theme. Default themes: four dark and a light one. Run it in
# the daytime: past midnight the messages from the evening before show their dates.
set -euo pipefail
here=$(cd "$(dirname "$0")" && pwd)
repo=$(dirname "$here")
out=$repo/docs/screenshots/themes.png
themes=("$@")
# The light theme in the middle band, which crosses the busiest part of the chat; the edges are sparse.
[ ${#themes[@]} -gt 0 ] || themes=(tokyo-night gruvbox flexoki-light everforest matte-black)
bold=$(fc-match -f '%{file}' 'JetBrainsMono Nerd Font:bold')
tmp=$(mktemp -d)
trap 'rm -r "$tmp"' EXIT

# One shot per theme, all of the same scene.
for t in "${themes[@]}"; do
    OMATEAMS_SHOWCASE_THEME=$t "$here/screenshots.sh" "$tmp" "$t:default:0:7" > /dev/null
    [ -f "$tmp/$t.png" ] || { echo "no screenshot in the theme $t"; exit 1; }
done

# The bands: n slanted strips across the width, each edge leaning by `lean` px from top to bottom.
w=$(magick identify -format '%w' "$tmp/${themes[0]}.png")
h=$(magick identify -format '%h' "$tmp/${themes[0]}.png")
n=${#themes[@]}
lean=$((h / 4))
cp "$tmp/${themes[0]}.png" "$tmp/result.png"
for ((i = 1; i < n; i++)); do
    # The edge between band i-1 and band i: top at x, bottom at x - lean (leaning right).
    x=$(( (w + lean) * i / n ))
    magick -size "${w}x${h}" xc:black -fill white -draw "polygon $x,0 $w,0 $w,$h $((x - lean)),$h" "$tmp/mask.png"
    magick "$tmp/result.png" "$tmp/${themes[$i]}.png" "$tmp/mask.png" -composite "$tmp/result.png"
done

# Thin light edges between the bands, and each theme's name on a pill in its band, near the bottom.
args=()
for ((i = 1; i < n; i++)); do
    x=$(( (w + lean) * i / n ))
    args+=(-stroke '#ffffff59' -strokewidth 3 -draw "line $x,0 $((x - lean)),$h")
done
for ((i = 0; i < n; i++)); do
    name=$(sed -E 's/-/ /g; s/\b(.)/\u\1/g' <<< "${themes[$i]}")
    # The middle of band i at the label's height.
    y=$((h - 70))
    left=$(( (w + lean) * i / n - lean * y / h ))
    right=$(( (w + lean) * (i + 1) / n - lean * y / h ))
    [ $i -eq 0 ] && left=0
    [ $i -eq $((n - 1)) ] && right=$w
    cx=$(( (left + right) / 2 ))
    tw=$(( ${#name} * 17 + 36 ))
    # Kept whole inside the picture (the outer bands' middles are near the edges).
    [ $cx -lt $((tw / 2 + 24)) ] && cx=$((tw / 2 + 24))
    [ $cx -gt $((w - tw / 2 - 24)) ] && cx=$((w - tw / 2 - 24))
    args+=(-stroke none -fill '#000000b3' -draw "roundrectangle $((cx - tw / 2)),$((y - 26)) $((cx + tw / 2)),$((y + 22)) 22,22"
           -fill white -font "$bold" -pointsize 28 -gravity northwest -annotate "+$((cx - tw / 2 + 18))+$((y - 24))" "$name")
done
magick "$tmp/result.png" "${args[@]}" -strip "$out"
echo "$out"
