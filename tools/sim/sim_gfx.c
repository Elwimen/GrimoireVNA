/* GrimoireVNA: the simulator's build of firmware/ui/gfx.c, with a display-list hash for the coverage walk (T034). GPL v3 or later. */
// gfx.c is built here unchanged, with its gfx_render() renamed, so the simulator can stand in
// front of it: normally it renders as on the unit; with sim_list_only set it only hashes the
// display list (every primitive, its colour, points and text) into sim_list_hash. The coverage
// walk draws thousands of states and needs only to tell them apart; rasterizing each would take
// minutes. Two frames with the same list draw the same pixels, so the hash tells states apart
// as well as the pixels would.
#define gfx_render gfx_render_real
#include "gfx.c"
#undef gfx_render
#include "sim.h"

bool sim_list_only;
uint32_t sim_list_hash;

static uint32_t mix(uint32_t h, const void *p, size_t n) {
  const uint8_t *b = p;
  while (n--) { h ^= *b++; h *= 16777619u; }
  return h;
}

void gfx_render(int y0, int y1, uint16_t *buf, int buf_pixels, gfx_flush_t flush) {
  if (!sim_list_only) { gfx_render_real(y0, y1, buf, buf_pixels, flush); return; }
  uint32_t h = 2166136261u;
  int16_t head[4] = { (int16_t)orient, (int16_t)bg_color, (int16_t)y0, (int16_t)y1 };
  h = mix(h, head, sizeof head);
  for (int i = 0; i < n_prims; i++) {
    const prim_t *p = &prims[i];
    int16_t f[8] = { p->type, p->a, p->b, (int16_t)p->c, p->x, p->y, p->w, p->h };
    h = mix(h, f, sizeof f);
    switch (p->type) {
      case P_TEXT: h = mix(h, &p->u.t.f, sizeof p->u.t.f); h = mix(h, p->u.t.s, strlen(p->u.t.s)); break;
      case P_POLY: case P_LINE: h = mix(h, &points[p->u.p.first], sizeof(int16_t) * 2 * p->u.p.n); break;
      case P_BITS: h = mix(h, &p->u.m.b, sizeof p->u.m.b); h = mix(h, &p->u.m.n, 2); break;
      default: break;
    }
  }
  sim_list_hash = h ? h : 1;               // 0 means "nothing drawn"
}

bool sim_text_shown(const char *s) {
  for (int i = 0; i < n_prims; i++)
    if (prims[i].type == P_TEXT && strcmp(prims[i].u.t.s, s) == 0) return true;
  return false;
}

bool sim_text_contains(const char *s) {
  for (int i = 0; i < n_prims; i++)
    if (prims[i].type == P_TEXT && strstr(prims[i].u.t.s, s)) return true;
  return false;
}
