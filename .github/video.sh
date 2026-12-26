#!/bin/bash
# Makes the video of the project, the short cut of the guided tour, on computers without a graphics card.
# Called by workflows/video.yml in the folder of the program:
#   video.sh part N COUNT    records part N of COUNT equal ones, from 0 on: part_NN.mp4;
#                            part 0 also saves the sound of the whole video: sound.wav
#   video.sh join            makes SeaTrain.mp4 and SeaTrain-small.mp4 of the parts and the sound
#   video.sh describe FILE   prints numbers to compare two recordings
set -euo pipefail

FPS=60
# Players take the colours of a large picture for BT.709, so they are converted to that.
COLOURS=(-pix_fmt yuv420p -colorspace bt709 -color_primaries bt709 -color_trc bt709)

fail() {
    echo "$1"
    exit 1
}

record() {
    LP_NUM_THREADS=1 xvfb-run -a -s "-screen 0 1920x1200x24" ./SeaTrain --tour --cut short --fps $FPS --size 1920 1080 --record "$@"
}

# Asked for a picture behind the end, the program says "there are only the pictures 0 to 9611".
count_pictures() {
    local last
    last=$( (record nowhere --frames 999999 999999 2>&1 || true) | grep -oE 'pictures 0 to [0-9]+' | grep -oE '[0-9]+$')
    echo $((last + 1))
}

part() {
    local total each first end cores share from
    total=$(count_pictures)
    each=$(((total + $2 - 1) / $2))
    first=$(($1 * each))
    end=$((first + each < total ? first + each : total))
    cores=$(nproc)
    share=$(((end - first + cores - 1) / cores))
    echo "pictures $first to $((end - 1)) of $total, $share for each of $cores cores"
    rm -rf pictures && mkdir pictures
    # One process for each core is faster than one that uses all of them.
    for ((from = first; from < end; from += share)); do
        echo "$from $((from + share < end ? from + share - 1 : end - 1))"
    done | xargs -P "$cores" -L 1 "$0" record_range
    [ "$(find pictures -name '*.jpg' | wc -l)" = $((end - first)) ] || fail "some pictures are missing"
    [ "$1" != 0 ] || mv pictures/sound.wav . # by the process with picture 0
    ffmpeg -y -hide_banner -loglevel warning -framerate $FPS -start_number "$first" -i pictures/%06d.jpg \
        -vf scale=out_color_matrix=bt709:out_range=tv -c:v libx264 -preset slow -crf 18 "${COLOURS[@]}" "$(printf 'part_%02d.mp4' "$1")"
}

record_range() {
    record pictures --frames "$1" "$2" > "range_$1.log" 2>&1 || { tr '\r' '\n' < "range_$1.log" | tail -n 5; exit 1; }
}

join() {
    local total
    total=$(count_pictures)
    printf "file '%s'\n" part_*.mp4 > parts.txt
    ffmpeg -y -hide_banner -loglevel warning -f concat -i parts.txt -i sound.wav -c:v copy -c:a aac -b:a 192k -movflags +faststart SeaTrain.mp4
    [ "$(ffprobe -v error -select_streams v -count_packets -show_entries stream=nb_read_packets -of csv=p=0 SeaTrain.mp4)" = "$total" ] ||
        fail "the video does not have $total pictures"
    small "$((total / FPS))"
    ls -l SeaTrain.mp4 SeaTrain-small.mp4
    describe SeaTrain-small.mp4
}

# SeaTrain-small.mp4 of SeaTrain.mp4, which lasts $1 seconds. Many pages take files of up to 100 MB,
# so the first pass finds out how to share out 95 MB (8000 kbit each, less the sound).
small() {
    local video=(-r 30 -c:v libx264 -preset slow -b:v "$(((95 * 8000 - 192 * $1) / $1))k" "${COLOURS[@]}")
    ffmpeg -y -hide_banner -loglevel warning -i SeaTrain.mp4 "${video[@]}" -pass 1 -an -f null /dev/null
    ffmpeg -y -hide_banner -loglevel warning -i SeaTrain.mp4 "${video[@]}" -pass 2 -c:a copy -movflags +faststart SeaTrain-small.mp4
}

# Two recordings of the same tour agree in these numbers. A part that went wrong would stand out.
describe() {
    echo "brightness of each second:"
    ffmpeg -hide_banner -loglevel error -i "$1" -vf "fps=1,scale=160:90,signalstats,metadata=print:key=lavfi.signalstats.YAVG:file=-" -f null - |
        grep -oE 'YAVG=[0-9]+' | cut -d= -f2 | paste -sd' '
    echo "sound:"
    ffmpeg -hide_banner -nostats -i "$1" -vn -af ebur128=peak=true -f null - 2>&1 | tail -n 13 | grep -E 'I:|LRA:|Peak:'
}

case $1 in
part | record_range | describe) "$@" ;;
join) join ;;
*) exit 2 ;;
esac
