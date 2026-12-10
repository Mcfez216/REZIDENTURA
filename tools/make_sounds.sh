#!/bin/sh
# Turn the raw recordings in $1 into the game's sounds in $2.
set -e
IN="$1"; OUT="$2"; mkdir -p "$OUT"
FF="ffmpeg -hide_banner -loglevel error -y"
# short cues: trim, fade, level. args: src dst start len I fadeout
cue() { m=$(ffmpeg -hide_banner -ss "$3" -t "$4" -i "$IN/$1" -af volumedetect -f null - 2>&1 | sed -n 's/.*max_volume: \(-*[0-9.]*\) dB/\1/p')
  $FF -ss "$3" -t "$4" -i "$IN/$1" -af "afade=t=in:d=0.01,afade=t=out:st=$(awk "BEGIN{print $4-$6}"):d=$6,volume=$(awk "BEGIN{print $5-($m)}")dB,aresample=44100" -ac 2 -c:a pcm_s16le "$OUT/$2"; }
peak() { # very short UI sounds: normalise the peak to $3 dB
  m=$($FF -i "$IN/$1" -af volumedetect -f null - 2>&1 | sed -n 's/.*max_volume: \(-*[0-9.]*\) dB/\1/p'); [ -z "$m" ] && m=$(ffmpeg -hide_banner -i "$IN/$1" -af volumedetect -f null - 2>&1 | sed -n 's/.*max_volume: \(-*[0-9.]*\) dB/\1/p')
  $FF -i "$IN/$1" -af "silenceremove=start_periods=1:start_threshold=-50dB,volume=$(awk "BEGIN{print $3-($m)}")dB" -ac 2 -ar 44100 -c:a pcm_s16le "$OUT/$2"; }
cue typewriter.wav   typewriter.wav  0.15 3.6  -4 0.4
cue teleprinter.wav  teleprinter.wav 0    2.0  -5 0.3
cue phone.wav        phone.wav       0    3.6  -3 0.3
cue static.wav       static.wav      0    3.0  -7 0.8
cue stamp.wav        stamp.wav       0    0.6  -2 0.15
cue footsteps.wav    footsteps.wav   1.0  5.0  -4 0.8
cue car.wav          car.wav         0    5.0  -3 1.0
cue u_fbdxgfdezt-morsecode-ligthouse-255394.mp3 morse.wav 0 4.2 -6 0.3
peak click.wav click.wav -9
peak page.wav  page.wav  -6
# background loops: level quietly, then fold the last 2 s over the first 2 s so the loop has no seam
loop() { # src dst I
  $FF -i "$IN/$1" -af "loudnorm=I=$3:TP=-3:LRA=11" -ar 44100 -ac 2 -c:a pcm_s16le "$OUT/.n.wav"
  d=$(ffprobe -v error -show_entries format=duration -of csv=p=0 "$OUT/.n.wav")
  $FF -i "$OUT/.n.wav" -i "$OUT/.n.wav" -filter_complex "[0:a]atrim=start=2:end=$(awk "BEGIN{print $d-0.3}"),asetpts=PTS-STARTPTS[body];[1:a]atrim=0:2,asetpts=PTS-STARTPTS[head];[body][head]acrossfade=d=2:c1=qsin:c2=qsin" -c:a libmp3lame -b:a 128k "$OUT/$2"; rm -f "$OUT/.n.wav"; }
loop Street-Ambience.mp3   amb_london.mp3     -27
loop Street-Ambience-2.mp3 amb_vienna.mp3     -27
loop Street-Ambience-3.mp3 amb_berlin.mp3     -27
loop Street-Ambience-4.mp3 amb_washington.mp3 -27
loop Street-Ambience-5.mp3 amb_bonn.mp3       -27
loop Street-Ambience-6.mp3 amb_moscow.mp3     -27
loop freesound_community-015939_street-cafe-very-busy-motorcycle-stopping-by-56168.mp3 amb_delhi.mp3 -27
loop City-Park-Ambience.mp3   amb_park.mp3   -27
loop City-Park-Ambience-2.mp3 amb_park_2.mp3 -27
loop City-Park-Ambience-3.mp3 amb_park_3.mp3 -27
loop freesound_community-cafe-noise-32940.mp3 amb_cafe.mp3 -27
loop freesound_community-casual-cafe-restaurant-noise-73945.mp3 amb_cafe_2.mp3 -27
loop freesound_community-spy-radio-station-34545.mp3 amb_radio.mp3 -27
loop soundreality-keyboard-typing-sfx-525007.mp3 desk_typing.mp3 -30
# the pencil: skip the silent first second
$FF -ss 1.25 -i "$IN/voicebosch-pencil-scribbling-200560.mp3" -c copy "$OUT/.pencil.mp3"
cp "$OUT/.pencil.mp3" "$IN/.pencil.mp3"; loop .pencil.mp3 desk_pencil.mp3 -30; rm -f "$OUT/.pencil.mp3" "$IN/.pencil.mp3"
