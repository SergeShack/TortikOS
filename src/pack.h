/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef TORTOS_PACK_H
#define TORTOS_PACK_H

#include <stdbool.h>
#include <stddef.h>

#include "name.h"

/* A core that isn't on the card until somebody wants it. ScummVM is more than
 * all the other cores together, so it is a file of the release by itself, and
 * the launcher downloads it the first time its shelf is opened.
 *
 * TortOS/packs/<core> says which file: key=value lines the build writes
 * (mk/payload.sh), with the pack's version, its size and its SHA-256. The pack
 * is a .tar.xz of what goes into cores/. Its version is its own and not
 * TortOS's, so an update of the system downloads it again only when it has
 * changed: the version unpacked is kept in cores/<core>/PACK.
 *
 * Nothing here draws or downloads. The screen is main.c's pack_screen. */

/* Where the packs are: beside the image, in this version's own release */
#ifndef PACK_FILES
#define PACK_FILES "https://github.com/" UPDATE_REPO "/releases/download/"
#endif

typedef struct {
	char      core[32];      /* "scummvm" */
	char      version[32];   /* "2026.4.0-1" */
	char      file[96];      /* TortikOS-scummvm-2026.4.0-1.tar.xz */
	long long size;          /* the file's, in bytes */
	long long unpacked;      /* and of what is in it */
	char      sha256[65];
} pack_info;

typedef enum {
	PACK_NONE,      /* this core isn't a pack: it came with the card */
	PACK_MISSING,   /* not on the card, or its unpacking was cut short */
	PACK_OLD,       /* on the card and working, but of another version */
	PACK_READY,
} pack_state;

/* What packs/<core> under root (the TortOS folder) says, and how the core
 * stands. PACK_NONE when there is no such file, or it won't read. */
pack_state pack_look(const char *root, const char *core, pack_info *out);

/* The file's address in the release of this version, for this device */
void pack_url(const pack_info *p, const char *version, const char *device,
              char *out, size_t n);

/* Unpacking, between these two: a card that loses power halfway has a pack
 * that isn't finished, and pack_look says it is missing. */
bool pack_begin(const char *root, const pack_info *p);
bool pack_finish(const char *root, const pack_info *p);

#endif
