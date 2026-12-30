/* The shape of a game's picture on a television: one setting for every console,
 * as it is the screen's and not the game's. Diatom draws it (its SETTV); the
 * menus stay 4:3. */
#ifndef TVPIC_H
#define TVPIC_H

#include <string.h>

typedef struct { const char *wire, *label; } tv_pic;

/* Original is the game's own shape at the screen's full height. The other two
 * widen a 4:3 game by a sixth and by a third. */
static const tv_pic TV_PICS[] = {
	{ "original", "Original"   },
	{ "wide",     "Wider 14:9" },
	{ "full",     "Full 16:9"  },
};
#define TV_PIC_COUNT ((int)(sizeof TV_PICS / sizeof TV_PICS[0]))

/* Which one a name is; Original for one it does not know */
static inline int tv_pic_parse(const char *wire)
{
	int i;

	for (i = 0; i < TV_PIC_COUNT; i++)
		if (!strcmp(TV_PICS[i].wire, wire)) return i;
	return 0;
}

static inline int tv_pic_step(int i, int d)
{
	return (i + d + TV_PIC_COUNT) % TV_PIC_COUNT;
}

#endif
