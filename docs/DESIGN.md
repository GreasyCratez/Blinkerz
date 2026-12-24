# Blinkerz design notes

Behaviour from the published manual and dealer descriptions of an animated filter bank pedal. No code, text,
patterns or artwork of any maker is used.

## Sources

* The published manual: one envelope per filter; what ENVELOPE does at 0, 2, 5, 6 and 8; faster RATE shortens the
  envelopes; the RATE lamp's two colours.
* Web search results (manual and dealer text): the two frequency sets, the sweep LFO as a sine moving all filters.
* A review: LFO rate 0.08 to 20 Hz.

## Our reading (no source)

Filter Q (about 4 at the default, 2 to 12), the content of all patterns, envelope times in step units, the free rate
range (0.75 to 30 steps/s), sweep depth (up to about an octave each way), drive range and its level compensation,
output make-up gain (x7) with a level governor (mono-measured peak followers: 30 ms attack, 4 s input and 1.2 s output
release) that keeps the engaged sound from being louder than the input,
safety limiter (knee 0.72, ceiling 0.89), alternating band polarity, fader law (square), every BENT bend, Swing, Spread,
Sync divisions, programs.

## Face

BLINKERZ top left with a row of eight lamp dots, DRIVE, MIX and OUTPUT LEVEL, the ANIMATION tab, LFO and FREQ slide
switches, ENVELOPE, PATTERN 1-12, RATE, eight short faders, three lamps, the Greasy.wtf mark, footswitch, wood cheeks.
The deck and MORE page are marked as ours on the skin.

## Measured (offline, PC)

* Centres: all 16 within +/-0.42 % of nominal (110 Hz is the shelf band). Q 4.08 to 4.25 at default Resonance.
* Flatness, Pattern 1, all faders up: ripple between the outer centres 6.3 dB (Bass), 4.6 dB (Mids).
* Tempo at 97 bpm over 60 s: 388 steps, worst onset error 1.0 sample, with and without transport.
* Step edges: content above 8 kHz at -104.8 dBFS worst (450 Hz sine; limit -60).
* Envelope (attack, decay in steps): 0: 0.04, 0.40; 5: 0.70, 0.90; 9: 2.59, 0.19.
* Spread 100 %: mono sum unchanged (6e-8), side 0.3 dB under mid.
* Bypass bit-exact; Bend off bit-identical; 30 s random stress finite.
* Levels against bypass (house level check): Init -1.2 pluck / -2.0 pad; programs -3.8 to +1.2 dB; peaks <= 0.88.
* House wet check: 0 FAIL, 16 WARN (momentary windows of the rhythmic gating; a dry path through high Drive), 1 PASS.
