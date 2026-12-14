# Free VCV Modules
The modules in this repo are licensed under GNU General Public License v3.0
***

**APC555**

A stepped tone generator: an oscillator triggering a one-shot pulse, after Forrest Mims's 1980 two-555 "Stepped Tone Generator" circuit, popularly known as the Atari Punk Console. Band-limited, polyphonic, and playable in tune.

- **Pitch** with a 1V/oct input, and **Width** for the pulse. Each has a CV input with an amount knob.
- **Held / Edge:** Held behaves like the original circuit, where the pulse steps down through f/2, f/3, f/4… with flat spots as Width turns. Edge gives a clean pulse of exactly the set width.
- **Free / Ratio:** in Ratio mode the width follows the pitch, so the step stays the same as you play.
- **Divide** lights show the current step (1, 2, 3, 4+).
- **Sync** restarts the oscillator; **Trig** fires the pulse from outside.
- Outputs: **Sqr** (oscillator), **Pulse** (the stepped tone), **Xor** of the two, and **Cap** (the pulse timer's capacitor voltage).
- Analogue drift (Off, Subtle, Wobbly) in the right-click menu.

Not affiliated with or endorsed by Atari.

<img src="Screenshots/apc555.png" alt="APC555" width="420">

***

**Logician**

2x independent binary gates. AND, OR, & XOR modes on first output, and NAND, NOR, & XNOR (inverted states) on second output.

A NOT gate is accessible when only Input A is connected on each gate.

<img src="Screenshots/logician.png" alt="Logician" width="420">

***

**Track and Field**

2x Sample/Track & Holds. Switch between Sample & Hold or Track & Hold independently.

If no sample source is connected, internal white noise will be used.

<img src="Screenshots/trackandfield.png" alt="Track and Field" width="420">

***

**Buff Mix**

A clone of the Blush Audio Buff Mixer.

6:1 or 2x 3:1 Unity Mixer - Output 1 is normalled to Output 2.

<img src="Screenshots/buffmix.png" alt="Buff Mix" width="420">

***

**Buff Mult**

A clone of the Blush Audio Buff Mult.

1:6 or 2x 1:3 Multiple - Input 1 is normalled to Input 2.

<img src="Screenshots/buffmult.png" alt="Buff Mult" width="420">
