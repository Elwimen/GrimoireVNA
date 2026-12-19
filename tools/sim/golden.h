/* Modified for GrimoireVNA: moved from DipStick tools/sim/golden.h (DT-2.0 test 7 + overlay-poc ae8c9b8); the 32-bit FNV-1a of GrimoireVNA's golden.txt kept, so its hashes stay valid. See CREDITS.md. */
/*
 * Screenshot fingerprints for the simulator.
 *
 * Every screenshot's pixels are hashed (FNV-1a, 32 bit, over the RGB565 pixels as the PC stores
 * them, low byte first). With --check FILE the run fails if any screenshot differs from the
 * fingerprint stored in FILE, or is missing from it: a refactor that should not change the
 * screen proves it. --update FILE rewrites FILE after a change that is meant to change the
 * screen (look at the screenshots first). Without either option nothing is compared.
 */
#pragma once
#include <stdio.h>
#include <stdint.h>
#include <string.h>

#define GOLDEN_MAX 256
static struct { char name[48]; uint32_t hash; } golden_got[GOLDEN_MAX];
static int golden_n;

static uint32_t golden_hash(const void *p, size_t n) {
  const uint8_t *b = p;
  uint32_t h = 2166136261u;
  while (n--) { h ^= *b++; h *= 16777619u; }
  return h;
}

// Call for each screenshot, with its name as out/<name>.ppm has it
static void golden_add(const char *name, uint32_t hash) {
  if (golden_n >= GOLDEN_MAX) { printf("  FAIL golden: more than %d screenshots\n", GOLDEN_MAX); return; }
  snprintf(golden_got[golden_n].name, sizeof golden_got[0].name, "%s", name);
  golden_got[golden_n++].hash = hash;
}

// Call at the end: returns the number of differences (0 if not checking)
static int golden_finish(int argc, char **argv) {
  const char *file = NULL;
  int update = 0;
  for (int i = 1; i + 1 < argc; i++) {
    if (!strcmp(argv[i], "--check")) file = argv[i + 1];
    if (!strcmp(argv[i], "--update")) { file = argv[i + 1]; update = 1; }
  }
  if (!file) return 0;
  if (update) {
    FILE *f = fopen(file, "w");
    if (!f) { printf("golden: can't write %s\n", file); return 1; }
    for (int i = 0; i < golden_n; i++) fprintf(f, "%s %08x\n", golden_got[i].name, golden_got[i].hash);
    fclose(f);
    printf("golden: %d screenshots written\n", golden_n);
    return 0;
  }
  FILE *f = fopen(file, "r");
  if (!f) { printf("golden: can't read %s\n", file); return 1; }
  int bad = 0, seen = 0;
  char name[64]; unsigned h;
  while (fscanf(f, "%63s %x", name, &h) == 2) {
    seen++;
    int found = 0;
    for (int i = 0; i < golden_n; i++) {
      if (strcmp(golden_got[i].name, name)) continue;
      found = 1;
      if (golden_got[i].hash != h) { printf("  FAIL screen changed: %s\n", name); bad++; }
    }
    if (!found) { printf("  FAIL screen missing: %s\n", name); bad++; }
  }
  fclose(f);
  if (seen != golden_n) { printf("  FAIL %d screenshots, %d fingerprints\n", golden_n, seen); bad++; }
  printf("golden: %d screenshots compared, %d different\n", golden_n, bad);
  return bad;
}
