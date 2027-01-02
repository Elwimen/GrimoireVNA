# Digital modes: plan

Asked by the owner on 2027-01-02: APRS and packet, FT8, FT4, JT65, SSTV, sending first, receiving if the unit
hears well enough. Written before the work; each step is ticked when it is done and checked.

## What the unit gives

| | Now | Source |
|---|---|---|
| Output | PORT 1, constant strength, square wave, 10 kHz to 290 MHz, −10 to +1 dBm into 50 Ω at HF, some 2 dB less at 144 MHz | `docs/hardware/README.md` |
| Frequency steps | 26 Hz over the division: 0.4 Hz at 14 MHz, 4.3 Hz at 144.8 MHz, without a PLL reset | `drivers/si5351.c` |
| Steps a second | 4,000 (`source_play`, every 250 µs). The I2C bus at 670 kHz: some 7,400 whole PLL orders a second, 14,800 short ones of the three lowest bytes. **Calculated, not measured** | `drivers/i2c.h` |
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
| APRS, packet 1200 | FM of 1,200 and 2,200 Hz tones, 1,200 a second | 4,400 as a square tone, 13,200 or more as a sine | the square one yes; the sine to be measured |
| SSTV, FM | FM of the tones above | 10,000 or more | to be measured |
| Packet 9600 | the carrier itself by ±3 kHz, filtered | 9,600 to 38,400 | to be measured |

Values marked from WSJT-X's user guide and the Dayton SSTV paper (N7CXI, 2000). Every table that goes into the code is
taken from the mode's own document, which the source file names: AX.25 2.2 and APRS 1.0.1; the QEX paper on FT4
and FT8 (Franke, Somerville, Taylor, 2020); the JT65 paper (QEX, 2005); the Dayton paper.

## Steps

### 0. Ground work
- [ ] Room: some 6 KB, see "To decide".
- [ ] Measure on the unit: orders a second the clock chip really takes, whole and short ones.
- [ ] `source_play` by the CPU's cycle counter as well: any step length, not only 250 µs; only the bytes that changed.
- [ ] The station, in Settings: callsign with SSID, locator; modules read it (`api->station`).
- [ ] A file read from a module (`api->file_read`); the module list to 24.
- [ ] `set_time.py`: on the exact second, and UTC.
- Done when: the SDR shows FSK and a 2,200 Hz tone clean, at the rate measured.

### 1. Packet, a module: APRS out
- [ ] AX.25 frame (addresses, path, 0x03, 0xF0), CRC, bit stuffing, NRZI, flags; position with symbol and comment, status, message.
- [ ] Once, or every so many minutes; 144.800 MHz and other channels.
- Checked by: the output made into a WAV on the PC and read by Dire Wolf; then the unit into the SDR and Dire Wolf.

### 2. How well it hears
- [ ] Noise against the codec's gain (0 to 47.5 dB), with a 15 kHz filter behind the demodulator.
- Decides steps 5 and 6: worth it from about −90 dBm, or −70 with the owner's word that an amplifier is fine.

### 3. Digital, a module: FT8, FT4, then JT65 out
- [ ] Message packing (77 bits), CRC-14, LDPC(174,91), sync, tones, smoothing. `kgoba/ft8_lib` (MIT, to be checked in its
      own LICENSE) as the base, credited in CREDITS.md.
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
1. The room. Proposed: RLC Meter leaves the image and runs from the card only (it is there as RLC.GVM): 5.9 KB, enough for
   steps 0 to 5. It then needs the card in, and 40 KB of RAM, which not every H4 has (the owner's does). Coax Test (2.1 KB)
   and Choke Check (1.3 KB) could follow if step 6 needs a picture on the screen.
2. The order of the steps.
