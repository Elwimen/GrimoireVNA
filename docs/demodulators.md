# What of SDRangel's list fits the unit

The owner's question, 2027-01-02, on SDRangel's demodulators and features. Judged by what was measured on the owner's
unit; the modes' own figures are from general knowledge and have to be checked in their standards before any is built.

## The limits

| | |
|---|---|
| Width | one real channel at 192,000 samples a second: 74 kHz usable (11 to 85 kHz), no I/Q, so the other side of the LO is heard too |
| Noise | −129.5 dBm/Hz at 10 MHz (45 dB over the theoretical). Above 290 MHz, on the LO's 3rd harmonic, some 10 dB worse |
| Range | 10 kHz to 290 MHz, with the harmonic to 870 MHz |
| Filter | none in front: a strong station anywhere can get in |
| Sound | none: no speaker and no audio output. Whatever is made to be listened to cannot be |
| Computing | Cortex-M4F at 72 MHz, a module of 14 KB |
| Sending | constant strength, 13,200 frequency steps a second, 10 kHz to 290 MHz |

## Receiving

| SDRangel | On the unit | Why |
|---|---|---|
| Packet, APRS | **yes** | planned, step 5 |
| Morse Decoder | **yes** | text on the screen |
| RTTY | **yes** | two tones, 45 baud, HF |
| Navtex | **yes** | two tones, 100 baud, 518 kHz |
| Radio Clock (DCF77, MSF) | **yes** | 77.5 and 60 kHz, a few Hz wide. Would set the unit's clock, which FT8 needs. Wants a ferrite antenna |
| Pager (POCSAG) | **yes** | two tones, 512 to 2400 baud. Other people's messages: the law on reading them differs by country |
| DSC | **yes** | 1200 baud tones on VHF, 100 baud on HF |
| End-of-Train | yes | 1200 baud tones; North America, little to hear here |
| Radiosonde | **yes**, with an amplifier | 4800 baud at 400 to 406 MHz, on the harmonic |
| AIS | yes, with an amplifier | 9600 baud, 25 kHz |
| VOR | **yes** | 30 Hz AM against 30 Hz FM: the bearing |
| ILS | **yes** | 90 against 150 Hz AM |
| M17, DSD (DMR and others) | the data, not the voice | 4800 symbols a second fit; the voice needs a codec and a speaker |
| Channel Power, Channel Analyzer, Demod Analyzer | **yes** | mostly there: Counter, Modulation |
| Frequency Scanner, Frequency Tracker, AFC | there | Counter: AUTO, the chart, following |
| Noise Figure | yes, with a noise source | the power with it on and off |
| SID | yes, with an antenna for it | the strength of 20 to 60 kHz stations over a day, to the card |
| FT8 | no, as far as can be seen | 15 s of spectrum and its decoder do not fit 40 KB |
| FreeDV | no | no sound, and too much computing |
| AM, NFM, SSB, WDSP | no sound | the signal is demodulated already: what is missing is the speaker |
| Broadcast FM, WFM | no | wider than the unit hears, and no sound |
| APT | nothing to hear | would fit; the last NOAA satellite with APT was switched off on 2025-08-19 |
| ChirpChat, Meshtastic (LoRa) | **MeshCore yes, Meshtastic yes** | MeshCore's usual European setting is 869.618 MHz, 62.5 kHz, SF8, 4/8 (community pages, 2027-01-02): it fits the 74 kHz. Meshtastic's presets of 250 kHz are wider than the codec hears and are read folded (`modules/fold_rx.h`), simulated from −76 dBm; LongModerate, 125 kHz, fits |
| DAB, ATV, ADS-B | no | 1.5 MHz and more wide; ADS-B is at 1090 MHz |
| Inmarsat C | no | 1.5 GHz |
| Radio Astronomy, Heat Map, satellite and rotator features, AMBE, RigCtl, ... | no | other instruments, or PC things |
| File, SigMF, UDP, TCP sinks | another way round | the unit as a receiver for SDRangel on the PC: 384 KB/s of samples over USB, more than is sure to go through full-speed USB serial. To be measured |

## Sending

| | On the unit |
|---|---|
| Morse, FSK, FM tone | there: Generator |
| Packet, APRS | there: Packet |
| RTTY, Morse, Navtex-like FSK, FT8, FT4, JT65, SSTV | yes |
| Pager (POCSAG) | yes, to a pager on the bench |
| M17, AIS-like 9600 baud | poor: one step a bit, without the filter that keeps the channel narrow |
| AM, SSB voice, LoRa | no: the strength cannot change, and the chirps are too fast |

**Not to be built as a sender:** AIS, DSC, ILS, VOR, End-of-Train, ADS-B, Navtex on its real frequencies, and radio clocks. Ships,
aircraft and trains act on them, and they are forbidden to everybody else.

## Worth it, in this order
1. **Radio clock** (DCF77): small, and it gives FT8 its time without a PC.
2. **Text**, one module: Morse, RTTY and Navtex in; RTTY out beside Generator's Morse.
3. **Packet** in, as planned; its tone receiver then does DSC too.
4. **VOR** bearing and **ILS** difference: a measuring instrument's job.
5. **Radiosonde**, with an amplifier.
6. The unit as SDRangel's receiver, if USB is fast enough.
