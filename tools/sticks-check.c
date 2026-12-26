/* The analog sticks: what their readings mean (src/stick.h, which Diatom has a
 * copy of), measuring them, and the menu's rows (src/sticks.c).
 *
 * A stick that is wrong is found with a thumb on a device, one at a time. Here
 * is one that rests off its middle and stops short of its range, turned round
 * at the rate the kernel reads one, which is what calibration is for. */
#include "../src/sticks.h"

#include <stdlib.h>
#include <unistd.h>

static int fails;
static void ck(int cond, const char *what)
{
	if (!cond) { printf("  FAIL %s\n", what); fails++; }
}

static int near(float a, float b, float by) { return fabsf(a - b) <= by; }

/* The RG353VS's, as the kernel says they are */
static void as_it_comes(stick_cal c[2])
{
	for (int s = 0; s < 2; s++)
		c[s] = (stick_cal){ { stick_axis_range(15, 1023), stick_axis_range(1023, 15) },
		                    STICK_CENTER_DEF, STICK_EDGE_DEF };
}

static void readings(void)
{
	stick_cal c[2];
	float v[2];
	int at, was;

	printf("what the readings mean:\n");
	as_it_comes(c);
	ck(c[0].a[0].lo == 15 && c[0].a[0].mid == 519 && c[0].a[0].hi == 1023 &&
	   c[0].a[1].lo == 15, "a range, whichever way round it is given");
	stick_apply(&c[0], 519, 519, v);
	ck(v[0] == 0.0f && v[1] == 0.0f, "nothing at rest");
	stick_apply(&c[0], 495, 539, v);
	ck(v[0] == 0.0f && v[1] == 0.0f, "nor where a real one rests");
	stick_apply(&c[0], 1023, 519, v);
	ck(near(v[0], 1, 0.001f) && v[1] == 0.0f, "all the way right");
	stick_apply(&c[0], 519, 15, v);
	ck(v[0] == 0.0f && near(v[1], -1, 0.001f), "all the way up");
	stick_apply(&c[0], 519 + 454, 519, v);
	ck(near(v[0], 1, 0.002f), "and all of it by 90% of the way");
	stick_apply(&c[0], 5000, -5000, v);
	ck(v[0] == 1.0f && v[1] == -1.0f, "never past the end");

	/* What Diatom did before there were settings */
	for (at = 15; at <= 1023; at += 7) {
		float x = (at - 519.0f) / 504.0f, y = (700 - 519.0f) / 504.0f;
		float len = sqrtf(x * x + y * y);
		float k = len <= 0.15f ? 0.0f : (len - 0.15f) / 0.75f / len;

		stick_apply(&c[0], at, 700, v);
		if (!near(v[0], fmaxf(-1, fminf(1, x * k)), 0.0001f) ||
		    !near(v[1], fmaxf(-1, fminf(1, y * k)), 0.0001f)) break;
	}
	ck(at > 1023, "with nothing changed, what it was before the settings");

	c[0].center = 0; c[0].edge = 0;
	stick_apply(&c[0], 519 + 50, 519, v);
	ck(near(v[0], 50 / 504.0f, 0.001f), "no dead zones: as pushed");
	c[0].center = STICK_CENTER_MAX; c[0].edge = STICK_EDGE_MAX;
	stick_apply(&c[0], 1023, 519, v);
	ck(near(v[0], 1, 0.001f), "the widest of both still reaches the end");
	memset(c, 0, sizeof c);
	stick_apply(&c[0], 100, 100, v);
	ck(v[0] == 0.0f && v[1] == 0.0f, "no range at all: nothing, and no fault");

	was = 0;
	ck(stick_way(0.45f, was) == 0, "a d-pad: not yet at 45%");
	was = stick_way(0.5f, was);
	ck(was == 1 && stick_way(0.45f, was) == 1, "pressed at half, held at 45%");
	ck(stick_way(0.39f, was) == 0, "let go below 40%");
	ck(stick_way(-0.45f, was) == 0, "and not held by the other side");
	ck(stick_way(-0.7f, was) == -1, "straight across to the other");
}

static void text(void)
{
	stick_cal c[2], was[2], r;
	char t[96], path[] = "/tmp/sticks-check-XXXXXX";
	FILE *f;
	int fd;

	printf("kept as text:\n");
	as_it_comes(c);
	c[0] = (stick_cal){ { { 133, 495, 905 }, { 140, 539, 890 } }, 8, 12 };
	stick_format(&c[0], true, t, sizeof t);
	as_it_comes(was);
	r = was[0];
	ck(stick_parse(t, &r) && !memcmp(&r, &c[0], sizeof r), "a calibrated one, there and back");
	c[1].center = 20;
	stick_format(&c[1], false, t, sizeof t);
	r = was[0];
	ck(!stick_parse(t, &r) && r.center == 20 && r.a[0].hi == 1023,
	   "dead zones alone leave it as it comes");
	{
		static const char *const bad[] = {
			"", "x", "15", "15 10 1 2 3", "-1 10", "99 10", "15 99",
			"15 10 500 400 900 1 2 3", "15 10 1 2 3 5 5 9",
		};
		size_t i;
		int ok = 1;

		for (i = 0; i < sizeof bad / sizeof bad[0]; i++) {
			r = was[0];
			if (stick_parse(bad[i], &r) || memcmp(&r, &was[0], sizeof r)) ok = 0;
		}
		ck(ok, "and nonsense changes nothing");
	}
	if ((fd = mkstemp(path)) < 0 || !(f = fdopen(fd, "w"))) { ck(0, "a file"); return; }
	fprintf(f, "left 8 12 133 495 905 140 539 890\nright 20 10\nsomething else\n");
	fclose(f);
	as_it_comes(was);
	stick_file_read(path, was);
	ck(!memcmp(&was[0], &c[0], sizeof c[0]) && was[1].center == 20 && was[1].a[0].lo == 15,
	   "Diatom's file, a line a stick");
	unlink(path);
	as_it_comes(was);
	r = was[0];
	stick_file_read(path, was);
	ck(!memcmp(&was[0], &r, sizeof r), "no file: as they come");
}

/* A stick resting at mx, my that gets as far as `reach` each way */
static void put(int raw[2], int mx, int my, double turn, double reach)
{
	raw[0] = mx + (int)lround(cos(turn * 2 * M_PI) * reach) + rand() % 7 - 3;
	raw[1] = my + (int)lround(sin(turn * 2 * M_PI) * reach) + rand() % 7 - 3;
}

static void measuring(void)
{
	stick_cal c[2], got;
	stick_measure m;
	int raw[2][2], i;
	unsigned now = 5000;
	float v[2];

	printf("calibrating:\n");
	as_it_comes(c);
	sc_begin(&m, c);
	for (i = 0; i < 60; i++, now += 60) {        /* held aside, and still */
		put(raw[0], 900, 519, 0, 0);
		put(raw[1], 519, 519, 0, 0);
		sc_sample(&m, raw, now);
	}
	ck(m.step == SC_REST && sc_progress(&m, 0, now) == 0.0f, "a stick held aside isn't at rest");
	for (i = 0; i < 60; i++, now += 60) {        /* moving about the middle */
		put(raw[0], 519, 519, i / 9.0, 90);
		put(raw[1], 519, 519, 0, 0);
		sc_sample(&m, raw, now);
	}
	ck(m.step == SC_REST, "nor is one still moving");
	for (i = 0; i < 30 && m.step == SC_REST; i++, now += 60) {
		put(raw[0], 480, 550, 0, 0);
		put(raw[1], 530, 500, 0, 0);
		sc_sample(&m, raw, now);
	}
	ck(m.step == SC_TURN && i * 60 >= SC_REST_MS && i * 60 < SC_REST_MS + 200,
	   "both let go: measured in its time");
	ck(!sc_stick_done(&m, 0) && !sc_result(&m, 0, &got), "nothing to save yet");
	for (i = 0; i < 100; i++, now += 60) {       /* only near the middle */
		put(raw[0], 480, 550, i / 20.0, 200);
		put(raw[1], 530, 500, 0, 0);
		sc_sample(&m, raw, now);
	}
	ck(sc_progress(&m, 0, now) == 0.0f, "round the middle isn't round the edge");
	for (i = 0; i < 400 && !sc_stick_done(&m, 0); i++, now += 60) {   /* a turn a second */
		put(raw[0], 480, 550, i / 16.7, 380);
		put(raw[1], 530, 500, 0, 0);
		sc_sample(&m, raw, now);
	}
	ck(i > 30 && i < 60, "two turns and it is done, at a turn a second");
	ck(m.step == SC_TURN && !sc_stick_done(&m, 1), "the other one is waited for");
	got = c[0];
	got.center = 7;
	ck(sc_result(&m, 0, &got) && abs(got.a[0].lo - 100) < 15 && abs(got.a[0].mid - 480) < 4 &&
	   abs(got.a[0].hi - 860) < 15 && abs(got.a[1].mid - 550) < 4 && got.center == 7,
	   "its rest and its ends, the dead zones as they were");
	for (i = 0; i < 400 && m.step != SC_DONE; i++, now += 60) {   /* the other way, fast */
		put(raw[0], 480, 550, 0, 0);
		put(raw[1], 530, 500, -i / 8.0, 380);
		sc_sample(&m, raw, now);
	}
	ck(m.step == SC_DONE, "a quick one the other way ends it too");

	/* What it is for */
	stick_apply(&c[0], 100, 550, v);
	ck(v[0] > -1.0f, "as it comes that stick stops short");
	sc_result(&m, 0, &got);
	got.center = STICK_CENTER_DEF;
	stick_apply(&got, 100, 550, v);
	ck(v[0] == -1.0f, "and calibrated it gets there");
	stick_apply(&got, 860, 550, v);
	ck(v[0] == 1.0f, "both ways");
}

static void rows(void)
{
	sticks_ui u;
	menu_row r[ST_ROWS];
	int n, i;

	printf("the rows:\n");
	memset(&u, 0, sizeof u);
	as_it_comes(u.cal);
	n = sticks_build(&u, r, ST_ROWS);
	ck(n == ST_ROWS && !sticks_build(&u, r, ST_ROWS - 1), "they fit or there are none");
	ck(!strcmp(r[ST_CALIBRATE].value, "not done") && !strcmp(r[ST_L_CENTER].value, "15%") &&
	   !strcmp(r[ST_R_EDGE].value, "10%"), "as they come");
	ck(!r[ST_RESET].live, "nothing to reset");
	ck(sticks_step(&u, ST_R_EDGE, 1) == 1 && u.cal[1].edge == 11 && u.cal[0].edge == 10,
	   "a dead zone is one stick's");
	n = sticks_build(&u, r, ST_ROWS);
	ck(r[ST_RESET].live, "and now there is something to reset");
	for (i = 0; i < 100; i++) sticks_step(&u, ST_L_CENTER, 1);
	ck(u.cal[0].center == STICK_CENTER_MAX, "up to its most");
	for (i = 0; i < 100; i++) sticks_step(&u, ST_L_CENTER, -1);
	ck(u.cal[0].center == 0, "down to none");
	ck(sticks_step(&u, ST_TEST, 1) == -1 && sticks_step(&u, ST_RESET, -1) == -1,
	   "the other rows have no number");
	u.calibrated[1] = true;
	sticks_build(&u, r, ST_ROWS);
	ck(!strcmp(r[ST_CALIBRATE].value, "right only"), "one calibrated says which");
}

int main(void)
{
	srand(1);
	readings();
	text();
	measuring();
	rows();
	if (fails) { printf("%d failed\n", fails); return 1; }
	printf("ok\n");
	return 0;
}
