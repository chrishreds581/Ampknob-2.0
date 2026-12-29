# NAM KNOB PRO X: user manual

## Quick start
1. Click **LOAD 10 NAMS** at the top and choose up to ten captures, or drop them (or a folder) on it. Each one is measured, then they are placed from lowest gain in slot 1 to highest in slot 10. Fewer than ten are spread across the knob. This replaces the set you had. You can also drop single captures on a slot.
2. Play, and turn the big knob. It blends between neighbouring loaded slots and skips empty ones.
3. Drop a cab IR on IR A. Until you do, a built-in 4x12 is used so direct captures do not sound fizzy.

SORT BY GAIN re-sorts captures you loaded one at a time. Gain is measured by playing the same phrase loud and 20, 40 and 60 dB softer: the less the capture drops, the more gain it has.

**MATCH VOLUMES** measures every loaded capture through your current gain, tone and cab, and sets the LEVEL knobs so all of them are equally loud. Press it again after big changes to those settings.

## What happens when you load a capture
The plugin plays a short test phrase through the capture and uses the result to:
- match its loudness to the others (LEVEL MATCH turns this off)
- line it up in time and polarity, so blending two captures does not sound hollow
- guess whether it already includes a cab, and set the slot's IR button. Check this if a capture sounds muffled (turn IR off) or fizzy (turn IR on).

## Slots
| Control | Does |
|---|---|
| IR | Sends this capture through the cab IRs |
| ON | Off removes it from the morph and frees its CPU |
| M / S | Mute / solo |
| EDIT | Model controls, layer amount, file details, order |
| X | Unload |

Drag one slot onto another to swap them. The small percentage is that capture's CPU use.

## Morph and Layer
**Morph** sweeps through the slots. The curve menu sets the hand-over: Linear, Smooth, Hold (each capture has a wide centre) or Switch.
**Layer** plays every active slot together, each at its Layer Amount from EDIT. This uses the most CPU.

## Fixed and parametric captures
An ordinary NAM capture is one amp setting. It has no knobs of its own, so GAIN changes how hard you drive it and the tone knobs are EQ after it.

A parametric NAM (HyperWaveNet, HyperA2, FiLM A2, ConcatWaveNet, ConcatLSTM, ParametricNAM v1) carries the real amp's controls. They appear under EDIT. When one is called gain, bass, middle, treble, presence or resonance, the matching main knob drives it directly and the plugin's own EQ for that knob steps aside. ASSIGN > PARAMETRIC AUTO-MAP turns this off.

## Assignments
ASSIGN connects a main knob to other controls. Set FROM and TO for the range (FLIP reverses it) and CURVE for the feel. Use several rows for one knob to link controls. A green dot marks a control that is being driven.

## Knobs
Drag to turn, Shift-drag for fine, double-click for default, scroll to nudge. Right-click to type a value or learn a MIDI control. Every knob can be automated in your DAW.

## Input
GATE listens to your dry guitar and acts after the amp. INPUT MATCH feeds each capture the level it was trained at: enter your interface's input level (dBu at full scale) in SETUP first. Captures that do not state a level are left alone.

## Cabs
Each IR has level, pan, low cut, high cut, ALIGN (delays it by up to 5 ms) and PHASE. BLEND balances A and B when both are loaded.

## Pedals
**Four NAM pedals.** Each one works like the amp: load up to ten captures and they are sorted from lowest to highest gain, matched in volume, and swept with MORPH. Click the display or LOAD 10 NAMS, or drop files on the pedal. The numbered boxes are its slots: click an empty one to load a single capture, or a full one for options.
INPUT sets how hard you hit the pedal, TONE tilts dark to bright, LEVEL sets how hard it hits the next one, and BLEND mixes in your untouched guitar. If a capture is parametric, its own knobs appear on the pedal; captures in the same pedal that share a knob name share the knob.
Use captures of pedals here. Captures of whole amps load too, but will sound like an amp into an amp.

**Tight, Moss Drive, Undertow** (built-in boost, overdrive and phaser) come before the NAM pedals. **Twin Veil** (stereo chorus) comes after the cab.
Each pedal that is on runs one or two more captures, so watch the CPU display. A pedal that is off uses none.

## Rack
Signal order: built-in pedals, NAM pedals 1 to 4, amp captures, gate, tone, cab, master, EQ, chorus, delay, Gravewake, output, limiter. The VX-O2 leveler can sit before the amp, after the cab or at the end.

## Gravewake
Twelve engines: Crypt (room), Nave (hall), Slab (plate), Coil (spring), Rise (swell), Bloom, Mist (cloud), Choir (voices), Halo (shimmer), Tomb Echo (tape heads), Sever (gated to reverse), Stones (256 reflection paths per ear). The three green knobs change job and name with the engine.

- **FREEZE** holds what is ringing now. New notes stay dry on top.
- **INFINITE** never fades, and every new note joins in.
- Click the reverb's display for its presets: 312 factory sounds, search, style and engine filters, favorites (click the star), your own saves, undo and redo, and A / B.
- **TAILS** lets the old reverb ring out when you switch it off or change engine. **KILL DRY** outputs reverb only.
- LOW DECAY and LOW CUT keep the low end clear under high gain. DUCK lowers the reverb while you play.

The factory reverbs are 26 guitar situations worked out for each of the 12 engines. They were checked by measurement, not tuned one by one by ear.

## Presets
Your presets are in Documents/NAM KNOB PRO X/Presets and remember captures, IRs, slots, assignments and MIDI. EXPORT WITH FILES packs the captures and IRs in too, so the sound opens on another computer. Factory presets change the effects and tone and keep your captures.

## If something is wrong
- **A slot shows red text:** the file is damaged or uses an architecture this version does not support. It is never played wrongly.
- **CPU is high:** use A2 captures, set Model Quality to Lite, or raise the buffer size.
- **No sound in the app:** open Options, pick your interface, and make sure input is not muted.
