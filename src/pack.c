/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "pack.h"

#include <ctype.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include "atomic.h"

#define UNFINISHED "unfinished"

/* A name that goes into a path and an address: letters, digits, . _ - and no
 * dot first */
static bool plain(const char *s)
{
	if (!*s || *s == '.') return false;
	for (; *s; s++)
		if (!isalnum((unsigned char)*s) && !strchr("._-", *s)) return false;
	return true;
}

static bool sha_ok(const char *s)
{
	return strlen(s) == 64 && strspn(s, "0123456789abcdef") == 64;
}

static bool keep(char *out, size_t n, const char *v)
{
	return snprintf(out, n, "%s", v) < (int)n;
}

static bool info_read(const char *path, const char *core, pack_info *p)
{
	char line[256];
	bool fits = true;
	FILE *f = fopen(path, "r");

	memset(p, 0, sizeof *p);
	if (!f) return false;
	while (fgets(line, sizeof line, f)) {
		char *v = strchr(line, '=');

		line[strcspn(line, "\r\n")] = '\0';
		if (!v) continue;
		*v++ = '\0';
		if      (!strcmp(line, "version"))  fits &= keep(p->version, sizeof p->version, v);
		else if (!strcmp(line, "file"))     fits &= keep(p->file, sizeof p->file, v);
		else if (!strcmp(line, "sha256"))   fits &= keep(p->sha256, sizeof p->sha256, v);
		else if (!strcmp(line, "size"))     p->size = atoll(v);
		else if (!strcmp(line, "unpacked")) p->unpacked = atoll(v);
	}
	fclose(f);
	return fits && keep(p->core, sizeof p->core, core) && plain(p->version) &&
	       plain(p->file) && sha_ok(p->sha256) && p->size > 0 && p->unpacked > 0;
}

static void mark_path(const char *root, const char *core, char *out, size_t n)
{
	snprintf(out, n, "%s/cores/%s/PACK", root, core);
}

pack_state pack_look(const char *root, const char *core, pack_info *out)
{
	char path[1024], have[40] = "";
	FILE *f;

	if (!plain(core)) return PACK_NONE;
	snprintf(path, sizeof path, "%s/packs/%s", root, core);
	if (!info_read(path, core, out)) return PACK_NONE;

	snprintf(path, sizeof path, "%s/cores/%s_libretro.so", root, core);
	if (access(path, R_OK) != 0) return PACK_MISSING;
	mark_path(root, core, path, sizeof path);
	if ((f = fopen(path, "r"))) {
		if (fgets(have, sizeof have, f)) have[strcspn(have, "\r\n")] = '\0';
		fclose(f);
	}
	if (!strcmp(have, UNFINISHED)) return PACK_MISSING;
	return strcmp(have, out->version) ? PACK_OLD : PACK_READY;
}

void pack_url(const pack_info *p, const char *version, const char *device,
              char *out, size_t n)
{
	snprintf(out, n, "%sv%s-%s/%s", PACK_FILES, version, device, p->file);
}

static bool mark(const char *root, const pack_info *p, const char *what)
{
	char path[1024];
	FILE *f;

	mark_path(root, p->core, path, sizeof path);
	if (!(f = atomic_open(path, 0644))) return false;
	fprintf(f, "%s\n", what);
	return atomic_commit(f, path);
}

bool pack_begin(const char *root, const pack_info *p)
{
	char path[1024];

	snprintf(path, sizeof path, "%s/cores/%s", root, p->core);
	if (mkdir(path, 0755) != 0 && errno != EEXIST) return false;
	return mark(root, p, UNFINISHED);
}

bool pack_finish(const char *root, const pack_info *p)
{
	char path[1024];

	snprintf(path, sizeof path, "%s/cores/%s_libretro.so", root, p->core);
	return access(path, R_OK) == 0 && mark(root, p, p->version);
}
