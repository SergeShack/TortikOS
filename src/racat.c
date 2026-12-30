/* SPDX-License-Identifier: GPL-3.0-or-later */
/* See racat.h. */
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/resource.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

#include "atomic.h"
#include "net.h"
#include "racat.h"
#include "rahash.h"
#include "rajson.h"

#define LIST_AGE     (7 * 24 * 3600)
#define REFUSED_WAIT (30 * 60)
#define BODY_MAX     (16u << 20)
#define SAVE_EVERY   32

/* RetroAchievements' console ids, two where a folder holds two kinds of game */
static const struct { const char *tag; int id[2]; } CONSOLES[] = {
	{ "NES", { 7, 81 } },     /* and the Famicom Disk System */
	{ "SMS", { 11, 0 } },
	{ "GB",  { 4, 6 } },
	{ "GBC", { 6, 4 } },
	{ "MD",  { 1, 0 } },
	{ "PCE", { 8, 0 } },
	{ "GG",  { 15, 0 } },
	{ "SFC", { 3, 0 } },
	{ "NGP", { 14, 0 } },
	{ "NGPC", { 14, 0 } },
	{ "GBA", { 5, 0 } },
	{ "32X", { 10, 0 } },
	{ "N64", { 2, 0 } },
};
#define NCONSOLES ((int)(sizeof CONSOLES / sizeof CONSOLES[0]))

typedef struct { char md5[33]; int count; } known;
typedef struct { known *v; int n; bool have; } list;

typedef struct {
	char *folder, *file;
	int   con;                /* into CONSOLES */
	long  size, mtime;
	char  md5[33];            /* empty: not hashed */
	bool  failed;             /* read, and there is no hash to be had */
} game;

typedef struct { char *roms, *dir; game *g; int n; } job;

static pthread_mutex_t g_lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t  g_wake = PTHREAD_COND_INITIALIZER;
static bool  g_started, g_busy, g_hold, g_changed, g_missing;
static time_t g_refused;      /* monotonic, 0 when the site last answered */
static job  *g_next;

/* The answers, by tag and file. Open addressing, at most half full. */
typedef struct { char *key; int count; } slot;
static slot *g_tab;
static int   g_cap, g_used;

static int con_of(const char *tag)
{
	int i;

	for (i = 0; tag && i < NCONSOLES; i++)
		if (!strcmp(CONSOLES[i].tag, tag)) return i;
	return -1;
}

static time_t mono(void)
{
	struct timespec ts;

	clock_gettime(CLOCK_MONOTONIC, &ts);
	return ts.tv_sec + 1;
}

/* ---------- the answers ---------------------------------------------------- */

static unsigned hash_key(const char *tag, const char *file)
{
	unsigned h = 2166136261u;

	for (; *tag; tag++)   h = (h ^ (unsigned char)*tag) * 16777619u;
	h = (h ^ '\t') * 16777619u;
	for (; *file; file++) h = (h ^ (unsigned char)*file) * 16777619u;
	return h;
}

static bool key_is(const char *key, const char *tag, const char *file)
{
	size_t n = strlen(tag);

	return !strncmp(key, tag, n) && key[n] == '\t' && !strcmp(key + n + 1, file);
}

/* The slot for a key, or the empty one it would go in. Under the lock. */
static slot *tab_at(const char *tag, const char *file)
{
	unsigned i;

	if (!g_cap) return NULL;
	for (i = hash_key(tag, file) & (unsigned)(g_cap - 1); g_tab[i].key;
	     i = (i + 1) & (unsigned)(g_cap - 1))
		if (key_is(g_tab[i].key, tag, file)) break;
	return &g_tab[i];
}

static bool tab_grow(void)
{
	int cap = g_cap ? g_cap * 2 : 1024, i;
	slot *old = g_tab, *t = calloc((size_t)cap, sizeof *t);
	int oldcap = g_cap;

	if (!t) return false;
	g_tab = t;
	g_cap = cap;
	for (i = 0; i < oldcap; i++) {
		char *tab;

		if (!old[i].key) continue;
		tab = strchr(old[i].key, '\t');
		*tab = '\0';
		t = tab_at(old[i].key, tab + 1);
		*tab = '\t';
		*t = old[i];
	}
	free(old);
	return true;
}

static void publish(const char *tag, const char *file, int count)
{
	slot *s;

	pthread_mutex_lock(&g_lock);
	if ((g_used + 1) * 2 <= g_cap || tab_grow()) {
		s = tab_at(tag, file);
		if (!s->key) {
			size_t n = strlen(tag) + strlen(file) + 2;

			if ((s->key = malloc(n))) {
				snprintf(s->key, n, "%s\t%s", tag, file);
				s->count = -1;
				g_used++;
			}
		}
		if (s->key && s->count != count) {
			s->count = count;
			g_changed = true;
		}
	}
	pthread_mutex_unlock(&g_lock);
}

int racat_count(const char *tag, const char *file)
{
	int n = -1;
	slot *s;

	if (!tag || !file) return -1;
	pthread_mutex_lock(&g_lock);
	s = tab_at(tag, file);
	if (s && s->key) n = s->count;
	pthread_mutex_unlock(&g_lock);
	return n;
}

bool racat_changed(void)
{
	bool c;

	pthread_mutex_lock(&g_lock);
	c = g_changed;
	g_changed = false;
	pthread_mutex_unlock(&g_lock);
	return c;
}

/* ---------- the site's lists ----------------------------------------------- */

static int by_md5(const void *a, const void *b)
{
	return strcmp(((const known *)a)->md5, ((const known *)b)->md5);
}

static void list_path(const char *dir, int id, char *out, size_t n)
{
	snprintf(out, n, "%s/console-%d.list", dir, id);
}

static void list_free(list *l)
{
	free(l->v);
	memset(l, 0, sizeof *l);
}

static void list_load(const char *dir, int id, list *l)
{
	char path[1024], line[128];
	int cap = 0;
	FILE *f;

	list_free(l);
	list_path(dir, id, path, sizeof path);
	if (!(f = fopen(path, "r"))) return;
	while (fgets(line, sizeof line, f)) {
		known k;

		if (sscanf(line, "%32[0-9a-f]\t%d", k.md5, &k.count) != 2 ||
		    strlen(k.md5) != 32 || k.count <= 0)
			continue;
		if (l->n == cap) {
			known *v = realloc(l->v, (size_t)(cap = cap ? cap * 2 : 4096) * sizeof *v);

			if (!v) break;
			l->v = v;
		}
		l->v[l->n++] = k;
	}
	fclose(f);
	l->have = true;
	if (l->n) qsort(l->v, (size_t)l->n, sizeof *l->v, by_md5);
}

static bool list_stale(const char *dir, int id)
{
	char path[1024];
	struct stat st;

	list_path(dir, id, path, sizeof path);
	return stat(path, &st) != 0 || time(NULL) - st.st_mtime > LIST_AGE;
}

/* One console's games, asked for and kept as "<hash>\t<achievements>". Games
 * with none are left out: not being listed already says so. */
static bool list_fetch(const char *dir, int id)
{
	char path[1024], num[16], *body = malloc(BODY_MAX);
	net_field f[2] = { { "r", "systemgames" }, { "s", num } };
	jsv root, arr, it = {0}, e, v;
	bool ok = false;
	FILE *out;
	long got;

	if (!body) return false;
	snprintf(num, sizeof num, "%d", id);
	got = net_post_buf(f, 2, body, BODY_MAX, 60, NULL);
	/* A full buffer is an answer cut short */
	if (got <= 0 || got >= (long)BODY_MAX - 1) goto done;
	root = js_root(body, (size_t)got);
	if (!js_member(root, "Success", &v) || !js_is_true(v) ||
	    !js_member(root, "Response", &arr))
		goto done;

	list_path(dir, id, path, sizeof path);
	if (!(out = atomic_open(path, 0644))) goto done;
	while (js_next(arr, &it, &e)) {
		jsv hashes, hit = {0}, h;
		long count;

		if (!js_member(e, "NumAchievements", &v) || (count = js_int(v)) <= 0 ||
		    !js_member(e, "SupportedHashes", &hashes))
			continue;
		while (js_next(hashes, &hit, &h)) {
			char md5[40];

			if (js_str(h, md5, sizeof md5) && strlen(md5) == 32)
				fprintf(out, "%s\t%ld\n", md5, count);
		}
	}
	ok = atomic_commit(out, path);
done:
	free(body);
	return ok;
}

/* ---------- this card's hashes --------------------------------------------- */

static void hashes_path(const char *dir, const char *tag, char *out, size_t n)
{
	snprintf(out, n, "%s/%s.hashes", dir, tag);
}

static int by_file(const void *a, const void *b)
{
	const game *x = a, *y = b;

	return x->con != y->con ? x->con - y->con : strcmp(x->file, y->file);
}

/* The hashes kept from before, for the files that haven't changed. g[0..n) is
 * one system's games, sorted by file. */
static void hashes_load(const char *dir, game *g, int n)
{
	char path[1024], *line = NULL;
	size_t cap = 0;
	FILE *f;

	hashes_path(dir, CONSOLES[g->con].tag, path, sizeof path);
	if (!(f = fopen(path, "r"))) return;
	while (getline(&line, &cap, f) > 0) {
		char md5[33];
		long size, mtime;
		int at = 0;
		game want, *hit;

		line[strcspn(line, "\r\n")] = '\0';
		if (sscanf(line, "%32[0-9a-f]\t%ld\t%ld%n", md5, &size, &mtime, &at) != 3 ||
		    !at || line[at] != '\t' || strlen(md5) != 32)
			continue;
		want.con = g->con;
		want.file = line + at + 1;
		hit = bsearch(&want, g, (size_t)n, sizeof *g, by_file);
		if (hit && hit->size == size && hit->mtime == mtime)
			memcpy(hit->md5, md5, sizeof md5);
	}
	free(line);
	fclose(f);
}

static void hashes_save(const char *dir, const game *g, int n)
{
	char path[1024];
	FILE *f;
	int i;

	hashes_path(dir, CONSOLES[g->con].tag, path, sizeof path);
	if (!(f = atomic_open(path, 0644))) return;
	for (i = 0; i < n; i++)
		if (g[i].md5[0])
			fprintf(f, "%s\t%ld\t%ld\t%s\n", g[i].md5, g[i].size, g[i].mtime, g[i].file);
	atomic_commit(f, path);
}

/* ---------- the pass -------------------------------------------------------- */

static void job_free(job *j)
{
	int i;

	if (!j) return;
	for (i = 0; i < j->n; i++) { free(j->g[i].folder); free(j->g[i].file); }
	free(j->g);
	free(j->roms);
	free(j->dir);
	free(j);
}

/* Wait out a game. False when a newer pass is waiting. */
static bool carry_on(void)
{
	bool go;

	pthread_mutex_lock(&g_lock);
	while (g_hold && !g_next) pthread_cond_wait(&g_wake, &g_lock);
	go = !g_next;
	pthread_mutex_unlock(&g_lock);
	return go;
}

static void answer(const game *g, const list l[2])
{
	const int *id = CONSOLES[g->con].id;
	int k, count = 0;
	bool sure = true;

	if (g->failed) { publish(CONSOLES[g->con].tag, g->file, 0); return; }
	if (!g->md5[0]) return;
	for (k = 0; k < 2 && id[k]; k++) {
		known want, *hit = NULL;

		memcpy(want.md5, g->md5, sizeof want.md5);
		if (!l[k].have) sure = false;
		else if (l[k].n)
			hit = bsearch(&want, l[k].v, (size_t)l[k].n, sizeof *l[k].v, by_md5);
		if (hit) { count = hit->count; break; }
	}
	if (count || sure) publish(CONSOLES[g->con].tag, g->file, count);
}

/* One system. `look` only answers from what is on the card already, which is
 * done for every system first, so that marks don't wait for the network or
 * for another system's games to be read. */
static bool system_pass(const job *j, game *g, int n, bool look)
{
	const int *id = CONSOLES[g->con].id;
	list l[2] = { { 0 }, { 0 } };
	int i, k, fresh = 0;
	bool go = true;

	if (look) {
		for (i = 0; i < n; i++) {
			char path[2048];
			struct stat st;

			snprintf(path, sizeof path, "%s/%s/%s", j->roms, g[i].folder, g[i].file);
			if (stat(path, &st) != 0) { g[i].failed = true; continue; }
			g[i].size = (long)st.st_size;
			g[i].mtime = (long)st.st_mtime;
		}
		hashes_load(j->dir, g, n);
	}
	for (k = 0; k < 2 && id[k]; k++) {
		if (!look && list_stale(j->dir, id[k])) {
			bool online = net_online(), ok;

			if (!carry_on()) { go = false; break; }
			ok = online && list_fetch(j->dir, id[k]);
			pthread_mutex_lock(&g_lock);
			if (!ok) g_missing = true;
			if (online) g_refused = ok ? 0 : mono();
			pthread_mutex_unlock(&g_lock);
		}
		list_load(j->dir, id[k], &l[k]);
	}
	for (i = 0; go && i < n; i++) {
		if (!look && !g[i].md5[0] && !g[i].failed) {
			char path[2048];

			if (!carry_on()) { go = false; break; }
			snprintf(path, sizeof path, "%s/%s/%s", j->roms, g[i].folder, g[i].file);
			g[i].failed = !ra_hash_rom(path, CONSOLES[g->con].tag, g[i].md5);
			if (g[i].failed) g[i].md5[0] = '\0';
			else if (++fresh % SAVE_EVERY == 0) hashes_save(j->dir, g, n);
		}
		answer(&g[i], l);
	}
	if (fresh % SAVE_EVERY) hashes_save(j->dir, g, n);
	list_free(&l[0]);
	list_free(&l[1]);
	return go;
}

static void run_pass(job *j)
{
	int round, i, k;

	mkdir(j->dir, 0755);
	qsort(j->g, (size_t)j->n, sizeof *j->g, by_file);
	for (round = 0; round < 2; round++)
		for (i = 0; i < j->n; i = k) {
			for (k = i + 1; k < j->n && j->g[k].con == j->g[i].con; k++) ;
			if (!carry_on() || !system_pass(j, j->g + i, k - i, round == 0)) return;
		}
}

static void *worker(void *unused)
{
	(void)unused;
#ifdef __linux__
	/* This thread's alone, on Linux: the shelf comes first */
	setpriority(PRIO_PROCESS, 0, 10);
#endif
	pthread_mutex_lock(&g_lock);
	for (;;) {
		job *j;

		while (!g_next) {
			g_busy = false;
			pthread_cond_wait(&g_wake, &g_lock);
		}
		j = g_next;
		g_next = NULL;
		g_busy = true;
		g_missing = false;
		pthread_mutex_unlock(&g_lock);
		run_pass(j);
		job_free(j);
		pthread_mutex_lock(&g_lock);
	}
	return NULL;
}

void racat_begin(const char *roms, const char *cache_dir,
                 const racat_game *games, int n)
{
	job *j = calloc(1, sizeof *j);
	int i;

	if (!j) return;
	j->roms = strdup(roms);
	j->dir = strdup(cache_dir);
	j->g = calloc((size_t)(n > 0 ? n : 1), sizeof *j->g);
	if (!j->roms || !j->dir || !j->g) { job_free(j); return; }
	for (i = 0; i < n; i++) {
		game *g = &j->g[j->n];

		if ((g->con = con_of(games[i].tag)) < 0) continue;
		g->folder = strdup(games[i].folder);
		g->file = strdup(games[i].file);
		if (!g->folder || !g->file) { free(g->folder); free(g->file); break; }
		j->n++;
	}

	pthread_mutex_lock(&g_lock);
	job_free(g_next);
	g_next = j;
	g_busy = true;
	if (!g_started) {
		pthread_t t;

		if (pthread_create(&t, NULL, worker, NULL) == 0) {
			pthread_detach(t);
			g_started = true;
		} else {
			job_free(g_next);
			g_next = NULL;
			g_busy = false;
		}
	}
	pthread_cond_broadcast(&g_wake);
	pthread_mutex_unlock(&g_lock);
}

void racat_hold(bool hold)
{
	pthread_mutex_lock(&g_lock);
	g_hold = hold;
	pthread_cond_broadcast(&g_wake);
	pthread_mutex_unlock(&g_lock);
}

bool racat_idle(void)
{
	bool idle;

	pthread_mutex_lock(&g_lock);
	idle = !g_busy;
	pthread_mutex_unlock(&g_lock);
	return idle;
}

bool racat_wants_net(void)
{
	bool want;

	pthread_mutex_lock(&g_lock);
	want = !g_busy && g_missing &&
	       (!g_refused || mono() - g_refused >= REFUSED_WAIT);
	pthread_mutex_unlock(&g_lock);
	return want;
}
