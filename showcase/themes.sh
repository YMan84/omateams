#!/bin/bash
# showcase/themes.sh [THEME ...]: docs/screenshots/themes.png, the chat window in several Omarchy
# themes at once: one screenshot per theme (screenshots.sh, the same scene), cut into slanted bands
# side by side. Default themes: four dark and a light one, last. Run it in
# the daytime: past midnight the messages from the evening before show their dates.
set -euo pipefail
here=$(cd "$(dirname "$0")" && pwd)
repo=$(dirname "$here")
out=$repo/docs/screenshots/themes.png
themes=("$@")
[ ${#themes[@]} -gt 0 ] || themes=(tokyo-night gruvbox everforest matte-black flexoki-light)
tmp=$(mktemp -d)
trap 'rm -r "$tmp"' EXIT

# One shot per theme, all of the same scene.
for t in "${themes[@]}"; do
    OMATEAMS_SHOWCASE_THEME=$t "$here/screenshots.sh" "$tmp" "$t:default:chats:7" > /dev/null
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

# Thin light edges between the bands.
args=()
for ((i = 1; i < n; i++)); do
    x=$(( (w + lean) * i / n ))
    args+=(-stroke '#ffffff59' -strokewidth 3 -draw "line $x,0 $((x - lean)),$h")
done
magick "$tmp/result.png" "${args[@]}" -strip "$out"
echo "$out"
