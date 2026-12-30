# DubBass: design (approved in chat, 2026-12-30)
Intent: place notes in the FL Studio piano roll and get a varied dubstep bass line without sound design.
Platform: Windows, VST3. Non-goal: replacing Serum.
Sounds: wobble, growl, reese, screech, metal; a steady sub underneath.
Behaviour: each new note takes another sound; movement follows project tempo; the same project renders the same way;
"shuffle" gives a new variant; knobs grit, speed, variety, sub, volume; low keys force a sound.

## Approaches
1. Native VST3 (C++/JUCE): does exactly this; needs a build (GitHub Actions). CHOSEN.
2. WAV sample pack: quick, but nothing changes by itself and pitching is worse.
3. Patcher from stock plugins: no code, but the user does the tweaking.

Builder's calls: mono, last note priority; keys MIDI 12-16 (FL C1-E1) force a sound while held.
