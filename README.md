# Pocket vocal plugins

Five plugins for Logic Pro on Mac: four for vocals, one for the finished song.

| Plugin | Put it on | What it does |
| --- | --- | --- |
| PocketTune | Lead vocal, first | Pitch correction, moves syllables towards the beat |
| PocketMix | Lead vocal, after PocketTune | Crisp, even sound that sits in the beat |
| PocketDouble | Lead vocal, last | Adds doubles left and right, leaves the main voice untouched |
| PocketAdlib | Your ad-lib track | Fits recorded ad-libs around the lead |
| PocketMaster | Stereo Out, last | Balances the whole song and brings it to release loudness |

## Install

Needs a Mac with macOS 10.15.4 (Catalina) or newer. Does not run on iPhone or iPad.

1. Unzip the folder.
2. Right-click `Install Pocket Plugins.command`, choose Open, then Open again.
3. If a window offers Apple's Command Line Tools, install them and run step 2 again.
4. Reopen Logic and look under Audio FX > Audio Units > Pocket Audio.

This replaces any earlier Pocket plugins you installed. Your Mac needs internet the first time.

## Side chain

PocketMix listens to the beat, and PocketAdlib listens to the lead vocal.
Choose the track in the Side Chain menu, top right of the plugin window.
If the beat is several tracks, send them all to one bus and pick that bus.
The track you pick is only listened to, never changed.

## PocketTune

- **Key and scale**: set these to the song's key. This matters most.
- **Retune time**: 0 ms is robotic, over 100 ms is natural.
- **Tighten**: moves syllable starts towards the beat, by up to 90 ms. Needs the right tempo in Logic.
- **Grid**: use 1/16 for fast rap, 1/8 for most singing. **Feel**: ahead of or behind the beat.
- While recording, set Tighten to 0. It adds 100 ms of delay, pitch correction alone adds 35 ms.

## PocketMix

- **Crisp**: clears mud, adds presence and air. **Soften S**: tames sharp S sounds.
- **Steady**: evens out loud and quiet words. **Space**: a short room.
- **Blend**: rides the vocal level with the beat, up to 9 dB, and lifts only the tones the beat covers.
- **Placement**: further back or further forward.

## PocketDouble

- Use the stereo version. On a mono vocal track choose Mono > Stereo when you insert it.
- **Level** and **Width**: how loud and how far out the doubles are.
- **Detune** and **Looseness**: how much they differ from the main take.
- **Listen > Doubles only**: hear just the doubles, or use the plugin on its own bus.

## PocketAdlib

- It shapes ad-libs you have recorded. It does not create them.
- Use the stereo version (Mono > Stereo on a mono track) for width.
- **Level vs lead**: keeps ad-libs a set amount under the lead. **Make room**: ducks them while the lead sings.
- **Style** and **Effect**: phone, dark or thin sound, and how strong. **Echo** follows the song tempo.

## PocketMaster

1. Put it last on the Stereo Out and choose a target: Streaming (-14), Balanced (-11) or Loud (-9 LUFS).
2. Press **Listen** and play the loudest part of the song for about 20 seconds without stopping. Loop it if it is shorter.
3. It sets loudness and tone balance, then keeps them fixed, so quiet parts stay quieter than loud ones.
4. Bounce the song from the start as a 24-bit WAV with Normalize off.

- Press Listen again after you change the mix or the target.
- **Balance**: how much of the learned tone correction to use. **Glue**: holds the song together.
- Peaks stay under -1 dB, also between samples. Bass is kept in the middle.
- Turn off other limiters on the Stereo Out.

## Quiet recordings

The plugins adapt to a quiet take and bring it up by as much as 30 dB. Room noise comes up with it,
so aim for peaks around -18 to -10 dB when you record.

## Remove

Delete the five `Pocket....component` items in `~/Library/Audio/Plug-Ins/Components`, and `~/Library/Caches/PocketVocals-build`.

## Licence

Uses JUCE 9, under AGPLv3 or JUCE's own licence. Personal use is fine. If you share the plugins, follow one of those licences.
