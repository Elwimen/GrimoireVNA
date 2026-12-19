# GrimoireVNA

Antenna and network analyzer firmware for the **NanoVNA-H4**, in the making.

GrimoireVNA keeps DipStick's way of working: hold the unit, pick a band, read
one big number. It adds a new look in black and gold, full-screen charts, and
"spells": measurement modules loaded from the SD card.

**Status: specification.** There is no firmware here yet. The specification
is being written with [Spec Kit](https://github.com/github/spec-kit) in
`specs/` and `.specify/memory/constitution.md`.

## Hardware

NanoVNA-H4, hardware revisions 4.x, with an Si5351, MS5351 or SWC5351 clock
generator.

## License

GPL v3 or later (see [LICENSE](LICENSE)), as the firmware it builds on. Further
terms under section 7 of the GPL, about keeping author attributions and about
the project's name, will be added before the first release.

## Credits

GrimoireVNA builds on the work of:

- **NanoVNA** by edy555 (ttrftech), the original design and firmware
- **NanoVNA-H and NanoVNA-H4** by hugen79 (zeenko.tech), hardware and firmware
- **NanoVNA-D** by DiSlord, the firmware the H4 ships with
- **DipStick** (Dude Tested and Friends firmware for the NanoVNA) by
  HamRadioDude and contributors, whose interface it follows
- **EU1KY Antenna Analyzer** by Yury Kuchura (EU1KY) and DH1AKF, for
  feature ideas

Each file taken from those projects keeps its original copyright and license
notice.
