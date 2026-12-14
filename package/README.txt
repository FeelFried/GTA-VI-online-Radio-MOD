=================
GTA6 CUSTOM RADIO
=================

Your own radio station on GTA VI's radio wheel (PC, game version 1.0.2.1, VISE).

THIS BUILD PLAYS INTERNET RADIO ONLY: Custom's sources are the stations in radio_stations.txt.
Local Music (the music folder), Spotify, Apple Music and YouTube links are not used, and the
sections about them below don't apply.

GTA6 Custom Radio adds a Custom station to the radio wheel. On it you can play your own music
(MP3, FLAC, WAV, OGG), internet radio stations, YouTube / YouTube Music playlists, or Spotify (desktop app or web player)
while you drive. Custom has its own name on the wheel. By default it uses the game's own
sound engine, so it sounds like a car radio, and speakers in the world can play it too.

CREDITS
-------

This mod is a PC/VISE port of GTA6-FM by mastersword64, originally a PS5 mod:
https://github.com/mastersword64/GTA6-FM

It's built on his work: the idea, the radio-wheel approach and the music player design all come
from GTA6-FM. The audio decoders (dr_mp3, dr_flac,
dr_wav by David Reid, stb_vorbis by Sean Barrett) come with his project.
It runs on VISE by letilav0: https://github.com/letilav0/VISE

REQUIREMENTS
------------

- GTA VI 1.0.2.1 on a PC runner that VISE supports (Larp / CNF-Larp, LARPSLOP, VIctory,
  ReVIctory, Vesper)
- VISE installed: xinput1_4.dll, vise_core.dll and a plugins folder next to your runner .exe

INSTALL
-------

1. Copy the plugins folder from this zip into the folder that holds your runner .exe
   (for Larp that's Larp\bin\). It merges with the plugins folder that's already there.
   You should end up with:

   <runner folder>\plugins\gta6-custom-radio.asi
   <runner folder>\plugins\gta6-custom-radio\radio.ini
   <runner folder>\plugins\gta6-custom-radio\custom-index.lsix
   <runner folder>\plugins\gta6-custom-radio\dj-index.lsix
   <runner folder>\plugins\gta6-custom-radio\music\

2. Put your music in plugins\gta6-custom-radio\music\. Sub-folders are fine.
3. Start the game, get in a car, open the radio wheel and pick the new station.

Updating: replace gta6-custom-radio.asi and copy custom-index.lsix and dj-index.lsix
to plugins\gta6-custom-radio\ next to radio.ini. Keep your settings, music, radio stations and YouTube links.
New settings are appended to your radio.ini automatically.

Coming from the earlier test version (gta6-fm.asi): delete plugins\gta6-fm.asi. The first
time the game starts, your plugins\gta6-fm folder (settings and music) is moved to
plugins\gta6-custom-radio automatically. The mod stays off while the old gta6-fm.asi is still there.

Uninstalling: delete plugins\gta6-custom-radio.asi and the plugins\gta6-custom-radio folder. The mod doesn't change
any game files or saves; everything happens in memory while the game runs.

HOW TO USE
----------

- Pick Custom on the radio wheel in any car to hear your music. Pick another station to switch back.
- Custom pauses when you pause the game or switch away from the game window, and resumes where
  it left off.
- Custom stays on while the car's radio does. If a normal exit turns the radio off, double-tap
  the exit button to leave the engine and radio running.
- Nearby speakers and other world radios tuned to Custom can play your music too.
- Turning the car radio off silences Custom too, and its buttons stop working until the radio is
  on again.
- After you load a save, the game usually puts your car back on Custom by itself. If it doesn't,
  pick Custom on the wheel again.

Controls (defaults)
~~~~~~~~~~~~~~~~~~~

  Action                                                    Controller             Keyboard
  -------------------------------------------------------   --------------------   --------
  Next song                                                 RB + A                 End
  Previous song (restarts the song if more than 3 s in)     RB + B                 Home
  Pause / play                                              RB + X                 Pause
  Scrub forward / back                                      Hold D-pad Left,       (not set)
                                                            then RT / LT
  Volume up / down, with the radio wheel open               Y / B
  Next music source, with the radio wheel open on Custom    X                      Page Down
                                                                                   (Page Up =
                                                                                   previous)
  Custom volume up / down                                   (not set)              ] / [
  Custom on / off without the wheel                         (not set)              F8

The song, pause and scrub buttons work with Custom in the car or at a nearby speaker
using game audio. DualSense, DualSense Edge and DualShock 4 work directly without DSX
or DS4Windows. In the table above, RB/LB = R1/L1, A/B/X/Y = Cross/Circle/Square/Triangle,
and RT/LT = R2/L2. On-screen prompts follow your controller (see button_names).

Scrubbing: hold D-pad Left, then press RT to go forward or LT to go back. A half press moves
1 second at a time, for precise seeking; a full press moves 5 seconds at a time. Keep the trigger
held to keep moving.

Volume on the radio wheel: while the radio wheel is open, Y turns the volume up and B turns it
down, 5 at a time (hold to keep going). It works on every station:

- On Custom it changes Custom's volume.
- On any game station it changes the volume of the game's radio stations, separately from the
  game's own Media volume setting (TV and other sounds aren't affected).

Volume uses Y / B because A on the radio wheel is the game's own "Turn Off" button. Both volumes
go back to their starting values (volume and game_radio_volume) when the game restarts.

Music sources: Custom can play from several sources: Local Music (your files), Spotify, one
source for each internet radio station and one for each YouTube link. With the radio wheel open on Custom, press X to go to the next one;
the source's name shows on screen for a moment. Custom remembers the source you used last, so
picking Custom on the wheel (or starting the game) goes straight back to it.

On the radio wheel
~~~~~~~~~~~~~~~~~~

- Song title and artist: shown under the station name while Custom plays, and they change as soon
  as the song changes.
- Progress bar: an orange bar under the song info, with your place in the song on the left and the
  song's length on the right, and LT / RT at its ends as a reminder of the scrub buttons. It moves as the song plays and when you scrub. It only shows while
  the radio wheel is open on Custom.
- Volume bar: a vertical bar under the progress bar shows the volume while you change it with
  Y / B, and fades away after a couple of seconds.
- Controls: a small box in the bottom-left corner lists the controller buttons while the radio
  wheel is open: on Custom, its own controls; on the game's stations, the volume buttons. It
  follows your radio.ini, so a button you change or turn off changes there too (show_controls=0
  hides it).

The progress bar, volume bar and controls box are drawn inside the game through VISE's overlay, so they also show
up in recordings and clips. That needs enable_overlay = true in vise.ini (VISE leaves it off unless you turn it on). Without
it, the mod draws them in a small see-through window over the game instead; then the game has to
run borderless or windowed, and the bars won't show in recordings.

Through the game's own sound
~~~~~~~~~~~~~~~~~~~~~~~~~~~~

With game_sound=1 (the default) the game plays Custom like its own stations and the mod puts your
music in place of its songs. So Custom sounds like a real car radio: inside the car, muffled from
outside, from the car's direction, fading with distance and through walls, at the game's radio volume.
That works the same for your files, YouTube and Spotify. It needs custom-index.lsix next to
radio.ini (it comes in the zip). Without it, or with game_sound=0, the mod plays Custom itself as
before.

- Speakers in the world (portable speakers, stereos, parked cars): tune one to Custom and it plays
  your music. Its menu shows Custom's song, artist and logo, the progress bar and the controls box, and
  the song, pause and scrub controls work there too. Use the configured source button (Square / X
  by default) while the menu shows Custom, or Page Down / Page Up. A speaker more than 40 m away
  doesn't keep your music running.
- No DJ, ads or talk: Custom plays songs only, and the DJ's lines over song intros and endings are
  silenced by matching the DJ's recordings (dj-index.lsix). The silencer doesn't target dialogue or
  phone calls; see KNOWN LIMITATIONS for the shared Back Country recordings.

Your music
~~~~~~~~~~

Custom plays the music files in plugins\gta6-custom-radio\music\ (MP3, FLAC, WAV, OGG).
Sub-folders are scanned too. Restart the game after adding music, because the folder is read at startup.

Song names come from the files' own tags (ID3 in MP3, Vorbis comments in FLAC and OGG, INFO or ID3
in WAV) and show as "Artist - Title". A file without tags shows its file name instead. The song
playing on Custom is shown on the radio wheel under the station name, on the wheel's own title and
artist lines like the game's stations (see song_lines), and written to radio.log.

Internet radio
~~~~~~~~~~~~~~

1. Start the game once; the mod creates plugins\gta6-custom-radio\radio_stations.txt.
2. Put your stations in it, one per line, as a name, = and the stream link:
   Dorognoe Radio=https://dorognoe.hostingradio.ru:8000/dorognoe?142a727a
   (a link alone works too; the source is then called "Radio 1", "Radio 2", ...).
3. Save it. Each station becomes a music source on Custom. The file is watched while the game
   runs: saving it again adds, changes or removes stations within a couple of seconds, no
   restart needed.

Use the station's direct stream link (Icecast / Shoutcast, http or https, any port), or a .m3u,
.pls or .m3u8 playlist link.

- MP3 streams play straight away, with nothing to download.
- AAC / AAC+, OGG Vorbis / Opus, FLAC and HLS (.m3u8) streams are decoded by ffmpeg. The first
  time such a station plays, the mod downloads ffmpeg alone (about 100 MB, once) into
  plugins\gta6-custom-radio\tools. If you use YouTube, it's already there.
- The song title the station sends shows on the wheel. Titles in an old code page (common on
  Russian stations) are converted; set stream_codepage if they still look wrong.
- Name and logo per station: while a station plays, Custom is named after it on the wheel. Give
  it a logo by adding | and a picture (same folder; PNG, JPG, ...; square, best 256x256) after
  the link:  Dorognoe Radio=https://...dorognoe?142a727a | dorognoe.png
  The game loads Custom's logo only once per start. To make up for it, VISE's overlay
  (enable_overlay = true in vise.ini) draws the playing station's logo over Custom's tile while
  the wheel shows Custom (logo_overlay). Adjust logo_x, logo_y and logo_size if it doesn't sit
  exactly on the tile. radio_names=0 keeps Custom's own name and logo.
- Loudness: every station is brought to the same, normal music level (radio_level);
  radio_boost makes radio louder or quieter on top. Custom's own volume (volume, or Y / B on the
  wheel) still applies; 35, the default, is quite low.
- Playlists: a line with just a .m3u, .m3u8 or .pls file (same folder, or a full path) adds
  every station in it, named as in the playlist. tvg-logo="name.png" pointing to a picture in
  the folder gives that station a logo. A playlist link on a Name= line plays its first stream.
- Switching stations in game: while a radio station plays, the next / previous song buttons
  (RB + A / RB + B, End / Home) go to the next / previous radio station, skipping your other
  sources. The source button (X on the wheel, Page Down / Page Up) steps through every source.
- A live station can't be scrubbed and has no length, so the progress bar stays hidden. If the stream drops, the mod reconnects.

YouTube and YouTube Music
~~~~~~~~~~~~~~~~~~~~~~~~~

1. Start the game once; the mod creates plugins\gta6-custom-radio\youtube.txt.
2. Put your links in it, one per line: playlists, albums or single videos, from YouTube or
   YouTube Music. You can put a name before a link:
   Chill Mix=https://music.youtube.com/playlist?list=...
3. Restart the game. Each link becomes a music source on Custom.

The first time, the mod downloads the free tools it needs to play YouTube (about 150 MB, once)
into plugins\gta6-custom-radio\tools: yt-dlp (github.com/yt-dlp/yt-dlp), deno
(github.com/denoland/deno) and ffmpeg (github.com/yt-dlp/FFmpeg-Builds), all from their official
GitHub releases. radio.log shows the progress. yt-dlp updates itself at each start, because
YouTube changes often.

Everything works as with your own files: song title and artist on the wheel, the progress bar,
scrubbing, next / previous and shuffle. A song that hasn't played before takes a few seconds to
start; after it plays it's kept in plugins\gta6-custom-radio\cache (up to 2 GB, see
youtube_cache_mb), so it starts instantly next time. The mod also saves the next song ahead. Your
music folder is never touched.

Playing YouTube this way uses yt-dlp, which YouTube's terms of service don't allow. Use it at
your own risk, and only with music you're allowed to listen to.

Spotify
~~~~~~~

Pick the Spotify source on Custom and the mod controls Spotify for you: play / pause, next /
previous, scrubbing, the song title and artist and the progress bar on the wheel, volume, and the
fade when you get out of the car. It works with the Spotify desktop app and the web player
(open.spotify.com) in your browser. No login or Premium is needed; Spotify just has to be open.
If no player is open when you pick the source, the mod starts the desktop app.

With the desktop app and game_sound=1, the mod can play Spotify through the game. This needs
Windows process loopback support (documented minimum build 20348). The app's direct output is
turned down during capture. Automatic leveling and spotify_boost adjust the in-game level.
Use game_sound=0 for direct playback if capture is unavailable or you're using the web player.

Starting the game no longer pauses Spotify just because it was the last source. A pause you
make in Spotify while Custom is playing is respected. Leaving the source returns its mixer
volume to full; the mod also tries to reset the desktop app's volume as the game closes.

- Web player: Windows sets volume per app, so with the web player Y / B and the fade change your
  whole browser's volume, not just the Spotify tab. Windows also only says which browser is
  playing, not which tab, so keep other tabs quiet (or use spotify_player=app).
- Scrubbing works when the player allows it; if it doesn't, radio.log says so.
- It needs Windows' media controls: when Spotify plays, the media box with the song should appear
  in quick settings. If it doesn't, see TROUBLESHOOTING.

Your own logo
-------------

Custom can show your own picture on the radio wheel instead of a borrowed logo:

1. Pick a picture: square works best (ideally 256x256). PNG, JPG, BMP, GIF and TIFF all work;
   other sizes are resized automatically, and a non-square picture is stretched.
2. Name it logo.png (for a JPG, rename it to logo.png anyway, or set custom_logo=logo.jpg in
   radio.ini).
3. Put it in the mod's folder, next to radio.ini:
      <runner folder>\plugins\gta6-custom-radio\logo.png
4. Restart the game. The logo is read once when the game starts, so changing it needs a restart.

To go back to the normal logo, delete logo.png (or set custom_logo= to empty). No game files are
changed. If the logo can't be applied, radio.log says why (lines starting with logo:) and Custom
shows the Thrillbilly Mud Club Radio logo.

PlayStation button names
------------------------

The controls box and the scrub hints can show PlayStation buttons (Cross, Circle, Square,
Triangle, L1/R1, L2/R2) instead of Xbox ones (A, B, X, Y, LB/RB, LT/RT).

- Automatic (default): a DualSense, DualSense Edge or DualShock 4 that the mod reads directly
  shows PlayStation names; an Xbox-style controller shows Xbox names.
- Always PlayStation, for example when DSX or DS4Windows makes your controller look like an
  Xbox one:
    1. Open plugins\gta6-custom-radio\radio.ini in Notepad.
    2. Find the line button_names=auto and change it to button_names=playstation
    3. Save the file and restart the game.
- Always Xbox: button_names=xbox

Larp users: VISE comes with vise-mnk.asi, which adds a virtual Xbox controller for mouse and
keyboard. Larp has its own mouse-and-keyboard controls, so rename plugins\vise-mnk.asi to
vise-mnk.asi.off (see TROUBLESHOOTING). The mod reads your DualSense either way.

The buttons themselves stay the same, only their names change: Cross = A, Circle = B,
Square = X, Triangle = Y, L1/R1 = LB/RB, L2/R2 = LT/RT. You can also write the PlayStation names
when you change buttons in radio.ini, for example pad_next_track=R1+CROSS.

SETTINGS (PLUGINS\GTA6-CUSTOM-RADIO\RADIO.INI)
------------------------------------

Settings are read when the game starts, so restart the game after editing. Lines starting
with ; are comments.

General
~~~~~~~

  mode   (default: wheel)
      wheel: Custom is a station on the radio wheel. hotkey: no wheel entry, switch Custom
      on/off with the toggle key/button. radio_off: Custom plays whenever the radio wheel is
      set to OFF.

  station_name   (default: Custom)
      The name shown on the radio wheel.

  station_icon   (default: 0)
      Logo on the wheel. 0 = default, 1-22 = use the logo of that wheel station (copied,
      that station keeps its own). The numbers follow the game's internal station order, so
      try a few. -1 = the logo of Thrillbilly Mud Club Radio, a hidden station that is not on
      the wheel. A logo.png in this folder replaces station_icon (see custom_logo).

  custom_logo   (default: logo.png)
      Your own logo for Custom: a picture with this name in plugins\gta6-custom-radio\.
      Square, ideally 256x256 (PNG, JPG, BMP, GIF, TIFF; other sizes are resized). If the
      file is there, Custom shows it; restart the game after changing it. Empty = off.

  volume   (default: 35)
      Starting volume, 0-100.

  shuffle   (default: 1)
      1 = play Local Music in random order (each song once before any repeats), 0 = folder
      order.

  pause_when_unfocused   (default: 1)
      1 = pause when you switch away from the game window.

  play_outside_car   (default: 1)
      1 = Custom stays on after you get out of the car and fades with distance.

  outside_range   (default: 35)
      How far away (metres) Custom can still be heard from the car.

  outside_volume   (default: 0.7)
      Volume just outside the car, 0-1.

  show_controls   (default: 1)
      1 = show the controls box while the radio wheel or a speaker menu on Custom is open.

  button_names   (default: auto)
      auto follows the controller in use; playstation and xbox force those button names.

  game_sound   (default: 1)
      In wheel mode, 1 uses the game's sound engine and needs custom-index.lsix.
      0 uses the mod's own player, including the outside-car and spatial settings.

  decoder_redirect   (default: 0)
      1 if, with game_sound=1, Custom plays the game's own song instead of yours on your runner
      (radio.log says "written over"): the game's decoder then can't write over your music.

  music_boost   (default: 6)
      Extra loudness in dB for Custom through the game's sound (game_sound=1). A limiter
      keeps loud songs from distorting. 0 = none.

  world_genre   (default: any)
      With game_sound=1, passing cars and world radios (shops, bars, parked cars) play Custom
      too. any = whatever their taste, world_share percent of the time. A genre (for example
      modern_hip_hop) = only those whose taste suits it. none = never. The genres are listed
      in radio.ini.

  world_share   (default: 10)
      With world_genre=any, percent of the stations picked for cars and places that become
      Custom (0-100). Places and cars set to one fixed station keep it.

  play_from_radios, radio_range, radio_volume   (defaults: 1, 15, 0.8)
      With game_sound=0, play from world radios tuned to Custom. Range is in metres and
      radio_volume is the level next to the radio (0-1).

  spatial_sound, car_muffle   (defaults: 1, 0.5)
      With game_sound=0, add direction and muffling. car_muffle sets how muffled your
      car sounds outside (0-1).

  mute_game_radio   (default: 1)
      With game_sound=0, 1 turns down the car's own radio volume while Custom plays.

  silence_clone   (default: 1)
      With game_sound=0, 1 removes the copied station's own songs. Leave on.

  song_lines   (default: 1)
      1 = show the song title and artist on the radio wheel's own song lines (the smaller
      text under the station name), like the game's stations. Needs custom_text=1.

  show_song   (default: 1)
      1 = also put the song in Custom's name on the wheel, as wheel_text says.
      Needs custom_text=1.

  wheel_text   (default: "{station}")
      Custom's name on the wheel while a song plays. {station} = station_name, {title} and
      {artist} come from the file's tags, {song} = Artist - Title, ~n~ starts a new line.
      With song_lines=0, try "{station} | {song}" or "{station}~n~{title}~n~{artist}".

  song_max_chars   (default: 40)
      Longest title, artist or song on the wheel, in characters; longer names end in "...".
      0 = no limit.

  custom_text   (default: 1)
      1 = Custom has its own name. 0 = safe mode: Custom shows a hidden station's name
      instead (use only if the game has trouble loading).

Radio wheel
~~~~~~~~~~~

  song_bar   (default: 1)
      1 = show the progress bar under the song info while the wheel is open.

  bar_x, bar_y   (default: 0.4350, 0.2850)
      Where the progress bar starts, as a fraction of the game window (0.5 = middle).

  speaker_bar_x, speaker_bar_y   (defaults: 0.4350, 0.2800)
      Optional progress bar position for a speaker menu, as fractions of the window.

  bar_width, bar_height   (default: 0.1220, 0.0055)
      Size of the progress bar, as a fraction of the game window.

  bar_text   (default: 0.0250)
      Height of the times next to the bar, as a fraction of the window height.

  bar_color   (default: FF8C00)
      Colour of the bar, RRGGBB (or RRGGBBAA).

  wheel_volume   (default: 1)
      1 = Y / B change the volume while the radio wheel is open.

  pad_wheel_vol_up, pad_wheel_vol_down   (default: Y, B)
      The volume buttons on the wheel. Avoid A (the game's "Turn Off").

  volume_step   (default: 5)
      How much each press changes the volume.

  game_radio_volume   (default: 100)
      Starting volume of the game's radio stations, 0-100.

  vol_bar_height   (default: 0.085)
      Height of the volume bar, as a fraction of the window height.

  vol_bar_seconds   (default: 2)
      How long the volume bar stays after the last press before it fades.

Music sources, radio, YouTube and Spotify
~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~

  pad_wheel_source   (default: X)
      Next source while the radio wheel or speaker menu shows Custom (X / Square by default).

  pad_next_source, pad_prev_source   (default: empty)
      Controller combos to switch source at any time, e.g. LB+RIGHT.

  key_next_source, key_prev_source   (default: PGDN, PGUP)
      Keyboard keys to switch source.

  youtube_auto_download   (default: 1)
      1 = download yt-dlp, deno and ffmpeg when needed. 0 = put yt-dlp.exe, deno.exe and
      ffmpeg.exe in the tools folder yourself.

  youtube_auto_update   (default: 1)
      1 = update yt-dlp at each start.

  youtube_cache_mb   (default: 2048)
      Size of the YouTube song cache in MB (0 = no cache).

  radio_auto_download   (default: 1)
      1 = download ffmpeg when an internet radio station isn't MP3. 0 = put ffmpeg.exe in the
      tools folder yourself (MP3 stations play either way).

  radio_names   (default: 1)
      1 = Custom takes the playing radio station's name (and logo, if given) on the wheel.

  logo_overlay   (default: 1)
      1 = draw the playing station's logo over Custom's wheel tile (needs VISE's overlay).

  logo_x, logo_y, logo_size   (default: 0.5, 0.0837, 0.1)
      Centre and height of Custom's tile, as fractions of the game picture.

  radio_level   (default: 1)
      1 = bring every internet radio station to the same, normal music level.

  radio_boost   (default: 0)
      Extra loudness for internet radio in dB (6 = louder, -3 = quieter).

  stream_codepage   (default: 0)
      Code page of station song titles that aren't UTF-8. 0 = guess (Cyrillic 1251 or Western
      1252), or a Windows code page number such as 1251.

  spotify   (default: 1)
      1 = add the Spotify source.

  spotify_player   (default: auto)
      auto = the desktop app if it's open, else a browser. app or browser to use only one.

  spotify_launch   (default: 1)
      1 = start the Spotify app when you pick the source and no player is open.

  spotify_boost   (default: 0)
      Extra loudness in dB on top of automatic leveling for Spotify desktop in game-audio mode.

Scrubbing
~~~~~~~~~

  pad_scrub_hold   (default: LEFT)
      Button to hold while pressing RT / LT to scrub.

  scrub_step_seconds   (default: 5)
      Seconds per step at full trigger press (a half press is always 1 second).

  key_scrub_fwd, key_scrub_back   (default: empty)
      Keyboard keys for scrubbing (held keys repeat), e.g. 0x27 / 0x25 for the arrow keys.

Keyboard
~~~~~~~~

Values: F1-F12, PGUP, PGDN, HOME, END, INSERT, DELETE, PAUSE, NUMPLUS, NUMMINUS,
a letter or digit, [ ] - = ,, or a key code like 0x77. Leave empty to turn a key off.

  Setting          Default   Action
  --------------   -------   ------
  key_next_track   END       Next song
  key_prev_track   HOME      Previous song
  key_pause        PAUSE     Pause / play
  key_vol_up       ]         Volume up
  key_vol_down     [         Volume down
  key_shuffle      (empty)   Shuffle on / off
  key_toggle       F8        Custom on / off (mainly for hotkey mode)

Controller (Xbox and PlayStation)
~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~

Buttons are joined with +: RB LB A B X Y UP DOWN LEFT RIGHT BACK START LS RS, or
PlayStation names R1 L1 CROSS CIRCLE SQUARE TRIANGLE OPTIONS CREATE SHARE L3 R3.
Examples: RB+A, R1+CROSS. Leave empty to turn a button combo off.

  Setting          Default   Action
  --------------   -------   ------
  pad_next_track   RB+A      Next song
  pad_prev_track   RB+B      Previous song
  pad_pause        RB+X      Pause / play
  pad_vol_up       (empty)   Volume up
  pad_vol_down     (empty)   Volume down
  pad_shuffle      (empty)   Shuffle on / off
  pad_toggle       (empty)   Custom on / off (mainly for hotkey mode)

FILES THE MOD WRITES
--------------------

- plugins\gta6-custom-radio\radio.log: what the mod did this session (also mirrored into VISE's vise.log).
  Include it when reporting a problem.
- plugins\gta6-custom-radio\state.ini: remembers whether your last station was Custom, and
  Custom's last music source. Safe to delete.
- plugins\gta6-custom-radio\radio_stations.txt: your internet radio stations.
- plugins\gta6-custom-radio\youtube.txt: your YouTube links.
- plugins\gta6-custom-radio\tools\: yt-dlp, deno and ffmpeg (only if you use YouTube; ffmpeg
  alone for radio stations that aren't MP3).
- plugins\gta6-custom-radio\cache\: YouTube songs kept after they play. Safe to delete at any time.

KNOWN LIMITATIONS
-----------------

- If a real Back Country radio near you plays the very same song as Custom at the same time, the two can
  occasionally swap (that radio plays your music, Custom the original song) until the song ends.
- A real Back Country radio right next to Custom loses its DJ lines while Custom plays near you (Custom's
  DJ is Back Country's DJ: the same recordings).
- The first fraction of a second of some Custom songs can be the game's original song, before the mod
  recognizes it.
- The Spotify web player isn't captured. Set game_sound=0 for direct browser playback.
- At speakers, Custom follows the game's own radio volume (low / medium / high); Custom's volume applies
  on top.
- custom-index.lsix and dj-index.lsix are made for GTA VI 1.0.2.1.

TROUBLESHOOTING
---------------

- Larp: controller buttons or mouse and keyboard act strangely: rename plugins\vise-mnk.asi
  to vise-mnk.asi.off and restart the game. vise-mnk comes bundled with VISE and turns the
  keyboard into a virtual Xbox controller, but Larp already has its own mouse-and-keyboard
  controls (F10 -> Controls), so the game gets both at once. Updating VISE may put the file
  back; rename it again if so.
- Custom isn't on the wheel: get out of the car and back in. Check radio.log for lines starting with wheel:.
- The game stays on a black screen while loading: set custom_text=0 in radio.ini.
- No music: make sure music\ has supported files (the first line of radio.log says how many were found).
- A song plays under your music: with game_sound=1, check that the indexes match your game
  version. With game_sound=0, check that silence_clone=1.
- The progress bar doesn't show: check that vise.ini has enable_overlay = true. If it shows in
  the wrong place, move it with bar_x and bar_y.
- A radio station doesn't play: read the lines starting with custom-radio: and radio: in
  radio.log. Check that the link plays in a browser or VLC; some stations only allow listeners
  from their own country.
- YouTube doesn't play: read the lines starting with youtube: in radio.log. Downloading the tools
  needs an internet connection the first time; if a song can't be found, yt-dlp may need an
  update (keep youtube_auto_update=1).
- Spotify isn't picked up (radio.log says 0x80070422, or no media box appears in quick settings
  when Spotify plays): Windows' Now Playing Session Manager service (NPSMSvc) is disabled, often
  by a "debloat" tool. In an administrator Command Prompt run
    reg add "HKLM\SYSTEM\CurrentControlSet\Services\NPSMSvc" /v Start /t REG_DWORD /d 3 /f
  and the same for the per-user copy named in radio.log (NPSMSvc_ followed by letters and
  numbers), then restart the PC. 3 is Windows' normal setting (Manual).
- Saves: with the mod installed, a save made on Custom usually loads back onto Custom; if not, pick
  it on the wheel. Without the mod, the game most likely just picks a normal station for that car.
  To be safe, switch to a normal station before saving.

TECHNICAL NOTES
---------------

- No game files are modified. The mod runs entirely in memory through VISE.
- The mod hooks the game's text, station and radio UI functions. Game-audio mode also replaces
  matching decoded radio audio and tracks nearby radio objects.
- The progress and volume bars are drawn through VISE's in-game overlay. VISE hands that overlay
  to the first plugin by file name that asks for it, which is this one; the mod passes it straight
  on, so other plugins that draw with it (for example speedometer.asi) and .luau scripts keep
  working. Without the overlay it falls back to its own click-through window on top of the game.
- Spotify is controlled through Windows' media controls. When the game runner doesn't allow those
  inside the game, the mod runs that part in a small helper (rundll32 with the plugin file) that
  ends with the game.
- Internet radio: MP3 streams are decoded inside the plugin; other formats are piped through
  ffmpeg (song titles still come from the station's ICY metadata).
- YouTube: yt-dlp finds each song's audio, ffmpeg decodes it, and the mod plays it like your own
  files. The tools are downloaded from their official releases, not shipped with the mod.
- Custom is a copy of a station in the mod's own memory. Game-audio mode keeps the copy's songs
  and replaces their output; the mod's own player can remove the songs instead.
- Built for GTA VI 1.0.2.1 only. If the game functions aren't where the mod expects, it turns those
  parts off and says so in radio.log.
