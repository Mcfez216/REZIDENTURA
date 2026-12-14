#!/bin/sh
# Rain loops: src dst start len -> a seamless loop, levelled to -27 LUFS
set -e
IN="$1"; OUT="$2"; FF="ffmpeg -hide_banner -loglevel error -y"
rl() { $FF -ss "$3" -t "$4" -i "$IN/$1" -af "loudnorm=I=-27:TP=-3:LRA=11" -ar 44100 -ac 2 -c:a pcm_s16le "$OUT/.n.wav"
  d=$(ffprobe -v error -show_entries format=duration -of csv=p=0 "$OUT/.n.wav")
  $FF -i "$OUT/.n.wav" -i "$OUT/.n.wav" -filter_complex "[0:a]atrim=start=2:end=$(awk "BEGIN{print $d-0.3}"),asetpts=PTS-STARTPTS[body];[1:a]atrim=0:2,asetpts=PTS-STARTPTS[head];[body][head]acrossfade=d=2:c1=qsin:c2=qsin" -c:a libmp3lame -b:a 128k "$OUT/$2"; rm -f "$OUT/.n.wav"; }
rl sachintempini-the-rain-and-the-city-traffic-190469.mp3       amb_london_rain.mp3     20 90
rl liecio-light-rain-109591.mp3                                 amb_vienna_rain.mp3      5 90
rl freesound_community-city-rain-17985.mp3                      amb_berlin_rain.mp3     20 90
rl sspsurvival-rain-in-the-city-2-water-drops-rain-2-8978.mp3   amb_bonn_rain.mp3        5 90
rl freesound_community-city-traffic-in-the-rain-72651.mp3       amb_washington_rain.mp3  1 56
rl 42813095-heavy-rain-with-thundering-in-city-199194.mp3       amb_delhi_rain.mp3      10 90
rl freesound_community-001867_rain-on-city-deck-53170.mp3       amb_moscow_rain.mp3     30 90
