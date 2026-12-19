/* GrimoireVNA: the screen settings kept in DipStick's config flags, until the GVC1 settings record (T042). GPL v3 or later. */
// DipStick stored these in config._reserved[1]; reading them from the same bits keeps a unit's
// settings through the change of firmware (FR-005).
#ifndef UIFLAGS_H
#define UIFLAGS_H

#define UI_FLAGS          (config._reserved[1])
#define UI_FLAG_ROT_ALT   0x01      // portrait the other way up (ports at the bottom)
#define UI_FLAG_JOG_REV   0x02      // the jog's direction reversed (Settings)

#endif
