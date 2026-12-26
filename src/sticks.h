/* SPDX-License-Identifier: GPL-3.0-or-later */
/* MENU > Analog Sticks, minus the screen: measuring the sticks, the rows, and
 * the settings' text. No SDL and no device, so tools/sticks-check.c can put a
 * stick through it. What the readings mean is stick.h's, which Diatom shares. */
#ifndef TORTOS_STICKS_H
#define TORTOS_STICKS_H

#include "menu.h"
#include "stick.h"

/* ---- measuring ---- */

/* Two steps, both sticks at once. Let go of them: where each settles is its
 * rest. Then turn each around its edge: how far each axis gets, both ways.
 *
 * A stick is done once it has been all the way round twice, by twelfths of a
 * turn, well out from the middle. Twice, because the first time round finds
 * the edge and is seldom on it the whole way. The kernel reads the sticks
 * about 16 times a second, so finer than this a quick turn would skip some. */
#define SC_SECTORS  12
#define SC_LAPS     2
#define SC_REST_MS  1200   /* how long both must lie still */

typedef enum { SC_REST, SC_TURN, SC_DONE } sc_step;

typedef struct {
	sc_step   step;
	stick_cal from[2];           /* as they come: what "well out" is measured by */
	/* at rest */
	bool      timing;
	unsigned  since;
	int       lo[2][2], hi[2][2];   /* by stick, by axis; the same in the turn */
	long      sum[2][2];
	int       n;
	int       rest[2][2];
	/* turning */
	int       laps[2][SC_SECTORS];
	int       sector[2];         /* where each is now, -1 near the middle */
} stick_measure;

void sc_begin(stick_measure *m, const stick_cal as_it_comes[2]);

/* One reading of both sticks, raw[stick][axis], at `now` ms */
void sc_sample(stick_measure *m, const int raw[2][2], unsigned now);

/* How far along a stick is in the step it is in, 0 to 1 */
float sc_progress(const stick_measure *m, int stick, unsigned now);

/* Whether a stick has been round, and what was measured into `out`, its dead
 * zones left as they are */
bool sc_stick_done(const stick_measure *m, int stick);
bool sc_result(const stick_measure *m, int stick, stick_cal *out);

/* ---- the rows ---- */

typedef enum {
	ST_CALIBRATE, ST_TEST,
	ST_L_CENTER, ST_L_EDGE, ST_R_CENTER, ST_R_EDGE,
	ST_RESET, ST_ROWS
} st_row;

typedef struct {
	stick_cal cal[2];
	bool      calibrated[2];
	char      vals[4][8];
} sticks_ui;

/* The rows, all ST_ROWS of them and no footer: they fill the panel as it is */
int sticks_build(sticks_ui *u, menu_row *out, int max);

/* Left or right on a dead zone's row. Returns which stick changed, -1 none. */
int sticks_step(sticks_ui *u, int sel, int dir);

/* Whether anything differs from the sticks as they come */
bool sticks_changed(const sticks_ui *u);

#endif
