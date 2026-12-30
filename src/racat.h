/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef TORTOS_RACAT_H
#define TORTOS_RACAT_H

#include <stdbool.h>

/* Which games on the card have achievements, known before any of them has been
 * played.
 *
 * RetroAchievements answers one request per console with every game it knows:
 * the hashes that identify it and how many achievements it has. That is kept
 * on the card for a week. The other half is this card's own hashes, which are
 * read from the ROMs once each and kept too, by size and time, so a game is
 * read again only when its file changes.
 *
 * All of it happens on one worker thread. Nothing here waits, and nothing here
 * knows about SDL - tools/racat-check.c drives it with a network of its own. */

typedef struct {
	const char *tag;      /* systems.cfg's: NES, SFC, MD */
	const char *folder;   /* under Roms/ */
	const char *file;     /* under that */
} racat_game;

/* Look the library over. `games` is copied. A pass still running gives way to
 * this one, and keeps what it had worked out. Games of systems with no hash
 * rule here (discs, ScummVM) are left out. */
void racat_begin(const char *roms, const char *cache_dir,
                 const racat_game *games, int n);

/* While a game runs: the card and the processor are the game's. The worker
 * stops at the end of the file it is on. */
void racat_hold(bool hold);

/* How many achievements a game has: 0 for none, -1 when it isn't known (yet).
 * Cheap enough for every frame. */
int racat_count(const char *tag, const char *file);

/* True once after any answer changed, so the caller knows to draw. */
bool racat_changed(void);

/* No pass is running. */
bool racat_idle(void);

/* The last pass went without a list it should have had, and it is time to ask
 * for it again: at once after having been offline, half an hour after the
 * site refused. */
bool racat_wants_net(void);

#endif
