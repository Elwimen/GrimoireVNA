# Digital modes: plan

Asked by the owner on 2027-01-02: APRS and packet, FT8, FT4, JT65, SSTV, sending first, receiving if the unit
hears well enough. Written before the work; each step is ticked when it is done and checked.

## What the unit gives

| | Now | Source |
|---|---|---|
| Output | PORT 1, constant strength, square wave, 10 kHz to 290 MHz, −10 to +1 dBm into 50 Ω at HF, some 2 dB less at 144 MHz | `docs/hardware/README.md` |
| Frequency steps | 26 Hz over the division: 0.4 Hz at 14 MHz, 4.3 Hz at 144.8 MHz, without a PLL reset | `drivers/si5351.c` |
| Steps a second | 4,000 (`source_play`, every 250 µs). `source_stream`: **13,200 measured** on the owner's unit (0.3 % skipped, a 2,200 Hz tone of 3 kHz FM, at 14 and 144.8 MHz; 2027-01-02), 9,600 without any, some 14,000 at the most | `drivers/i2c.h` |
| Receiver | PORT 2, demodulated at 96,000 values a second, no amplifier and no filter before the mixer, from some −50 dBm at gain 0 | `measure/demod.h` |
| Text | 42 keys (`api->text`) | `ui/screens/textpad.c` |
| Clock | RTC, whole seconds, not set on the owner's unit | `tools/set_time.py` |

Room left with CI's compiler (6a3e3d2): part A 956 bytes, part B 1,384. A card module: 14 KB. The module list
holds 18, and 17 are used.

## The modes

| Mode | On the air | Values a second | Fits |
|---|---|---|---|
| FT8 | 8 tones 6.25 Hz apart, 79 of 160 ms, smoothed; starts on 0, 15, 30, 45 s | 50 to 100 | yes |
| FT4 | 4 tones 20.83 Hz apart, 48 ms each, smoothed; every 7.5 s | 200 to 400 | yes |
| JT65A | 65 tones, 2.69 Hz steps, 126 of 372 ms; on the minute plus 1 s | 3 | yes |
| SSTV, HF | brightness is the frequency, 1,500 to 2,300 Hz over the dial, 1,200 Hz for sync; Martin M1 0.4576 ms a pixel | 2,200 | yes |
| APRS, packet 1200 | FM of 1,200 and 2,200 Hz tones, 1,200 a second | 13,200 as a sine | yes |
| SSTV, FM | FM of the tones above | 10,000 or more | yes, at 13,200 |
| Packet 9600 | the carrier itself by ±3 kHz, filtered | 9,600 to 38,400 | one step a bit at the most: without its filter |

Values marked from WSJT-X's user guide and the Dayton SSTV paper (N7CXI, 2000). Every table that goes into the code is
taken from the mode's own document, which the source file names: AX.25 2.2 and APRS 1.0.1; the QEX paper on FT4
and FT8 (Franke, Somerville, Taylor, 2020); the JT65 paper (QEX, 2005); the Dayton paper.

## Steps

### 0. Ground work
- [x] Room: RLC Meter runs from the card, two screens moved to part B: 7 KB and 5 KB free.
- [x] Measured on the unit: 13,200 steps a second.
- [x] `source_stream`: by the CPU's cycle counter, 100 to 50,000 steps a second; only the bytes that changed.
- [x] The station, kept in the settings and typed in the module that needs it (`api->station`): the Settings list is full.
- [x] A file read from a module (`api->file_read`); the module list to 24.
- [x] `set_time.py`: on the exact second, and UTC: it did both already.
- Done when: the SDR shows FSK and a 2,200 Hz tone clean, at the rate measured.

### 1. Packet, a module: APRS out
- [x] AX.25 frame (addresses, path, 0x03, 0xF0), CRC, bit stuffing, NRZI, flags; position with symbol and comment, status, message.
- [x] Once, or every so many minutes; 144.800 MHz and other channels.
- [x] Read back on the PC by a receiver written for the test (`tools/host_tests/afsk_rx.h`), with noise and lost steps.
- [ ] The unit into the SDR and Dire Wolf.

### 2. How well it hears
- [x] Noise against the codec's gain, at 10 MHz with the owner's generator at −36.0 dBm on PORT 2 (2027-01-02):

  | Gain | Signal read | Noise, 1 MHz away |
  |---|---|---|
  | 0 dB | −35.9 dBm | −124.7 dBm/Hz |
  | 6 dB | −35.9 | −127.4 |
  | 12 dB | −35.9 | −129.1 |
  | 18 to 47.5 dB | −35.8 to −35.5 | −129.3 to −129.7 |

  From 12 dB of gain on the mixers' own noise counts, 45 dB over the theoretical −174. In the 15 kHz of an FM channel that is
  −88 dBm; worked out, not measured: FM and packet from about −77 dBm, SSB (SSTV) from about −85 dBm. 20 dB of a low-noise amplifier before it
  would bring nearly 20 dB. Not measured at 144 MHz.
- Decides steps 5 and 6: worth it from about −90 dBm, or −70 with the owner's word that an amplifier is fine.

### 3. Digital, a module: FT8, FT4, then JT65 out
- [ ] Message packing (77 bits), CRC-14, LDPC(174,91), sync, tones, smoothing. `kgoba/ft8_lib` (MIT, its LICENSE read
      2027-01-02, commit 9fec6ca) as the base, credited in CREDITS.md.
- [ ] Waits for its slot by the RTC; shows UTC, and steps of 0.1 s by hand for a clock that is off.
- [ ] JT65: 72-bit packing, Reed-Solomon (63,12), interleaving, sync.
- Checked by: tones against WSJT-X's own `ft8code`, `ft4code`, `jt65code`; WAV through its decoder; the unit into the SDR.

### 4. SSTV, a module: a picture from the card out, HF
- [ ] Martin M1, Scottie S1, Robot 36; BMP of 320 by 256 from `GRIMOIRE/SSTV`; the callsign written into it.
- [ ] FM as well, if step 0 allows.
- Checked by: a WAV and two decoders; the unit into the SDR.

### 5. Packet in
- [ ] 1,200 and 2,200 Hz told apart on the demodulated signal, the bit clock, frames with a good CRC only, a list and a log on the card.
- Checked by: recorded test tracks played into it on the PC; the owner's generator or a handheld radio.

### 6. SSTV in
- [ ] Sync and VIS, a line at a time to a BMP on the card; on the screen if there is room for it.

Receiving FT8 is not planned: 15 seconds of spectrum and its decoder need far more memory than the 40 KB of this MCU.

## Rules
- Nothing goes out by itself: every transmission starts with ON, a repeat included, and BACK ends it.
- No callsign in the code or its tests but made-up ones; without one in Settings the modes that need it do not send.
- The screen says it: a low-pass filter, and a licence. At 144.8 MHz the third harmonic is 434.4 MHz.

## To decide (owner)
1. The room: decided 2027-01-02, modules may be moved as needed.
2. The order of the steps.
