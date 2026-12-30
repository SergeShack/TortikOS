/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Which games have achievements, over a small card and a site of its own.
 *
 *     make check-racat
 *
 * What it pins: an answer needs both halves, the list and the hash; each ROM
 * is read once; a changed one is read again; without a network nothing is said
 * that isn't known, and it is asked for later; and nothing is read while a
 * game runs. */
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#include <utime.h>

#include "../src/net.h"
#include "../src/racat.h"
#include "../src/rahash.h"

static int bad;
#define CHECK(ok, what) do { bool ok_ = (ok); \
	printf("  %s  %s\n", ok_ ? "ok  " : "FAIL", what); if (!ok_) bad++; } while (0)

/* ---------- the site ------------------------------------------------------- */

static atomic_bool online, refuse;
static atomic_int  asked;
static char        md5_mario[33], md5_z64[33], md5_gbc[33], md5_none[33];

bool net_online(void) { return online; }

long net_post_buf(const net_field *f, int n, char *out, size_t outn, int timeout_s,
                  int *http)
{
	int id = atoi(f[1].v);

	(void)timeout_s; (void)http;
	asked++;
	if (refuse || n != 2 || strcmp(f[0].v, "systemgames")) return -1;
	return snprintf(out, outn,
		"{\"Success\":true,\"Response\":[{\"ID\":1,\"Title\":\"A \\\"B\\\" [x]\","
		"\"NumAchievements\":%d,\"SupportedHashes\":[\"%s\",\"%032d\"]},"
		"{\"ID\":2,\"Title\":\"None\",\"NumAchievements\":0,\"SupportedHashes\":[\"%s\"]},"
		"{\"ID\":3,\"Title\":\"Other\",\"NumAchievements\":5,\"SupportedHashes\":[],"
		"\"UnsupportedHashes\":[\"%s\"]}]}",
		id * 10, id == 7 ? md5_mario : id == 2 ? md5_z64 : id == 6 ? md5_gbc : "",
		7, md5_none, md5_none);
}

/* ---------- the card ------------------------------------------------------- */

static char root[64], roms[96], dir[96];

static void put(const char *name, const char *data, size_t n, long mtime)
{
	char p[256];
	struct utimbuf t = { mtime, mtime };
	FILE *f;

	snprintf(p, sizeof p, "%s/%s", roms, name);
	if (!(f = fopen(p, "wb"))) { perror(p); exit(2); }
	fwrite(data, 1, n, f);
	fclose(f);
	utime(p, &t);
}

static const racat_game GAMES[] = {
	{ "NES", "NES", "mario.nes" },  { "NES", "NES", "none.nes" },
	{ "N64", "N64", "a.z64" },      { "N64", "N64", "a.v64" },
	{ "N64", "N64", "a.n64" },      { "GB", "GB", "color.gb" },
	{ "PS1", "PS1", "disc.chd" },   { "FAV", "", "mario.nes" },
};
#define NGAMES ((int)(sizeof GAMES / sizeof GAMES[0]))

static void settle(void)
{
	int i;

	for (i = 0; i < 2000 && !racat_idle(); i++) usleep(1000);
	if (!racat_idle()) { printf("  FAIL  a pass never ended\n"); exit(1); }
}

static void pass(void) { racat_begin(roms, dir, GAMES, NGAMES); settle(); }

int main(void)
{
	static const char nes[] = "NES\x1a............mario", none[] = "NES\x1a............nope!";
	static const char gbc[] = "a color game";
	static const char z64[] = "\x80\x37\x12\x40" "ABCDEFGH";
	static const char v64[] = "\x37\x80\x40\x12" "BADCFEHG";
	static const char n64[] = "\x40\x12\x37\x80" "DCBAHGFE";
	char cmd[512];
	int before;

	snprintf(root, sizeof root, "/tmp/racat-check-%ld", (long)getpid());
	snprintf(roms, sizeof roms, "%s/Roms", root);
	snprintf(dir, sizeof dir, "%s/cheevos", root);
	snprintf(cmd, sizeof cmd, "mkdir -p %s/NES %s/N64 %s/GB %s/PS1", roms, roms, roms, roms);
	if (system(cmd)) return 2;
	put("NES/mario.nes", nes, sizeof nes - 1, 1000);
	put("NES/none.nes", none, sizeof none - 1, 1000);
	put("N64/a.z64", z64, 12, 1000);
	put("N64/a.v64", v64, 12, 1000);
	put("N64/a.n64", n64, 12, 1000);
	put("GB/color.gb", gbc, sizeof gbc - 1, 1000);
	put("PS1/disc.chd", "x", 1, 1000);
	ra_md5_hex(nes + 16, sizeof nes - 17, md5_mario);
	ra_md5_hex(none + 16, sizeof none - 17, md5_none);
	ra_md5_hex(z64, 12, md5_z64);
	ra_md5_hex(gbc, sizeof gbc - 1, md5_gbc);

	printf("offline\n");
	pass();
	CHECK(racat_count("NES", "mario.nes") == -1, "nothing is said without a list");
	CHECK(asked == 0, "and nothing asked");
	CHECK(racat_wants_net(), "but it is wanted, for when there is a network");

	printf("online\n");
	online = true;
	pass();
	CHECK(racat_count("NES", "mario.nes") == 70, "a game with achievements, and how many");
	CHECK(racat_count("NES", "none.nes") == 0, "one with none, or a hash the site turns down");
	CHECK(racat_count("N64", "a.z64") == 20 && racat_count("N64", "a.v64") == 20 &&
	      racat_count("N64", "a.n64") == 20, "a Nintendo 64 game in each byte order");
	CHECK(racat_count("GB", "color.gb") == 60, "a Game Boy Color game among the Game Boy's");
	CHECK(racat_count("PS1", "disc.chd") == -1, "a disc is left out");
	CHECK(racat_count("FAV", "mario.nes") == -1, "and so is another shelf");
	CHECK(racat_changed() && !racat_changed(), "a change is told once");
	CHECK(!racat_wants_net(), "nothing more is wanted");

	printf("kept\n");
	before = asked;
	put("NES/mario.nes", none, sizeof none - 1, 1000);   /* the same size and time */
	pass();
	CHECK(asked == before, "a list is not asked for twice in a week");
	CHECK(racat_count("NES", "mario.nes") == 70, "a ROM is not read twice");
	CHECK(!racat_changed(), "and nothing is redrawn for it");
	put("NES/mario.nes", none, sizeof none - 1, 2000);
	pass();
	CHECK(racat_count("NES", "mario.nes") == 0, "a changed one is read again");

	printf("a game running\n");
	put("NES/mario.nes", nes, sizeof nes - 1, 3000);
	racat_hold(true);
	racat_begin(roms, dir, GAMES, NGAMES);
	usleep(100000);
	CHECK(!racat_idle() && racat_count("NES", "mario.nes") == 0, "nothing is read");
	racat_begin(roms, dir, GAMES, NGAMES);
	racat_hold(false);
	settle();
	CHECK(racat_count("NES", "mario.nes") == 70, "until it ends");

	printf("the site refuses\n");
	{
		char p[160];
		struct utimbuf old = { 1000, 1000 };

		snprintf(p, sizeof p, "%s/console-7.list", dir);
		utime(p, &old);
		refuse = true;
		before = asked;
		pass();
		CHECK(asked == before + 1, "a week-old list is asked for again");
		CHECK(racat_count("NES", "mario.nes") == 70, "the old one still answers");
		CHECK(!racat_wants_net(), "and the site is left alone for a while");
	}

	snprintf(cmd, sizeof cmd, "rm -rf %s", root);
	if (system(cmd)) return 2;
	printf(bad ? "%d FAILED\n" : "ok: achievements known before a game is played\n", bad);
	return bad ? 1 : 0;
}
