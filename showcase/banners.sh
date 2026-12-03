#!/bin/bash
# showcase/banners.sh: the GitHub social preview (1280x640) and the square LinkedIn image (1200x1200)
# in docs/branding/, made from the app icon (native/data/omateams.svg) and a chat screenshot taken for
# them: a 960-point window at 2x (screenshots.sh at scale 1), so a banner shows the window near its
# real size and its text stays sharp. Tokyo Night colors, to go with the icon's blues; the Nerd Font
# the desktop uses.
set -euo pipefail
here=$(cd "$(dirname "$0")" && pwd)
repo=$(dirname "$here")
brand=$repo/docs/branding
icon=$repo/native/data/omateams.svg
bold=$(fc-match -f '%{file}' 'JetBrainsMono Nerd Font:bold')
regular=$(fc-match -f '%{file}' 'JetBrainsMono Nerd Font')
tmp=$(mktemp -d)
trap 'rm -r "$tmp"' EXIT
OMATEAMS_SHOWCASE_SCALE=1 "$here/screenshots.sh" "$tmp" banner-chat:default:0:7 > /dev/null
shot=$tmp/banner-chat.png
[ -f "$shot" ] || { echo "no chat screenshot for the banners"; exit 1; }

bg1='#16161e' bg2='#1f2335' text='#c0caf5' dim='#a9b1d6' faint='#565f89' sky='#7dcfff' blue='#7aa2f7' panel='#24283b' line='#3b4261'

# A screenshot WIDTH px wide with rounded corners, a thin edge and a soft shadow.
framed() { # framed WIDTH OUT
    local w=$1 out=$2
    magick "$shot" -resize "${w}x" "$tmp/s.png"
    local h; h=$(magick identify -format '%h' "$tmp/s.png")
    magick -size "${w}x${h}" xc:none -fill white -draw "roundrectangle 0,0 $((w - 1)),$((h - 1)) 18,18" "$tmp/mask.png"
    magick "$tmp/s.png" "$tmp/mask.png" -alpha off -compose CopyOpacity -composite \
        -fill none -stroke "$line" -strokewidth 2 -draw "roundrectangle 1,1 $((w - 2)),$((h - 2)) 18,18" "$tmp/r.png"
    magick "$tmp/r.png" \( +clone -background black -shadow 60x18+0+12 \) +swap -background none -layers merge +repage "$out"
}

# --- GitHub social preview, 1280x640 ---------------------------------------------------------
magick -background none -density 600 "$icon" -resize 128x128 "$tmp/icon128.png"
framed 760 "$tmp/shot-wide.png"
magick -size 1280x640 gradient:"$bg1-$bg2" -rotate 0 \
    "$tmp/shot-wide.png" -gravity northwest -geometry +560+150 -composite \
    "$tmp/icon128.png" -geometry +72+104 -composite \
    -fill "$text" -font "$bold" -pointsize 76 -annotate +70+258 'OmaTeams' \
    -fill "$dim" -font "$regular" -pointsize 27 -annotate +74+366 'Native Microsoft Teams' -annotate +74+402 'client for Omarchy' \
    -fill "$sky" -pointsize 21 -annotate +74+468 'Qt Quick · no browser engine' -annotate +74+498 'a tenth of the memory' \
    -strip "$brand/social-preview.png"

# --- LinkedIn, 1200x1200 ---------------------------------------------------------------------------
magick -background none -density 600 "$icon" -resize 150x150 "$tmp/icon150.png"
framed 1060 "$tmp/shot-square.png"
args=(-size 1200x1200 gradient:"$bg1-$bg2"
      "$tmp/icon150.png" -gravity northwest -geometry +70+64 -composite
      -fill "$text" -font "$bold" -pointsize 104 -annotate +250+52 'OmaTeams'
      -fill "$dim" -font "$regular" -pointsize 30 -annotate +256+184 'A native Microsoft Teams client for Omarchy'
      "$tmp/shot-square.png" -geometry +56+278 -composite)
x=70
for feature in 'Native|Qt 6 and Qt Quick' 'Light|a tenth the memory' 'Calls|audio and video' 'Omarchy|follows your theme'; do
    title=${feature%%|*} caption=${feature#*|}
    args+=(-fill "$panel" -stroke "$line" -strokewidth 2 -draw "roundrectangle $x,930 $((x + 250)),1050 16,16" -stroke none
           -fill "$sky" -font "$bold" -pointsize 38 -gravity northwest -annotate "+$((x + 22))+946" "$title"
           -fill "$dim" -font "$regular" -pointsize 17 -annotate "+$((x + 22))+1004" "$caption")
    x=$((x + 270))
done
args+=(-fill "$faint" -font "$regular" -pointsize 22 -gravity south -annotate +0+70 'Chats · channels · calls · calendar · in the live Omarchy theme' -strip "$brand/linkedin.png")
magick "${args[@]}"
echo "$brand/social-preview.png"
echo "$brand/linkedin.png"
