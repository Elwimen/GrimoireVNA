# Fonts

Two kinds of bitmap font, both made by `tools/fontgen/fontgen.py` from the TTFs in
`third_party/fonts` (SIL OFL 1.1; converted bitmaps, not the original fonts). Each pixel has
2 bits of coverage (research R7).

## In the image: the fallback fonts (`fallback.c`, `fallback.h`)

For the screens that must work without a card (research R18), in part B. Printable ASCII and the
symbols the screens draw. Regenerate with `tools/fontgen/fontgen.py --fallback`.

| Font | Typeface | Size | Measured |
|---|---|---|---|
| `font_fallback_title` | Bricolage Grotesque 700 | 14 px | 3.1 KB |
| `font_fallback_text` | Inter 400 | 13 px | 2.8 KB |

## On the card: the full set, installed into the font area

`tools/fontgen/fontgen.py --pack BASE.GVF` (English), or `--pack DE.GVF --code DE --letters 'ÄÖÜäöüß'`
for a language. The unit installs the file into its 40 KB font area (FR-028, T141). The order is
the role number in the file.

| Role | Font | Typeface | Size | Used for |
|---|---|---|---|---|
| 0 | `font_title_14` | Bricolage Grotesque 700 | 14 px | titles, help headings, banners |
| 1 | `font_title_20` | Bricolage Grotesque 700 | 20 px | instructions |
| 2 | `font_text_11` | Inter 400 | 11 px | notes |
| 3 | `font_text_13` | Inter 400 | 13 px | body text, list rows |
| 4 | `font_text_13b` | Inter 600 | 13 px | hints, list names |
| 5 | `font_mono_10` | JetBrains Mono 400 | 10 px | labels, small values |
| 6 | `font_mono_11b` | JetBrains Mono 700 | 11 px | keys, section headings, badges |
| 7 | `font_mono_13` | JetBrains Mono 400 | 13 px | values |
| 8 | `font_mono_26` | JetBrains Mono 500 | 26 px | frequency, keypad, best seen |
| 9 | `font_mono_72` | JetBrains Mono 500 | 72 px | the SWR readout (digits, and > for beyond the scale) |

Measured 2026-12-19 (text table version 1): `BASE.GVF` 29,662 bytes; with the German letters
31,798 bytes; with the French letters 37.9 KB. All fit the 40 KB font area.
Measured 2026-12-20, after `>` joined the 72 px digits (T047): `BASE.GVF` 29,839 bytes; with the
German letters (ÄÖÜäöüß) 31,975 bytes; with the French letters ÀÂÆÇÈÉÊËÎÏÔŒÙÛÜŸ and their lower
case 39,019 bytes (40,960 is the area).
