# Boom Bap Vinyl

The last plugin in the chain: **put it after your master** and the finished track plays back "off a record". Each part has its own on/off.

| Part | What a real record does | What it does here |
|---|---|---|
| **Cut (lathe)** | A cutting lathe cannot cut wide bass (it would throw the needle out) and cannot follow very loud S sounds and harsh highs | Bass below the set frequency (150 Hz default) is made mono with a steep filter on the side signal only; a stereo-linked limiter holds the part above 4.5 kHz down when it gets loud (3:1). Quiet and normal highs are not touched. Each has its own on/off. This stage comes first, because the record is cut first and played after |
| **Separation** | A groove cannot keep left and right apart, worst in the highs | Left and right leak into each other (about -25 dB at 1 kHz, -18 dB at 8 kHz by default), a touch late, so the image is narrower and slightly blurred |
| **Groove** | The stylus tip cannot trace very fast wiggles: loud bright sounds (S, hats, snares) get a soft fuzzy distortion that grows with level, and worse toward the inside of the record | Distortion from the part above ~2.2 kHz only: 2nd harmonic and difference tones that rise with level, plus a soft limit when the needle loses the groove. *Inside of record* makes it worse and duller. Bass and mids stay clean |
| **Cartridge** | Small presence peak, rounded top end | +1.2 dB around 4 kHz, top end rolls off from 14 kHz (both adjustable) |
| **Rumble & Warp** | Motor rumble; no record is flat or centred | Very low rumble that breathes once per turn; a tiny pitch and level movement once per turn (0.55 Hz at 33 rpm) |
| **Crackle** | Dust and static make *ticks*; bigger pops also kick the arm, giving a low *thump*; scratches repeat once per turn; the groove itself "fries" | Clumpy dust, pops with the low thump, scratches that come back exactly once per turn (33 or 45 rpm), frying and rustle, 4 record conditions (Mint, Played, Worn, Beat up). Lateral bumps hit both channels in phase, vertical bumps out of phase, some only one side. It reacts a little to the music. Every *Record* number is a different record |
| **Safety limiter** | - | -1 dBTP ceiling, because noise and distortion are added after the master |

A pop does **not** lower the volume of the music: it is an extra spike on top. The crackle level is fixed against full scale, like a real record: it does not follow how loud your master is, so quiet parts and dark mixes show it most and a very hot master hides it a little more. *React* only adds a small extra (loud passages kick up slightly more noise), as on a played record. 

Use it last, after Boom Bap Master. Turn the Master's own Crackle off so you don't get two layers of noise. For a real vinyl release, send the pressing plant the master *without* this plugin; the record adds all of this by itself.

Latency about 3 ms (reported to the host). About 7 % of one core.

Build: push to GitHub, open the Actions tab, download the artifact when the run is green, unzip it and copy the `.vst3` folder to `C:\Program Files\Common Files\VST3` (Windows). Tests (`Tests/VinylTest.cpp`) check every behaviour above on synthetic signals; judge the sound with your ears on a real track.
