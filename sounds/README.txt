The game's sounds. Each one here plays in place of the sound the game would otherwise make itself; take a
file away and the game's own sound comes back. To use a sound of your own, put a file of the same name here.

SHORT SOUNDS (.wav, 16-bit PCM, mono or stereo, any sample rate)
  typewriter.wav   you sign a report for Centre
  teleprinter.wav  a cable comes in
  morse.wav        a message comes in, for an illegal (by radio)
  phone.wav        a decision is waiting
  static.wav       a decision in the street, under surveillance
  stamp.wav        a big moment is stamped
  footsteps.wav    you set off on foot on the city map
  car.wav          you set off by car or taxi
  chime.wav        a day ends: the clock tower (none here: the game makes it)
  numbers.wav      a day ends, for an illegal: the numbers station (none here: the game makes it)
  knock.wav        a meeting at a safe flat: the knock at the door (none here: the game makes it)
  cipher.wav       the Centre screen opened with traffic waiting: the cipher machine (none here: the game makes it)
  page.wav         you turn to another screen
  click.wav        a button

BACKGROUND (.mp3 or .wav, looped quietly under everything)
  amb_london, amb_vienna, amb_delhi, amb_washington, amb_berlin, amb_bonn, amb_moscow
                   the city outside, at the desk
  amb_london_rain, amb_vienna_rain ... amb_moscow_rain
                   the same in rain or snow
  amb_park, amb_park_2, amb_park_3
                   at a meeting, or standing on the city map, at a site in a park or a garden
  amb_cafe, amb_cafe_2
                   the same, at a café, a restaurant, a bar or a hotel
  amb_radio        an illegal, on the Centre screen: the traffic comes by radio
  desk_typing      over the city: while you write a report to Centre
  desk_pencil      over the city: at the case board
  mood_tense       music that reacts: while a team is on you (made in code if missing; .mp3 or .wav)
  mood_climax      music that reacts: at a drop or a pass, or an operation near its end

Settings: sound on or off and its volume; the clicks; the background on or off and its volume.
tools/make_sounds.sh in the source shows how these were cut and levelled from the original recordings.
