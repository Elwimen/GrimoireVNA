/* Modified for GrimoireVNA from ft8_lib (https://github.com/kgoba/ft8_lib, 9fec6ca), Copyright (c) 2018 Karlis Goba, MIT License: LICENSE. */
// The sending half of FT8 and FT4: a message to its 77 bits, and these to tones. Without the C library.
#ifndef FT8_TX_H
#define FT8_TX_H
#include <stdint.h>
#define FT8_SYMBOLS 79                     // of 160 ms, tones 0 to 7, 6.25 Hz apart
#define FT4_SYMBOLS 105                    // of 48 ms, tones 0 to 3, 20.8333 Hz apart; the first and the last only ramp
enum { FT8_NOT = 0, FT8_STANDARD, FT8_FREE };
// Capitals. Standard: "CQ [DX] CALL [GRID]", "CALL CALL [GRID | -10 | 05 | R-10 | RRR | RR73 | 73]", calls of the usual
// make, with /P or /R; a report without a sign is a plus. Anything else of up to 13 letters, digits, + - . / ? and
// spaces goes as free text; FT8_NOT: neither
int  ft8_pack(const char *text, uint8_t payload[10]);
int  ft8_call_ok(const char *call);        // fits a standard message
void ft8_tones(const uint8_t payload[10], uint8_t tones[FT8_SYMBOLS]);
void ft4_tones(const uint8_t payload[10], uint8_t tones[FT4_SYMBOLS]);
#endif
