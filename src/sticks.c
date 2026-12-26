/* SPDX-License-Identifier: GPL-3.0-or-later */
/* See sticks.h. No SDL, deliberately. */
#include "sticks.h"

#include <stdlib.h>

/* ---- measuring ---- */

/* How much an axis may wander and still be at rest, as a part of its range:
 * the readings of a stick nobody touches move by a few of 1000. */
#define REST_WANDER 25     /* a 25th, 4% */
/* How far from the range's middle a stick can rest and still be a stick
 * nobody is holding: a third of the way to the edge */
#define REST_OFF    3

static int half(const stick_axis *a) { return (a->hi - a->lo) / 2; }

static void rest_begin(stick_measure *m)
{
	m->timing = false;
	m->n = 0;
	memset(m->sum, 0, sizeof m->sum);
}

void sc_begin(stick_measure *m, const stick_cal as_it_comes[2])
{
	memset(m, 0, sizeof *m);
	m->step = SC_REST;
	m->from[0] = as_it_comes[0];
	m->from[1] = as_it_comes[1];
	m->sector[0] = m->sector[1] = -1;
}

static void rest_sample(stick_measure *m, const int raw[2][2], unsigned now)
{
	int s, i;

	for (s = 0; s < 2; s++)
		for (i = 0; i < 2; i++) {
			const stick_axis *a = &m->from[s].a[i];

			/* held aside: not at rest, however still */
			if (abs(raw[s][i] - a->mid) > half(a) / REST_OFF) {
				rest_begin(m);
				return;
			}
		}
	if (!m->timing) {
		rest_begin(m);
		m->timing = true;
		m->since = now;
		memcpy(m->lo, raw, sizeof m->lo);
		memcpy(m->hi, raw, sizeof m->hi);
	}
	for (s = 0; s < 2; s++)
		for (i = 0; i < 2; i++) {
			if (raw[s][i] < m->lo[s][i]) m->lo[s][i] = raw[s][i];
			if (raw[s][i] > m->hi[s][i]) m->hi[s][i] = raw[s][i];
			if (m->hi[s][i] - m->lo[s][i] > 2 * half(&m->from[s].a[i]) / REST_WANDER) {
				rest_begin(m);
				return;
			}
			m->sum[s][i] += raw[s][i];
		}
	m->n++;
	if (now - m->since < SC_REST_MS) return;
	for (s = 0; s < 2; s++)
		for (i = 0; i < 2; i++) {
			m->rest[s][i] = (int)(m->sum[s][i] / m->n);
			m->lo[s][i] = m->hi[s][i] = m->rest[s][i];
		}
	m->step = SC_TURN;
}

static void turn_sample(stick_measure *m, const int raw[2][2])
{
	int s, i;

	for (s = 0; s < 2; s++) {
		float x = (float)(raw[s][0] - m->rest[s][0]) / (float)half(&m->from[s].a[0]);
		float y = (float)(raw[s][1] - m->rest[s][1]) / (float)half(&m->from[s].a[1]);
		int at;

		for (i = 0; i < 2; i++) {
			if (raw[s][i] < m->lo[s][i]) m->lo[s][i] = raw[s][i];
			if (raw[s][i] > m->hi[s][i]) m->hi[s][i] = raw[s][i];
		}
		if (x * x + y * y < 0.5f * 0.5f) {
			m->sector[s] = -1;
			continue;
		}
		at = (int)floorf((atan2f(y, x) / (2.0f * (float)M_PI) + 1.0f) * SC_SECTORS + 0.5f)
		     % SC_SECTORS;
		if (at != m->sector[s]) m->laps[s][at]++;
		m->sector[s] = at;
	}
	if (sc_stick_done(m, 0) && sc_stick_done(m, 1)) m->step = SC_DONE;
}

void sc_sample(stick_measure *m, const int raw[2][2], unsigned now)
{
	if (m->step == SC_REST)      rest_sample(m, raw, now);
	else if (m->step == SC_TURN) turn_sample(m, raw);
}

float sc_progress(const stick_measure *m, int stick, unsigned now)
{
	int k, got = 0;

	if (m->step == SC_DONE) return 1.0f;
	if (m->step == SC_REST) {
		float f = m->timing ? (float)(now - m->since) / SC_REST_MS : 0.0f;
		return f > 1.0f ? 1.0f : f;
	}
	for (k = 0; k < SC_SECTORS; k++)
		got += m->laps[stick][k] < SC_LAPS ? m->laps[stick][k] : SC_LAPS;
	return (float)got / (SC_SECTORS * SC_LAPS);
}

bool sc_stick_done(const stick_measure *m, int stick)
{
	int k;

	if (m->step == SC_REST) return false;
	for (k = 0; k < SC_SECTORS; k++)
		if (m->laps[stick][k] < SC_LAPS) return false;
	return true;
}

bool sc_result(const stick_measure *m, int stick, stick_cal *out)
{
	int i;

	if (!sc_stick_done(m, stick)) return false;
	for (i = 0; i < 2; i++)
		out->a[i] = (stick_axis){ m->lo[stick][i], m->rest[stick][i], m->hi[stick][i] };
	return true;
}

/* ---- the rows ---- */

/* The dead zone a row is about, NULL for the rows that aren't one */
static int *zone(sticks_ui *u, int row, int *stick, int *max)
{
	*stick = row == ST_R_CENTER || row == ST_R_EDGE;
	switch (row) {
	case ST_L_CENTER: case ST_R_CENTER:
		*max = STICK_CENTER_MAX;
		return &u->cal[*stick].center;
	case ST_L_EDGE: case ST_R_EDGE:
		*max = STICK_EDGE_MAX;
		return &u->cal[*stick].edge;
	default:
		return NULL;
	}
}

int sticks_build(sticks_ui *u, menu_row *out, int max)
{
	static const char *const names[4] = {
		"Left Dead Zone", "Left Edge Zone", "Right Dead Zone", "Right Edge Zone",
	};
	int i, stick, top;

	if (max < ST_ROWS) return 0;
	out[ST_CALIBRATE] = (menu_row){ "Calibrate",
		u->calibrated[0] && u->calibrated[1] ? "done"
		: u->calibrated[0] ? "left only" : u->calibrated[1] ? "right only"
		: "not done", true };
	out[ST_TEST] = (menu_row){ "Test Sticks", NULL, true };
	for (i = 0; i < 4; i++) {
		snprintf(u->vals[i], sizeof u->vals[i], "%d%%",
		         *zone(u, ST_L_CENTER + i, &stick, &top));
		out[ST_L_CENTER + i] = (menu_row){ names[i], u->vals[i], true };
	}
	out[ST_RESET] = (menu_row){ "Factory Settings", NULL, sticks_changed(u) };
	return ST_ROWS;
}

int sticks_step(sticks_ui *u, int sel, int dir)
{
	int stick, max, v, *z = zone(u, sel, &stick, &max);

	if (!z || !dir) return -1;
	v = *z + (dir > 0 ? 1 : -1);
	if (v < 0 || v > max) return -1;
	*z = v;
	return stick;
}

bool sticks_changed(const sticks_ui *u)
{
	int s;

	for (s = 0; s < 2; s++)
		if (u->calibrated[s] || u->cal[s].center != STICK_CENTER_DEF ||
		    u->cal[s].edge != STICK_EDGE_DEF) return true;
	return false;
}
