/* GrimoireVNA: the circuit a module's list view shows under its note (LC Match; owner, 2026-12-24). GPL v3 or later. */
// contracts/module-api.md "Views", gv_view_t.circuit. Up to GV_PARTS coils, capacitors and resistors,
// in series or to ground, spread over the width, each with its name and value. In part C with the
// modules (platform/h4.ld), as part A is nearly full: the caller asks partc_ok() first.
#include "gfx.h"
#include "theme.h"
#include "fontset.h"
#include "screen.h"
#include "modrun.h"
#include "circuit.h"

//------------------------------------------------------------------------------
// The circuit under a list: a line from `from` to `to`, a ground line under it, and the parts
//------------------------------------------------------------------------------
#define CIR_Y    (SCR_KEYS_Y - 96)           // the line; the names and values of series parts are over it
#define CIR_H    66                          // down to the ground line
#define CIR_X0   16
#define CIR_X1   (SCR_W - 16)
#define PART     18                          // half a part's length

// A part centred on x, y, along the line or (down) from the line to ground: drawn lying, turned for down
static void part(int kind, bool down, int x, int y) {
  gfx_color_t c = theme->accent;
  if (kind == GV_COIL) {                     // four turns
    static const int8_t turn[5][2] = { { 0, 0 }, { 1, 5 }, { 3, 7 }, { 6, 7 }, { 8, 5 } };
    int16_t xy[2 * 21];
    for (int i = 0; i < 21; i++) {
      int a = i / 5 * 9 + turn[i % 5][0] - PART, b = -turn[i % 5][1];
      xy[2 * i] = (int16_t)(x + (down ? -b : a)); xy[2 * i + 1] = (int16_t)(y + (down ? a : b));
    }
    gfx_polyline(xy, 21, 2, c);
  } else if (kind == GV_CAPACITOR) {         // the leads, and two plates
    for (int s = -1; s <= 1; s += 2) {
      int a = s < 0 ? -PART : 5, p = s < 0 ? -5 : 3;
      if (down) { gfx_vline(x - 1, y + a, PART - 5, 2, theme->text); gfx_rect(x - 11, y + p, 22, 2, c); }
      else      { gfx_hline(x + a, y - 1, PART - 5, 2, theme->text); gfx_rect(x + p, y - 11, 2, 22, c); }
    }
  } else if (down) gfx_frame(x - 6, y - PART, 12, 2 * PART, 2, c);
  else gfx_frame(x - PART, y - 6, 2 * PART, 12, 2, c);
}

void scr_circuit(const gv_view_t *v) {
  const font_t *nf = font(F_MONO_11B), *vf = font(F_MONO_13), *ef = font(F_MONO_10);
  const int n = v->n_circuit, mid = CIR_Y + CIR_H / 2, yb = CIR_Y + CIR_H;
  int from = CIR_X0;                         // the line, from here to the next series part
  for (int i = 0; i < n; i++) {
    const gv_part_t *p = &v->circuit[i];
    int x = CIR_X0 + (CIR_X1 - CIR_X0) * (2 * i + 1) / (2 * n);
    const char *name = p->name ? p->name : "", *value = p->value ? p->value : "";
    if (p->ground) {
      gfx_vline(x - 1, CIR_Y, mid - PART - CIR_Y, 2, theme->text);
      gfx_vline(x - 1, mid + PART, yb - mid - PART, 2, theme->text);
      gfx_rect(x - 3, CIR_Y - 3, 6, 6, theme->text);
      gfx_rect(x - 3, yb - 3, 6, 6, theme->text);
      part(p->kind, true, x, mid);
      bool left = x + 16 + gfx_text_width(vf, value) > SCR_W - 4;   // no room on the right
      int tx = left ? x - 16 : x + 16, align = left ? GFX_RIGHT : GFX_LEFT;
      gfx_text(tx, mid - nf->height, nf, theme->accent, align, name);
      gfx_text(tx, mid, vf, theme->text, align, value);
    } else {
      gfx_hline(from, CIR_Y - 1, x - PART - from, 2, theme->text);
      from = x + PART;
      part(p->kind, false, x, CIR_Y);
      gfx_text(x, CIR_Y - 14 - vf->height - nf->height, nf, theme->accent, GFX_CENTER, name);
      gfx_text(x, CIR_Y - 14 - vf->height, vf, theme->text, GFX_CENTER, value);
    }
  }
  gfx_hline(from, CIR_Y - 1, CIR_X1 - from, 2, theme->text);
  gfx_hline(CIR_X0, yb - 1, CIR_X1 - CIR_X0, 2, theme->text);
  for (int k = 0; k < 4; k++) gfx_frame(k & 1 ? CIR_X1 : CIR_X0 - 7, (k & 2 ? yb : CIR_Y) - 4, 8, 8, 2, theme->text);
  for (int k = 0; k < 3; k++) gfx_hline(SCR_W / 2 - 10 + 3 * k, yb + 5 + 4 * k, 20 - 6 * k, 2, theme->text);   // ground
  if (v->from) gfx_text(CIR_X0 - 7, yb + 8, ef, theme->text_dim, GFX_LEFT, v->from);
  if (v->to) gfx_text(CIR_X1 + 8, yb + 8, ef, theme->text_dim, GFX_RIGHT, v->to);
}
