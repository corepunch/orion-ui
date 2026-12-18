#!/bin/bash
set -euo pipefail
binary=${1:?pass the capture binary}
out=${2:?pass a new output directory}
shift 2
ffmpeg=${FFMPEG:-ffmpeg}
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
for locale in "$@"; do
  lang=${locale%-*}
  if [[ "$locale" == pt-BR ]]; then lang=pt-BR; fi
  dir="$out/$locale"
  mkdir -p "$dir"
  echo "Rendering $locale"
  "$binary" --lang "$lang" --stills "$work"
  for shot in overview edit paste browse; do
    "$ffmpeg" -loglevel error -n -i "$work/$shot.ppm" -frames:v 1 "$dir/$shot.png"
  done
  "$binary" --lang "$lang" --audio "$work/track.pcm" |
    "$ffmpeg" -loglevel error -y -f rawvideo -pix_fmt rgba -s 1920x1080 -r 30 -i pipe:0 \
      -vf 'scale=out_color_matrix=bt709,format=yuv420p,setsar=1' -an \
      -c:v libx264 -threads 4 -preset veryfast -profile:v high -level:v 4.0 \
      -color_primaries bt709 -color_trc bt709 -colorspace bt709 -g 60 \
      -b:v 10500k -minrate 10500k -maxrate 10500k -bufsize 21M \
      -x264-params 'nal-hrd=cbr:force-cfr=1' "$work/picture.mp4"
  test "$(wc -c < "$work/track.pcm")" -eq 3175200
  "$ffmpeg" -loglevel error -n -i "$work/picture.mp4" -f s16le -ar 44100 -ac 2 -i "$work/track.pcm" \
    -map 0:v -map 1:a -c:v copy -af 'afade=t=in:d=0.018,afade=t=out:st=17.25:d=0.75' \
    -c:a aac -b:a 256k -movflags +faststart "$dir/Jamsheet-$locale.mp4"
done
