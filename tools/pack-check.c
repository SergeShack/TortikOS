/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Does the launcher know a core that is downloaded from one that came with the
 * card, a finished one from one cut short, and a bad description from a good one?
 *
 *     make check-pack
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#include "../src/pack.h"

static int failures;

#define CHECK(cond)                                                           \
	do {                                                                      \
		if (!(cond)) { printf("  FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); failures++; } \
	} while (0)

#define SHA "ede7fc5eb279b7e51d936dd4f0deef3d5e7af26e6f9d070deb012f48ffd9a624"
#define GOOD "version=1.2-1\nfile=T-x-1.2-1.tar.xz\nsize=10\nunpacked=20\nsha256=" SHA "\n"

static char root[] = "/tmp/pack-check.XXXXXX";

static void put(const char *name, const char *text)
{
	char path[512];
	FILE *f;

	snprintf(path, sizeof path, "%s/%s", root, name);
	if (!(f = fopen(path, "w"))) { perror(path); exit(1); }
	fputs(text, f);
	fclose(f);
}

static void dir(const char *name)
{
	char path[512];

	snprintf(path, sizeof path, "%s/%s", root, name);
	mkdir(path, 0755);
}

int main(void)
{
	pack_info p;
	char url[512];

	if (!mkdtemp(root)) return 1;
	dir("packs"); dir("cores");

	CHECK(pack_look(root, "x", &p) == PACK_NONE);
	put("packs/x", GOOD);
	CHECK(pack_look(root, "x", &p) == PACK_MISSING);
	CHECK(p.size == 10 && p.unpacked == 20 && !strcmp(p.core, "x"));
	pack_url(&p, "3.5.0", "rk3566", url, sizeof url);
	CHECK(!strcmp(url, "https://github.com/" UPDATE_REPO
	                   "/releases/download/v3.5.0-rk3566/T-x-1.2-1.tar.xz"));

	/* Unpacked, but the power went before the end */
	CHECK(pack_begin(root, &p));
	CHECK(!pack_finish(root, &p));
	put("cores/x_libretro.so", "elf");
	CHECK(pack_look(root, "x", &p) == PACK_MISSING);
	CHECK(pack_finish(root, &p));
	CHECK(pack_look(root, "x", &p) == PACK_READY);

	/* The system was updated, and has another */
	put("packs/x", "version=1.3-1\nfile=T-x-1.3-1.tar.xz\nsize=10\nunpacked=20\nsha256=" SHA "\n");
	CHECK(pack_look(root, "x", &p) == PACK_OLD);

	/* Nothing that could leave its folder, or that can't be checked */
	put("packs/x", "version=1\nfile=../x\nsize=10\nunpacked=20\nsha256=" SHA "\n");
	CHECK(pack_look(root, "x", &p) == PACK_NONE);
	put("packs/x", "version=1\nfile=x\nsize=10\nunpacked=20\nsha256=abc\n");
	CHECK(pack_look(root, "x", &p) == PACK_NONE);
	put("packs/x", "version=1\nfile=x\nunpacked=20\nsha256=" SHA "\n");
	CHECK(pack_look(root, "x", &p) == PACK_NONE);
	CHECK(pack_look(root, "../x", &p) == PACK_NONE);

	if (!failures) printf("  ok   packs\n");
	return failures != 0;
}
