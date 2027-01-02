# Digital modes: plan

Asked by the owner on 2027-01-02: APRS and packet, FT8, FT4, JT65, SSTV, sending first, receiving if the unit
hears well enough. Written before the work; each step is ticked when it is done and checked.

## What the unit gives

| | Now | Source |
|---|---|---|
| Output | PORT 1, constant strength, square wave, 10 kHz to 290 MHz, −10 to +1 dBm into 50 Ω at HF, some 2 dB less at 144 MHz | `docs/hardware/README.md` |
| Frequency steps | 26 Hz over the division: 0.4 Hz at 14 MHz, 4.3 Hz at 144.8 MHz, without a PLL reset | `drivers/si5351.c` |
| Steps a second | 4,000 (`source_play`, every 250 µs). `source_stream`: **13,200 measured** on the owner's unit (0.3 % skipped, a 2,200 Hz tone of 3 kHz FM, at 14 and 144.8 MHz; 2027-01-02), 9,600 without any, some 14,000 at the most | `drivers/i2c.h` |
| Receiver | PORT 2, demodulated at 96,000 values a second, no amplifier and no filter before the mixer, from some −55 dBm in its whole width | `measure/demod.h` |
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

### 3. Digital, a module: FT8 and FT4 out
- [x] Packing (77 bits), CRC-14, LDPC(174,91), sync, tones, GFSK smoothing (`third_party/ft8_lib`, MIT, its LICENSE read 2027-01-02, commit 9fec6ca).
- [x] The slot from the unit's clock, or SYNC; once, or every other slot; goes to and fro between the chip's steps, so 2 m is right on the average.
- [x] Tones read back in `tools/host_tests/test_digital.c`; FT8 read by SDRangel at −15 dB in 2500 Hz (`tools/sdr/check.py ft8`).
- [ ] FT4 by a decoder that is not ours (SDRangel has none; WSJT-X is not installed on the PC). The unit into the SDR.

## What the owner ticked (2027-01-02), in the order to build it

How each is tested on the PC is in the last column: `tools/sdr` plays a signal into SDRangel's demodulator (S), or has SDRangel's
modulator or GNU Radio make one for our receiver (M, G); own means a test receiver or sender written for the test.

| | Mode | Module | What it needs | Test |
|---|---|---|---|---|
| A1 | Better hearing: **done** | Counter, Modulation | 12 dB of gain, 5 dB less noise (`modules/port2rx.h`); a signal too strong for it, from some −2 dBm, is heard without | host; the owner's generator: to do |
| A2 | Saved setups: **done** | all that send | `modules/setup.h`: a file per module, `GRIMOIRE/<ID>.SET`; nothing goes out by itself after it | host |
| A3 | The receiving base: **done** | firmware, one module source | `api->rx_stream` (`firmware/measure/stream.h`): a part of what PORT 2 hears as a complex signal around 0 Hz, 6,000 to 96,000 values a second, without a gap while the screen goes on; 15 to 31 % of the processor (measured), nothing lost. What the modes share on top of it are source files, as `port2rx.h` is; text from the air has a view of its own (`gv_view_t.lines`) | own |
| B1 | RTTY out, POCSAG out: **done** | Generator | 45.45, 50, 75 baud, 170 Hz, ITA2; POCSAG 512, 1200, 2400 at ±4.5 kHz: bench only | S: RTTYDemod, PagerDemod (`check.py rtty pager`), all read. From the unit itself: to do |
| B2 | WSPR, JT65 out: **done** | Digital (`modules/slow_tx.h`) | WSPR: K=32 r=1/2, 162 symbols, 4 tones 1.4648 Hz, even minutes; JT65: RS(63,12), 65 tones. WSPR wants the crystal corrected (REF 10M) | own decoder; WSPR gives the published example's tones. By somebody else's decoder: to do, none on the PC |
| B3 | SSTV out, HF and FM: **done** | SSTV | Martin M1, Scottie S1, Robot 36 from the Dayton paper; BMP 320 x 256 read a line at a time (`file_read`) | own; SDRangel has none |
| C1 | Packet in: **done** | Packet, LISTEN | FM channel, two tones, HDLC (`modules/fm_rx.h`, `ax25_rx.h`); a list, and `GRIMOIRE/PACKET.TXT`. Read from some −78 dBm in the simulated noise; 55 % of the processor | M: PacketMod (`tools/sdr/check.py packet_in`, at −75 dBm); own sender. On the air: to do |
| C2 | Morse and RTTY in: **done**, simulated down to −90 and −86 dBm | Text (`modules/textrx.c`) | envelope and speed; two tones, ITA2 | M: RTTYMod; own; G |
| C3 | Navtex in: **done**, simulated down to −83 dBm | Text | SITOR-B, 100 baud, 170 Hz, the two-fold repetition; 518 kHz | own, G |
| C4 | DCF77: **done**, simulated down to −89 dBm | Radio Clock (`modules/dcf77.c`) | 77.5 kHz, a few Hz wide, LO above; 59 bits with parities, two minutes that agree; sets the RTC (`api->set_now`) | own; S: RadioClock reads what we make |
| C5 | SSTV and weather fax in: **done**, simulated; on the unit nothing lost in 140 s of drawing and writing | Pictures (`modules/picrx.c`) | the tone's frequency as brightness, sync, lines to a BMP on the card; fax 120 lines a minute, IOC 576 | own sender; a recording |
| C6 | VOR, ILS: **done**, simulated: 0.1 degrees, from −75 dBm | Nav (`modules/nav.c`) | 30 Hz AM against the 9960 Hz subcarrier's FM; 90 and 150 Hz. To receive only | G |
| C7 | MeshCore (LoRa): **done**. On the air 2027-01-02: four packets of a Seeed T1000-E, Meshtastic's firmware with MeshCore's frequency, width and SF (sync word 0x2B in a test build), at −64 to −67 dBm, all read. Simulated from −75 dBm | Mesh (`modules/mesh.c`, `lora_rx.h`) | 869.618 MHz on the LO's 3rd harmonic: LO 289.857 MHz, in reach. Dechirp and an FFT of 256 (SF8), CFO, de-interleaving, Hamming 4/8, whitening, CRC; then the packet's header and adverts. Real samples, one channel: the image side is heard too. What is private stays encrypted | M: ChirpChatMod (`check.py mesh_in`, every coding rate; its header is right with DE 2 only), own sender |
| C8 | Radiosonde, AIS | Sonde | RS41: 4800 baud GFSK, 400 to 406 MHz on the harmonic, Reed-Solomon; AIS 9600 GMSK. An amplifier | M: AISMod; a recording |
| D1 | Measuring | Counter or its own | channel power, noise figure by the Y factor, a day's log of a level (SID) | host |
| C9 | Meshtastic (owner, 2027-01-02): **done**, on the PC and in the unit, with the public channel's key. Of its nine presets six in the unit: LongFast, LongModerate (869.5875 MHz in Europe), MediumSlow, MediumFast, ShortSlow, ShortFast; on the PC LongSlow and the two Turbos too | Meshtastic (`modules/meshtas.c`, `fold_rx.h`); `tools/sdr/meshtastic_rx.py` | 250 kHz wide, more than the codec's 96 kHz: the LO goes into the channel's middle, both halves fall on each other, and the mirrored chirp is spread out like noise. LongFast off the air: all 6 packets of a T1000-E; with the unit's own noise added, all down to some −77 dBm. In the unit: LongFast 24 of 24 packets read, LongModerate 6 of 6, ShortFast 10 of 10; the processor at 75 to 78 %, 2 of 53,000 ms lost; messages and a battery on the public channel in plain text. Simulated from −76 dBm (LongFast) to −59 (ShortFast). LongSlow wants more memory than is left, a Turbo twice the processor, and is wider than the band in Europe. Another node there sends with the long interleaver (coding rate 5 in the header): not read yet | the air, own sender |
| D2 | The unit as SDRangel's receiver: **done**, 384 KB/s over USB, nothing lost; SDRangel tunes it | `gv_iq`, `tools/sdr/bridge.py` (into RemoteTCPInput) | 192,000 samples of 16 bits a second is 384 KB/s over USB CDC: measure first; then a bridge on the PC (RemoteTCPInput, or UDP) | the unit |

Not ticked, so not built: pager and DSC receiving.

## Rules
- Nothing goes out by itself: every transmission starts with ON, a repeat included, and BACK ends it.
- No callsign in the code or its tests but made-up ones; without one in Settings the modes that need it do not send.
- The screen says it: a low-pass filter, and a licence. At 144.8 MHz the third harmonic is 434.4 MHz.

## To decide (owner)
1. The room: decided 2027-01-02, modules may be moved as needed.
2. The order of the steps.
