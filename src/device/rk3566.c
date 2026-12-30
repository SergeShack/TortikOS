/* SPDX-License-Identifier: GPL-3.0-or-later */
/* The Anbernic RG353VS and RG ARC-D: an RK3566 with a Mali-G52, a 640x480
 * picture, buttons read straight from the kernel, the RK817 codec, a sysfs
 * backlight and battery, and Wi-Fi of its own. The system is plastron, our own
 * Buildroot image: mainline Linux, Panfrost, SDL2 drawing through KMS.
 *
 * This file started as the GKD Pixel 2's (pixel2.c), which says why each part
 * is as it is and what was measured there.
 *
 * TortOS draws exactly as it does on the Brick, at 1024x768 landscape, into an
 * offscreen texture; plat_present scales that to 640x480, and turns it where
 * the panel is mounted turned: the RG ARC-D's is 480x640, the RG353VS's is
 * landscape as it is. Told by the panel's own mode.
 *
 * The display is shared with Diatom by passing DRM master:
 * device_display_release before a game presents, device_display_take when the
 * launcher has the screen back.
 *
 * With a screen on the HDMI port the picture is there and the panel is dark:
 * SDL goes on drawing to the panel, which paces the launcher as ever, and
 * hdmi_show draws the same texture on the other screen. */
#include "audioout.h"
#include "db.h"
#include "device.h"
#include "device/hdmi_out.h"
#include "name.h"
#include "platform.h"

#include <SDL_syswm.h>
#include <GLES2/gl2.h>

#include <dirent.h>
#include <fcntl.h>
#include <linux/input.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <sys/ioctl.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

const char *P_ROOT = "/mnt/SDCARD/TortOS";
const char *P_CARD = "/mnt/SDCARD";
const char *P_ROMS = "/mnt/SDCARD/Roms";
const char *P_USERDATA = "/mnt/SDCARD/.userdata/rk3566";
const char *P_SHARED = "/mnt/SDCARD/.userdata/shared";
const char *P_WEB = "/mnt/SDCARD/TortOS/res/web";
const char *P_FONT = "/mnt/SDCARD/TortOS/menu.ttf";

/* ---- the screen ------------------------------------------------------------ */

static SDL_Window   *win;
static SDL_Renderer *ren;
static SDL_Texture  *screen_tex;       /* TORTOS_SCREEN_W x H, what TortOS draws on */
static int           panel_w, panel_h; /* the panel as it is */
static int           drm_fd = -1;      /* SDL's, for passing the display to Diatom */

SDL_Renderer *plat_renderer(void) { return ren; }

/* DRM master, by its two ioctls from the kernel's drm.h rather than libdrm,
 * the same way the codec's controls are reached below: two numbers do not
 * need a library. */
#define PX_DRM_IOCTL_SET_MASTER  _IO('d', 0x1e)
#define PX_DRM_IOCTL_DROP_MASTER _IO('d', 0x1f)

/* The boot animation is plastron's splash, which holds the display while it
 * plays. TortOS starts alongside it and never waits for it: SDL builds
 * everything without the display (SDL_KMSDRM_REQUIRE_DRM_MASTER off), and the
 * first present tells the splash to stop and takes over from it. */
static void signal_splash(int sig)
{
	DIR *proc = opendir("/proc");
	struct dirent *e;

	while (proc && (e = readdir(proc))) {
		char path[64], comm[32] = { 0 };
		int fd;

		if (e->d_name[0] < '1' || e->d_name[0] > '9') continue;
		snprintf(path, sizeof path, "/proc/%s/comm", e->d_name);
		if ((fd = open(path, O_RDONLY | O_CLOEXEC)) < 0) continue;
		if (read(fd, comm, sizeof comm - 1) > 0 && !strcmp(comm, "splash\n"))
			kill(atoi(e->d_name), sig);
		close(fd);
	}
	if (proc) closedir(proc);
}

/* The splash stops on the frame it is showing and lets go of the display;
 * master being free again is the answer, so this tries until it is. A frame
 * and a flip at most, and bounded, so a stuck splash costs a log line and not
 * the launcher. */
static void take_from_splash(void)
{
	Uint32 t0 = SDL_GetTicks();

	signal_splash(SIGUSR1);
	while (drm_fd >= 0 && ioctl(drm_fd, PX_DRM_IOCTL_SET_MASTER, 0) != 0 &&
	       SDL_GetTicks() - t0 < 300)
		SDL_Delay(1);
	fprintf(stderr, "video: took the display from the splash in %u ms\n",
	        (unsigned)(SDL_GetTicks() - t0));
	/* On the kernel's clock, beside the splash's "panel lit", so the boot
	 * from power to shelf reads off one log. */
	{
		struct timespec now;
		char line[64];
		int fd = open("/dev/kmsg", O_WRONLY | O_CLOEXEC);

		clock_gettime(CLOCK_BOOTTIME, &now);
		snprintf(line, sizeof line, "tortos: first frame at %.3f s\n",
		         now.tv_sec + now.tv_nsec / 1e9);
		if (fd >= 0) {
			if (write(fd, line, strlen(line)) < 0) { /* not fatal */ }
			close(fd);
		}
	}
}

/* Taking the display back from a game (device_display_take): true once this
 * process has it. */
static bool want_master;

static bool get_master(void)
{
	if (want_master && ioctl(drm_fd, PX_DRM_IOCTL_SET_MASTER, 0) == 0) want_master = false;
	return !want_master;
}

/* The panel as this process had it lit, for lighting it again: a game's process
 * that dies with its picture up takes the picture along, and the kernel turns
 * the panel's output off. SDL sets the mode with its first frame only, and a
 * flip is refused on an output that is off (EBUSY). Nothing here turns that
 * output off on purpose: the dark is the backlight's (plat_backlight). */
static drmModeCrtc *panel_lit;
static uint32_t     panel_conn;
static bool         panel_check;    /* just taken back, our picture not up yet */
static bool         panel_said;

static void panel_remember(void)
{
	drmModeRes *res;
	int i;

	if (panel_lit || drm_fd < 0 || !(res = drmModeGetResources(drm_fd))) return;
	for (i = 0; i < res->count_connectors; i++) {
		drmModeConnector *c = drmModeGetConnectorCurrent(drm_fd, res->connectors[i]);
		drmModeEncoder *e = c && c->connector_type != DRM_MODE_CONNECTOR_HDMIA &&
		                    c->encoder_id ? drmModeGetEncoder(drm_fd, c->encoder_id) : NULL;
		drmModeCrtc *lit = e && e->crtc_id ? drmModeGetCrtc(drm_fd, e->crtc_id) : NULL;

		if (!panel_lit && lit && lit->mode_valid && lit->buffer_id) {
			panel_lit = lit;
			panel_conn = c->connector_id;
			lit = NULL;
		}
		drmModeFreeCrtc(lit);
		drmModeFreeEncoder(e);
		drmModeFreeConnector(c);
	}
	drmModeFreeResources(res);
}

/* The framebuffer on the panel's output, 0 when that is off */
static uint32_t panel_fb(void)
{
	drmModeCrtc *now = drmModeGetCrtc(drm_fd, panel_lit->crtc_id);
	uint32_t fb = now ? now->buffer_id : 0;

	drmModeFreeCrtc(now);
	return fb;
}

/* Does the panel still have the mode it was lit with, and either no output or
 * the one it was on? */
static bool panel_same(void)
{
	drmModeConnector *c = drmModeGetConnectorCurrent(drm_fd, panel_conn);
	drmModeEncoder *e = c && c->encoder_id ? drmModeGetEncoder(drm_fd, c->encoder_id) : NULL;
	const drmModeModeInfo *was = &panel_lit->mode;
	bool same = false;
	int i;

	if (c && c->connection == DRM_MODE_CONNECTED &&
	    (!e || !e->crtc_id || e->crtc_id == panel_lit->crtc_id))
		for (i = 0; i < c->count_modes && !same; i++) {
			const drmModeModeInfo *m = &c->modes[i];

			same = m->hdisplay == was->hdisplay && m->vdisplay == was->vdisplay &&
			       m->htotal == was->htotal && m->vtotal == was->vtotal &&
			       m->clock == was->clock;
		}
	drmModeFreeEncoder(e);
	drmModeFreeConnector(c);
	return same;
}

/* Lights the panel again if it is off, and says whether it did */
static bool panel_relight(void)
{
	bool ok;

	if (panel_fb()) return false;
	ok = panel_same() &&
	     drmModeSetCrtc(drm_fd, panel_lit->crtc_id, panel_lit->buffer_id, 0, 0,
	                    &panel_conn, 1, &panel_lit->mode) == 0;
	if (ok || !panel_said)
		fprintf(stderr, "video: the panel was off, %s\n",
		        ok ? "lit again" : "and would not light again");
	panel_said = true;
	return ok;
}

/* ---- the HDMI screen ---- */

static struct hdmi_out hdmi;
static struct gbm_device *hdmi_gbm;    /* SDL's */
static EGLContext hdmi_ctx = EGL_NO_CONTEXT;
static GLuint hdmi_tex;                /* screen_tex, as GL knows it */
static bool   hdmi_failed;             /* this screen would not open: not again */
static bool   hdmi_ask;                /* the display was just taken: look now */
static bool   have_display;            /* DRM master, and the first frame is up */
static bool   light_wanted = true;     /* what plat_backlight last asked */

#define BACKLIGHT_POWER "/sys/class/backlight/backlight/bl_power"
static void write_file(const char *path, const char *text);

static void panel_light(void)
{
	write_file(BACKLIGHT_POWER, light_wanted && !hdmi.up ? "0\n" : "4\n");
}

static GLuint hdmi_shader(GLenum type, const char *src)
{
	GLuint s = glCreateShader(type);

	glShaderSource(s, 1, &src, NULL);
	glCompileShader(s);
	return s;
}

/* A GL context of our own, sharing SDL's textures: SDL remembers the state it
 * left its context in, so nothing else is drawn there. The state here is set
 * once and stays: one quad, one texture. SDL keeps an ARGB8888 target's bytes
 * as blue, green, red, alpha, its first row the top one. */
static bool hdmi_context(EGLDisplay dpy, EGLConfig config, EGLContext sdl)
{
	static const char *vs =
		"attribute vec2 pos;\n"
		"varying vec2 uv;\n"
		"void main() { uv = vec2(pos.x + 1.0, 1.0 - pos.y) * 0.5;"
		" gl_Position = vec4(pos, 0.0, 1.0); }\n";
	static const char *fs =
		"precision mediump float;\n"
		"uniform sampler2D tex;\n"
		"varying vec2 uv;\n"
		"void main() { gl_FragColor = vec4(texture2D(tex, uv).bgr, 1.0); }\n";
	static const GLfloat quad[8] = { -1, -1, 1, -1, -1, 1, 1, 1 };
	static const EGLint attribs[] = { EGL_CONTEXT_CLIENT_VERSION, 2, EGL_NONE };
	GLuint prog;
	GLint ok = 0, bound = 0;

	if (hdmi_ctx != EGL_NO_CONTEXT) return true;
	if (SDL_GL_BindTexture(screen_tex, NULL, NULL) != 0) return false;
	glGetIntegerv(GL_TEXTURE_BINDING_2D, &bound);
	SDL_GL_UnbindTexture(screen_tex);
	hdmi_tex = (GLuint)bound;

	hdmi_ctx = eglCreateContext(dpy, config, sdl, attribs);
	if (hdmi_ctx == EGL_NO_CONTEXT) return false;
	eglMakeCurrent(dpy, hdmi.egl, hdmi.egl, hdmi_ctx);
	prog = glCreateProgram();
	glAttachShader(prog, hdmi_shader(GL_VERTEX_SHADER, vs));
	glAttachShader(prog, hdmi_shader(GL_FRAGMENT_SHADER, fs));
	glBindAttribLocation(prog, 0, "pos");
	glLinkProgram(prog);
	glGetProgramiv(prog, GL_LINK_STATUS, &ok);
	glUseProgram(prog);
	glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 0, quad);
	glEnableVertexAttribArray(0);
	glClearColor(0, 0, 0, 1);
	return ok != 0;
}

/* The launcher's picture on the HDMI screen, scaled from its own 1024x768.
 * SDL has presented it on the panel by now, so its drawing is flushed. */
static void hdmi_show(void)
{
	EGLDisplay dpy  = eglGetCurrentDisplay();
	EGLContext sdl  = eglGetCurrentContext();
	EGLSurface draw = eglGetCurrentSurface(EGL_DRAW), read = eglGetCurrentSurface(EGL_READ);
	static bool said;

	if (!hdmi.up || !have_display) return;
	eglMakeCurrent(dpy, hdmi.egl, hdmi.egl, hdmi_ctx);
	glViewport(hdmi.x, hdmi.y, hdmi.w, hdmi.h);
	glClear(GL_COLOR_BUFFER_BIT);
	glBindTexture(GL_TEXTURE_2D, hdmi_tex);
	glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
	eglSwapBuffers(dpy, hdmi.egl);
	if (!hdmi_out_show(&hdmi) && !said) {
		said = true;
		fprintf(stderr, "video: HDMI: %s\n", strerror(errno));
	}
	eglMakeCurrent(dpy, draw, read, sdl);
}

/* The picture follows the plug. True when it moved, and has to be shown again.
 * Diatom's port does the same while a game has the display. */
static bool hdmi_follow(void)
{
	bool ask = hdmi_ask, was = hdmi.up, plugged;
	EGLDisplay dpy = eglGetCurrentDisplay();
	EGLContext sdl = eglGetCurrentContext();
	EGLSurface draw = eglGetCurrentSurface(EGL_DRAW), read = eglGetCurrentSurface(EGL_READ);
	const char *why = "no GL context";
	EGLConfig config;

	if (!have_display || !hdmi_gbm) return false;
	hdmi_ask = false;
	plugged = hdmi_plugged(ask);
	if (hdmi.up && (!plugged || (ask && !hdmi_out_same(&hdmi)))) {
		/* Whoever lit it: with no picture coming, it goes off */
		hdmi.lit = true;
		hdmi_out_close(&hdmi);
		if (!plugged) fprintf(stderr, "video: HDMI unplugged; the panel again\n");
	}
	if (!plugged) {
		hdmi_failed = false;
	} else if (!hdmi.up && !hdmi_failed) {
		EGLint id = 0, n = 0;

		eglQueryContext(dpy, sdl, EGL_CONFIG_ID, &id);
		{
			const EGLint by_id[] = { EGL_CONFIG_ID, id, EGL_NONE };

			eglChooseConfig(dpy, by_id, &config, 1, &n);
		}
		if (n == 1 && hdmi_out_open(&hdmi, drm_fd, hdmi_gbm, dpy, config,
		                            TORTOS_SCREEN_W, TORTOS_SCREEN_H, &why) &&
		    !hdmi_context(dpy, config, sdl)) {
			eglMakeCurrent(dpy, draw, read, sdl);
			hdmi_out_close(&hdmi);
			why = "no GL context";
		}
		eglMakeCurrent(dpy, draw, read, sdl);
		if (hdmi.up)
			fprintf(stderr, "video: HDMI %dx%d at %u Hz, picture %dx%d\n",
			        hdmi.mode.hdisplay, hdmi.mode.vdisplay, hdmi.mode.vrefresh,
			        hdmi.w, hdmi.h);
		else {
			fprintf(stderr, "video: HDMI plugged in, not used: %s\n", why);
			hdmi_failed = true;
		}
	}
	if (ask || was != hdmi.up) panel_light();
	return ask || was != hdmi.up;
}

/* Black around the picture, then the picture: 1024x768 down to 640x480, and on
 * a portrait panel, the RG ARC-D's, a quarter turn clockwise: the other way
 * from the Pixel 2's, though the two report the same rotation. */
static void show_screen(void)
{
	SDL_Rect dest = { (panel_w - 640) / 2, (panel_h - 480) / 2, 640, 480 };

	SDL_SetRenderTarget(ren, NULL);
	SDL_SetRenderDrawColor(ren, 0, 0, 0, 255);
	SDL_RenderClear(ren);
	SDL_RenderCopyEx(ren, screen_tex, NULL, &dest, panel_h > panel_w ? 90 : 0, NULL,
	                 SDL_FLIP_NONE);
	SDL_RenderPresent(ren);
	hdmi_show();
	SDL_SetRenderTarget(ren, screen_tex);
}

/* A frame with an eye on the panel, until one is up: from then on it is this
 * process's picture there, and no other's end can turn it off. The panel may
 * also go off right as the frame is drawn, which is then lost, and drawn again. */
static void show_after_game(void)
{
	bool lit = panel_relight();
	uint32_t was = panel_fb(), now;

	show_screen();
	if (!lit && panel_relight()) {
		lit = true;
		show_screen();
	}
	now = panel_fb();
	if (lit || (now && now != was)) panel_check = false;
}

/* The draw color is put back, because TortOS sets it and expects it to stay.
 *
 * The first present after taking the display from the splash shows TWICE.
 * SDL's first frame on a display it did not own when it started never reaches
 * the panel: filmed on 2026-10-01, the logo went to black for exactly one
 * second, which is the shelf loop's heartbeat redraw - TortOS draws only when
 * something changes, so a lost first frame stayed lost until then. The frame
 * is still in screen_tex, so the second showing costs one copy, and when it
 * returns TortOS's picture is on glass.
 *
 * Then the splash is ended. Its logo is off the screen by then, so nothing
 * shows; and gone, it leaves SDL nothing to restore when TortOS exits, which
 * had put the logo back up at power-off. */
void plat_present(void)
{
	static bool shown;
	Uint8 r, g, b, a;

	SDL_GetRenderDrawColor(ren, &r, &g, &b, &a);
	if (!shown) {
		take_from_splash();
		have_display = hdmi_ask = true;
		hdmi_follow();
		show_screen();
		show_screen();
		signal_splash(SIGTERM);
		shown = true;
	} else {
		if (want_master) get_master();
		if (hdmi_ask) hdmi_follow();
		if (panel_check && !want_master) show_after_game();
		else show_screen();
	}
	SDL_SetRenderDrawColor(ren, r, g, b, a);
}

void plat_draw_to_screen(void) { SDL_SetRenderTarget(ren, screen_tex); }

/* Which of SDL's displays is the panel. SDL has one for each connector with
 * something on it, in the kernel's order, and HDMI comes before the panel. */
static int panel_display(void)
{
	int fd, i, n = 0, at = -1, card;
	char path[32];

	if (SDL_GetNumVideoDisplays() < 2) return 0;
	for (card = 0; card < 4 && at < 0; card++) {
		drmModeRes *res;

		snprintf(path, sizeof path, "/dev/dri/card%d", card);
		if ((fd = open(path, O_RDWR | O_CLOEXEC)) < 0) continue;
		res = drmModeGetResources(fd);
		for (i = n = 0; res && i < res->count_connectors && at < 0; i++) {
			drmModeConnector *c = drmModeGetConnectorCurrent(fd, res->connectors[i]);

			if (c && c->connection == DRM_MODE_CONNECTED && c->count_modes) {
				if (c->connector_type == DRM_MODE_CONNECTOR_DSI) at = n;
				n++;
			}
			drmModeFreeConnector(c);
		}
		drmModeFreeResources(res);
		close(fd);
	}
	return at < 0 || at >= SDL_GetNumVideoDisplays() ? 0 : at;
}

bool plat_video_init(void)
{
	SDL_DisplayMode mode;
	int display;
	SDL_SysWMinfo info;
	SDL_RendererInfo ri;

	/* Linear, so the scale from 1024x768 to 640x480 is smooth rather than
	 * dropping every third line. */
	SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, "1");
	SDL_SetHint(SDL_HINT_RENDER_DRIVER, "opengles2");
	/* The boot animation holds the display until the first present; see
	 * take_from_splash. */
	SDL_SetHint(SDL_HINT_KMSDRM_REQUIRE_DRM_MASTER, "0");
	if (SDL_InitSubSystem(SDL_INIT_VIDEO) != 0) {
		fprintf(stderr, "video init: %s\n", SDL_GetError());
		return false;
	}
	display = panel_display();
	if (SDL_GetDesktopDisplayMode(display, &mode) != 0) {
		fprintf(stderr, "display mode: %s\n", SDL_GetError());
		return false;
	}
	panel_w = mode.w;
	panel_h = mode.h;
	win = SDL_CreateWindow(OS_NAME, SDL_WINDOWPOS_CENTERED_DISPLAY(display),
	                       SDL_WINDOWPOS_CENTERED_DISPLAY(display), panel_w, panel_h,
	                       SDL_WINDOW_OPENGL | SDL_WINDOW_FULLSCREEN | SDL_WINDOW_SHOWN);
	if (!win) {
		fprintf(stderr, "window: %s\n", SDL_GetError());
		return false;
	}
	/* KMS draws a pointer unless told not to. */
	SDL_ShowCursor(SDL_DISABLE);
	ren = SDL_CreateRenderer(win, -1, SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC);
	if (!ren) {
		fprintf(stderr, "renderer: %s\n", SDL_GetError());
		return false;
	}
	screen_tex = SDL_CreateTexture(ren, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_TARGET,
	                               TORTOS_SCREEN_W, TORTOS_SCREEN_H);
	if (!screen_tex) {
		fprintf(stderr, "screen texture: %s\n", SDL_GetError());
		return false;
	}
	SDL_SetRenderTarget(ren, screen_tex);
	SDL_SetRenderDrawBlendMode(ren, SDL_BLENDMODE_BLEND);

	SDL_VERSION(&info.version);
	if (SDL_GetWindowWMInfo(win, &info) && info.subsystem == SDL_SYSWM_KMSDRM) {
		drm_fd = info.info.kmsdrm.drm_fd;
		hdmi_gbm = info.info.kmsdrm.gbm_dev;
	} else
		fprintf(stderr, "video: no DRM handle; games cannot take the display\n");

	if (SDL_GetRendererInfo(ren, &ri) == 0)
		fprintf(stderr, "renderer: %s, driver: %s, vsync %s, panel %dx%d\n",
		        ri.name, SDL_GetCurrentVideoDriver(),
		        (ri.flags & SDL_RENDERER_PRESENTVSYNC) ? "granted" : "DECLINED (requested)",
		        panel_w, panel_h);
	return true;
}

void plat_video_quit(void)
{
	/* HDMI off, unless a game has it, and the panel lit for whoever is next:
	 * not when plat_backlight has turned it off, at power-off */
	if (hdmi.up) {
		hdmi.lit = have_display;
		hdmi_out_close(&hdmi);
		panel_light();
	}
	if (hdmi_ctx != EGL_NO_CONTEXT) eglDestroyContext(eglGetCurrentDisplay(), hdmi_ctx);
	hdmi_ctx = EGL_NO_CONTEXT;
	hdmi_gbm = NULL;
	have_display = false;
	drmModeFreeCrtc(panel_lit);
	panel_lit = NULL;
	panel_check = false;
	if (screen_tex) { SDL_DestroyTexture(screen_tex); screen_tex = NULL; }
	if (ren) { SDL_DestroyRenderer(ren); ren = NULL; }
	if (win) { SDL_DestroyWindow(win); win = NULL; }
	drm_fd = -1;
	SDL_QuitSubSystem(SDL_INIT_VIDEO);
}

/* Diatom is about to present: it cannot while this process holds master. */
void device_display_release(void)
{
	if (have_display) panel_remember();
	want_master = panel_check = false;
	have_display = false;
	if (drm_fd >= 0) ioctl(drm_fd, PX_DRM_IOCTL_DROP_MASTER, 0);
}

/* Diatom has given the display back (it drops master before PAUSED and EXIT).
 * The next plat_present flips onto the CRTC Diatom left lit. */
void device_display_take(void)
{
	Uint32 t0 = SDL_GetTicks();

	/* A Diatom that a game took down may still hold it: the kernel lets go
	 * only once the process is gone, after it has said EXIT. */
	want_master = drm_fd >= 0;
	while (!get_master() && SDL_GetTicks() - t0 < 1000) SDL_Delay(2);
	if (want_master)
		fprintf(stderr, "video: could not take the display back, still trying\n");
	/* The next frame's mode-set puts it over the game's, and looks first at
	 * what was plugged in or out meanwhile */
	have_display = hdmi_ask = true;
	hdmi.lit = false;
	panel_check = panel_lit != NULL;
	panel_said = false;
}

/* ---- input ----------------------------------------------------------------- */

#define BITS_PER_LONG   (8 * (int)sizeof(long))
#define NLONGS(max)     (((max) + BITS_PER_LONG) / BITS_PER_LONG)
#define BIT_IS_SET(a,b) (((a)[(b) / BITS_PER_LONG] >> ((b) % BITS_PER_LONG)) & 1UL)

static int fd_pad = -1;     /* "gpio-keys-control": the face, d-pad, shoulders */
static int fd_home = -1;    /* "adc-keys-home": Function */
static int fd_stick = -1;   /* "adc-joystick": the sticks */
static int fd_keys = -1;    /* "gpio-keys-vol": volume */
static int fd_power = -1;   /* "rk805 pwrkey" */
static int jack_fd = -1;    /* "rk817_int Headphones": the jack switch, for the settings */
static int dbg_input;

static void input_scan(void);

/* Kernel code -> TortOS button, by what is printed on the key. The A cap sends
 * EAST and B SOUTH, on both devices: pressed and read on an RG ARC-D
 * 2026-12-15, whose device tree has the two the other way round. L2, R2, C and
 * Z have no use here. Function is MENU, handled apart below; the device tree
 * calls it BTN_BACK. */
static struct { int code; in_button b; } keymap[] = {
	{ BTN_EAST, IN_ACCEPT },      { BTN_SOUTH, IN_BACK },
	{ BTN_DPAD_UP, IN_UP },       { BTN_DPAD_DOWN, IN_DOWN },
	{ BTN_DPAD_LEFT, IN_LEFT },   { BTN_DPAD_RIGHT, IN_RIGHT },
	{ BTN_NORTH, IN_X },          { BTN_WEST, IN_Y },
	{ BTN_TL, IN_L1 },            { BTN_TR, IN_R1 },
	{ BTN_SELECT, IN_SELECT },    { BTN_START, IN_START },
};
#define CODE_FUNCTION BTN_BACK

/* The left stick as a d-pad, as in games: what its readings mean is stick.h's,
 * which Diatom's port/rk3566.c has a copy of. */
static stick_cal stick;      /* as it comes until plat_sticks_use says otherwise */
static int stick_raw[2];     /* ABS_X, ABS_Y */
static int stick_at[2];      /* the d-pad it is: -1, 0, 1 */

static const int stick_codes[2][2] = { { ABS_X, ABS_Y }, { ABS_RX, ABS_RY } };

bool plat_sticks(stick_cal as_it_comes[2])
{
	struct input_absinfo info;
	int s, i;

	if (fd_stick < 0 && fd_pad < 0) input_scan();
	if (fd_stick < 0) return false;
	for (s = 0; s < 2; s++) {
		as_it_comes[s].center = STICK_CENTER_DEF;
		as_it_comes[s].edge = STICK_EDGE_DEF;
		for (i = 0; i < 2; i++) {
			if (ioctl(fd_stick, EVIOCGABS(stick_codes[s][i]), &info) < 0 ||
			    info.minimum == info.maximum) return false;
			as_it_comes[s].a[i] = stick_axis_range(info.minimum, info.maximum);
		}
	}
	return true;
}

bool plat_sticks_raw(int raw[2][2])
{
	struct input_absinfo info;
	int s, i;

	for (s = 0; s < 2; s++)
		for (i = 0; i < 2; i++) {
			if (fd_stick < 0 ||
			    ioctl(fd_stick, EVIOCGABS(stick_codes[s][i]), &info) < 0) return false;
			raw[s][i] = info.value;
		}
	return true;
}

void plat_sticks_use(const stick_cal cal[2]) { stick = cal[0]; }

/* Where the left stick is, asked rather than told, for after events went unread */
static void stick_sync(void)
{
	struct input_absinfo info;
	int i;

	for (i = 0; i < 2 && fd_stick >= 0; i++)
		if (ioctl(fd_stick, EVIOCGABS(stick_codes[0][i]), &info) == 0)
			stick_raw[i] = info.value;
}

static void stick_event(in_state *st, int i, int value)
{
	static const in_button neg[2] = { IN_LEFT, IN_UP }, pos[2] = { IN_RIGHT, IN_DOWN };
	float v[2];

	stick_raw[i] = value;
	stick_apply(&stick, stick_raw[0], stick_raw[1], v);
	for (i = 0; i < 2; i++) {
		int way = stick_way(v[i], stick_at[i]);

		if (way == stick_at[i]) continue;
		if (stick_at[i]) plat_set_btn(st, stick_at[i] < 0 ? neg[i] : pos[i], false);
		if (way)         plat_set_btn(st, way < 0 ? neg[i] : pos[i], true);
		stick_at[i] = way;
	}
}

/* Every input device this file wants, found by what each reports, not by
 * number, in one pass that closes only what it passes over (pixel2.c says what
 * closing one costs). */
static bool has_touch;     /* the RG ARC-D's */

bool plat_has_touch(void) { return has_touch; }
bool plat_has_tv(void) { return true; }
bool plat_tv_on(void) { return hdmi.up; }

static void input_scan(void)
{
	unsigned long keys[NLONGS(KEY_MAX)], sw[NLONGS(SW_MAX)], abs_[NLONGS(ABS_MAX)];
	char path[32];
	int i, fd;

	for (i = 0; i < 32; i++) {
		bool kept = true;

		snprintf(path, sizeof path, "/dev/input/event%d", i);
		if ((fd = open(path, O_RDONLY | O_NONBLOCK | O_CLOEXEC)) < 0) continue;
		memset(keys, 0, sizeof keys);
		memset(sw, 0, sizeof sw);
		memset(abs_, 0, sizeof abs_);
		ioctl(fd, EVIOCGBIT(EV_KEY, sizeof keys), keys);
		ioctl(fd, EVIOCGBIT(EV_SW, sizeof sw), sw);
		ioctl(fd, EVIOCGBIT(EV_ABS, sizeof abs_), abs_);
		if (fd_pad < 0 && BIT_IS_SET(keys, BTN_SOUTH))        fd_pad = fd;
		else if (fd_home < 0  && BIT_IS_SET(keys, BTN_BACK))            fd_home = fd;
		else if (fd_stick < 0 && BIT_IS_SET(abs_, ABS_X) &&
		         !BIT_IS_SET(keys, BTN_TOUCH)) {
			stick_cal c[2];

			fd_stick = fd;
			if (plat_sticks(c)) plat_sticks_use(c);
			stick_sync();
		}
		else if (BIT_IS_SET(keys, BTN_TOUCH)) { has_touch = true; kept = false; }
		else if (fd_keys < 0  && BIT_IS_SET(keys, KEY_VOLUMEUP))        fd_keys = fd;
		else if (fd_power < 0 && BIT_IS_SET(keys, KEY_POWER))           fd_power = fd;
		else if (jack_fd < 0  && BIT_IS_SET(sw, SW_HEADPHONE_INSERT))   jack_fd = fd;
		else kept = false;
		if (!kept) close(fd);
	}
}

bool plat_input_init(void)
{
	char marker[512];

	snprintf(marker, sizeof marker, "%s/.input_debug", P_ROOT);
	dbg_input = getenv("TORTOS_INPUT_DEBUG") != NULL || access(marker, F_OK) == 0;
	if (fd_pad < 0 || fd_keys < 0 || fd_power < 0) input_scan();
	if (fd_pad < 0)   fprintf(stderr, "input: no gamepad found\n");
	if (fd_home < 0)  fprintf(stderr, "input: no Function key found\n");
	if (fd_keys < 0)  fprintf(stderr, "input: no volume keys found\n");
	if (fd_power < 0) fprintf(stderr, "input: no power key found\n");
	return true;
}

static void drain(int fd)
{
	struct input_event ev;

	while (fd >= 0 && read(fd, &ev, sizeof ev) == (ssize_t)sizeof ev) { }
}

/* Gamepads that come and go: see ext_scan, below */
#define EXT_MAX 4
static struct ext_pad {
	int   fd;
	dev_t dev;
	bool  held[IN_COUNT];
	struct { int mid, half, way; } axis[2];
	int   hat[2];
	bool  generic;   /* hid-generic's: its buttons in HID order, by label */
} ext[EXT_MAX] = { { .fd = -1 }, { .fd = -1 }, { .fd = -1 }, { .fd = -1 } };

/* Throw away everything that queued up while a game owned the screen. */
void plat_input_flush(void)
{
	SDL_Event e;

	SDL_PumpEvents();
	while (SDL_PollEvent(&e)) { }
	drain(fd_pad);
	drain(fd_home);
	drain(fd_stick);
	drain(fd_keys);
	drain(fd_power);
	stick_sync();
	stick_at[0] = stick_at[1] = 0;
	for (int i = 0; i < EXT_MAX; i++)
		if (ext[i].fd >= 0) {
			drain(ext[i].fd);
			memset(ext[i].held, 0, sizeof ext[i].held);
			ext[i].axis[0].way = ext[i].axis[1].way = ext[i].hat[0] = ext[i].hat[1] = 0;
		}
}

/* No wait here, unlike the Brick: the keys are read straight from the kernel,
 * with no daemon or joystick layer coming up in bursts, so whatever the boot
 * produced is already queued and emptying the queues is enough. Measured
 * 2026-10-02: the Brick's 350 ms caught nothing here, power-button boots
 * included. */
void plat_input_settle(in_state *st)
{
	plat_input_flush();
	memset(st, 0, sizeof *st);
}

/* The descriptors stay open: they are display-independent. */
void plat_input_quit(void) { }

/* FUNCTION is MENU, and also the modifier that makes the volume keys
 * brightness: this device has no brightness keys, and MENU plus volume is
 * brightness in games too, so the same chord does the same thing on both
 * sides of a launch.
 *
 * A key that is both cannot report MENU when it goes down, because nothing yet
 * says whether a volume key will follow. So MENU is reported when FUNCTION
 * comes UP, unless a volume key came in between. That costs a tap's length
 * before a menu opens, accepted on 2026-10-01; in games MENU has always worked
 * this way. Holding both volume keys with FUNCTION is holding both brightness
 * keys, which is the Brick's pocket lock, so Muse's lock works unchanged. */
static bool fn_down;            /* FUNCTION is held */
static bool fn_chorded;         /* and a volume key was used under it */
static bool menu_release_next;  /* a MENU tap reported last poll ends this one */
static in_button vol_as[2] = { IN_NONE, IN_NONE };  /* what each volume key went down as */

static void key_event(in_state *st, const struct input_event *ev)
{
	size_t i;

	if (ev->type != EV_KEY || ev->value == 2) return;
	if (dbg_input) fprintf(stderr, "[in] code=%d val=%d\n", ev->code, ev->value);

	if (ev->code == CODE_FUNCTION) {
		if (ev->value) {
			fn_down = true;
			fn_chorded = false;
		} else {
			fn_down = false;
			if (!fn_chorded) {
				plat_set_btn(st, IN_MENU, true);
				menu_release_next = true;
			}
		}
		return;
	}
	if (ev->code == KEY_VOLUMEUP || ev->code == KEY_VOLUMEDOWN) {
		int k = ev->code == KEY_VOLUMEUP ? 0 : 1;

		if (ev->value) {
			if (fn_down) {
				vol_as[k] = k == 0 ? IN_BRIGHTUP : IN_BRIGHTDN;
				fn_chorded = true;
			} else {
				vol_as[k] = k == 0 ? IN_VOLUP : IN_VOLDN;
			}
			plat_set_btn(st, vol_as[k], true);
		} else if (vol_as[k] != IN_NONE) {
			/* Released as whatever it went down as, so letting go of
			 * FUNCTION first does not leave a brightness key stuck down. */
			plat_set_btn(st, vol_as[k], false);
			vol_as[k] = IN_NONE;
		}
		return;
	}
	if (ev->code == KEY_POWER) {
		plat_set_btn(st, IN_POWER, ev->value == 1);
		return;
	}
	for (i = 0; i < sizeof keymap / sizeof keymap[0]; i++)
		if (keymap[i].code == ev->code) {
			plat_set_btn(st, keymap[i].b, ev->value == 1);
			return;
		}
}

static void poll_fd(int fd, in_state *st)
{
	struct input_event ev;

	while (fd >= 0 && read(fd, &ev, sizeof ev) == (ssize_t)sizeof ev)
		key_event(st, &ev);
}

static void poll_stick(in_state *st)
{
	struct input_event ev;

	while (fd_stick >= 0 && read(fd_stick, &ev, sizeof ev) == (ssize_t)sizeof ev)
		if (ev.type == EV_ABS && (ev.code == ABS_X || ev.code == ABS_Y))
			stick_event(st, ev.code == ABS_X ? 0 : 1, ev.value);
}

/* ---- gamepads that come and go ---- */

/* A Bluetooth or USB gamepad, the same player as the device's own buttons, as
 * diatom's port/rk3566.c has it in games. Its buttons by position, as Linux
 * names a gamepad's, so the keymap above is its too; its d-pad a hat on most,
 * its left stick a d-pad, its Home (PS, Guide) MENU. Found when /dev/input
 * changes; when it reads as gone, whatever it held is let go. */
static struct timespec input_dir;

static dev_t fd_dev(int fd)
{
	struct stat sb;

	return fd >= 0 && fstat(fd, &sb) == 0 ? sb.st_rdev : 0;
}

static bool dev_open(dev_t d)
{
	const int own[] = { fd_pad, fd_home, fd_stick, fd_keys, fd_power, jack_fd };
	size_t i;

	for (i = 0; i < sizeof own / sizeof own[0]; i++)
		if (own[i] >= 0 && fd_dev(own[i]) == d) return true;
	for (i = 0; i < EXT_MAX; i++)
		if (ext[i].fd >= 0 && ext[i].dev == d) return true;
	return false;
}

static void ext_set(in_state *st, struct ext_pad *e, in_button b, bool down)
{
	if (b == IN_NONE || e->held[b] == down) return;
	e->held[b] = down;
	plat_set_btn(st, b, down);
}

/* Which pads say where their buttons are. hid-playstation, hid-nintendo and
 * the rest name them by position, as Linux means a gamepad's to be named.
 * hid-generic only numbers them as the pad's report does, and on the pads it
 * gets - Android ones, Xbox-lettered - that order is the
 * letters': button 1 is A at the bottom, 2 is B at the right */
static bool ext_generic(int i)
{
	char p[64], l[128];
	ssize_t n;

	snprintf(p, sizeof p, "/sys/class/input/event%d/device/device/driver", i);
	if ((n = readlink(p, l, sizeof l - 1)) <= 0) return false;
	l[n] = '\0';
	return strstr(l, "/hid-generic") != NULL;
}

/* The code a key is taken as. These menus go by the letter on the button,
 * which the hints on screen name, so an Xbox-lettered pad's A, at the bottom,
 * is A here, where the device's own A is at the right. Games go by position
 * (diatom's port), as the device's own buttons do */
static int ext_code(const struct ext_pad *e, int code)
{
	if (!e->generic) return code;
	if (code == BTN_SOUTH) return BTN_EAST;
	if (code == BTN_EAST)  return BTN_SOUTH;
	return code;
}

static void ext_scan(void)
{
	unsigned long keys[NLONGS(KEY_MAX)];
	struct input_absinfo info;
	struct stat sb;
	char path[32], name[64];
	int i, a, fd, slot;

	if (stat("/dev/input", &sb) != 0) return;
	if (sb.st_mtim.tv_sec == input_dir.tv_sec && sb.st_mtim.tv_nsec == input_dir.tv_nsec)
		return;
	input_dir = sb.st_mtim;
	for (i = 0; i < 32; i++) {
		snprintf(path, sizeof path, "/dev/input/event%d", i);
		if (stat(path, &sb) != 0 || dev_open(sb.st_rdev)) continue;
		for (slot = 0; slot < EXT_MAX && ext[slot].fd >= 0; slot++) { }
		if (slot == EXT_MAX) return;
		if ((fd = open(path, O_RDONLY | O_NONBLOCK | O_CLOEXEC)) < 0) continue;
		memset(keys, 0, sizeof keys);
		ioctl(fd, EVIOCGBIT(EV_KEY, sizeof keys), keys);
		if (!BIT_IS_SET(keys, BTN_SOUTH)) { close(fd); continue; }
		memset(&ext[slot], 0, sizeof ext[slot]);
		ext[slot].fd = fd;
		ext[slot].dev = sb.st_rdev;
		ext[slot].generic = ext_generic(i);
		for (a = 0; a < 2; a++)
			if (ioctl(fd, EVIOCGABS(a == 0 ? ABS_X : ABS_Y), &info) == 0) {
				ext[slot].axis[a].mid  = (info.minimum + info.maximum) / 2;
				ext[slot].axis[a].half = abs(info.maximum - info.minimum) / 2;
			}
		name[0] = '\0';
		ioctl(fd, EVIOCGNAME(sizeof name), name);
		fprintf(stderr, "input: gamepad \"%s\" (event%d)%s\n", name, i,
		        ext[slot].generic ? ", buttons by letter" : "");
	}
}

static void ext_poll(in_state *st, struct ext_pad *e)
{
	static const in_button neg[2] = { IN_LEFT, IN_UP }, pos[2] = { IN_RIGHT, IN_DOWN };
	struct input_event ev;
	ssize_t n;
	size_t k;
	int b;

	while ((n = read(e->fd, &ev, sizeof ev)) == (ssize_t)sizeof ev) {
		if (ev.type == EV_KEY && ev.value != 2) {
			if (ev.code == BTN_MODE) {
				/* MENU as Function's tap: down, then up the next poll */
				if (ev.value) { plat_set_btn(st, IN_MENU, true); menu_release_next = true; }
				continue;
			}
			for (k = 0; k < sizeof keymap / sizeof keymap[0]; k++)
				if (keymap[k].code == ext_code(e, ev.code))
					ext_set(st, e, keymap[k].b, ev.value == 1);
		} else if (ev.type == EV_ABS && (ev.code == ABS_HAT0X || ev.code == ABS_HAT0Y)) {
			int i = ev.code == ABS_HAT0Y;
			int way = ev.value < 0 ? -1 : ev.value > 0;

			if (way == e->hat[i]) continue;
			if (e->hat[i]) ext_set(st, e, e->hat[i] < 0 ? neg[i] : pos[i], false);
			if (way)       ext_set(st, e, way < 0 ? neg[i] : pos[i], true);
			e->hat[i] = way;
		} else if (ev.type == EV_ABS && (ev.code == ABS_X || ev.code == ABS_Y)) {
			int i = ev.code == ABS_Y, way = e->axis[i].way;
			int off = (ev.value - e->axis[i].mid) * 100;

			if (e->axis[i].half <= 0) continue;
			if (off <= -e->axis[i].half * 50)     way = -1;
			else if (off >= e->axis[i].half * 50) way = 1;
			else if (abs(off) < e->axis[i].half * 40) way = 0;
			if (way == e->axis[i].way) continue;
			if (e->axis[i].way) ext_set(st, e, e->axis[i].way < 0 ? neg[i] : pos[i], false);
			if (way)            ext_set(st, e, way < 0 ? neg[i] : pos[i], true);
			e->axis[i].way = way;
		}
	}
	if (n < 0 && errno != EAGAIN) {          /* ENODEV: it went */
		for (b = 0; b < IN_COUNT; b++) ext_set(st, e, (in_button)b, false);
		close(e->fd);
		e->fd = -1;
		/* And look again at the next poll: a pad that comes back gets
		 * the same event number and device number, and seen before this
		 * read as gone it was taken for this one, still open */
		input_dir.tv_sec = input_dir.tv_nsec = 0;
		fprintf(stderr, "input: a gamepad went\n");
	}
}

int plat_gamepads(void)
{
	int i, n = 0;

	for (i = 0; i < EXT_MAX; i++) n += ext[i].fd >= 0;
	return n;
}

void plat_input_poll(in_state *st)
{
	SDL_Event e;

	memset(st->pressed, 0, sizeof st->pressed);
	if (plat_terminating()) st->quit_requested = true;
	if (menu_release_next) {
		plat_set_btn(st, IN_MENU, false);
		menu_release_next = false;
	}
	/* Whoever pumps input owns the volume; see the Brick's file. */
	plat_audio_jack_poll();
	if (!hdmi_ask && hdmi_follow()) show_screen();
	while (SDL_PollEvent(&e))
		if (e.type == SDL_QUIT) st->quit_requested = true;
	/* Function first, so one that went down before a volume key is seen
	 * before it */
	poll_fd(fd_home, st);
	poll_fd(fd_pad, st);
	poll_stick(st);
	poll_fd(fd_keys, st);
	poll_fd(fd_power, st);
	ext_scan();
	for (int i = 0; i < EXT_MAX; i++)
		if (ext[i].fd >= 0) ext_poll(st, &ext[i]);
}

bool device_power_pressed(void)
{
	struct input_event ev;
	bool pressed = false;

	while (fd_power >= 0 && read(fd_power, &ev, sizeof ev) == (ssize_t)sizeof ev)
		if (ev.type == EV_KEY && ev.code == KEY_POWER && ev.value == 1)
			pressed = true;
	return pressed;
}

/* ---- volume and brightness ------------------------------------------------- */

/* The codec's controls by ioctl on /dev/snd/controlC0, the kernel's struct
 * vendored as the Brick's file does it (see there for why). */
struct px_ctl_elem_id {
	unsigned int  numid;
	int           iface;
	unsigned int  device;
	unsigned int  subdevice;
	unsigned char name[44];
	unsigned int  index;
};
struct px_aes_iec958 {
	unsigned char status[24], subcode[147], pad, dig_subframe[4];
};
struct px_ctl_elem_value {
	struct px_ctl_elem_id id;
	unsigned int indirect: 1;
	union {
		union { long value[128]; long *value_ptr; } integer;
		union { long long value[64]; long long *value_ptr; } integer64;
		union { unsigned int item[128]; unsigned int *item_ptr; } enumerated;
		union { unsigned char data[512]; unsigned char *data_ptr; } bytes;
		struct px_aes_iec958 iec958;
	} value;
	unsigned char reserved[128];
};
#define PX_CTL_ELEM_WRITE _IOWR('U', 0x13, struct px_ctl_elem_value)

/* And for making a control: the integer case of the info struct, its union at
 * full size for the same reason, and the TLV header alone, since the request
 * number holds the header's size and not the data's. */
struct px_ctl_elem_info {
	struct px_ctl_elem_id id;
	int           type;
	unsigned int  access;
	unsigned int  count;
	int           owner;
	union {
		struct { long min, max, step; } integer;
		unsigned char reserved[128];
	} value;
	unsigned char reserved[64];
};
struct px_ctl_tlv {
	unsigned int numid;
	unsigned int length;
	unsigned int tlv[];
};
#define PX_CTL_ELEM_INFO  _IOWR('U', 0x11, struct px_ctl_elem_info)
#define PX_CTL_ELEM_ADD   _IOWR('U', 0x17, struct px_ctl_elem_info)
#define PX_CTL_TLV_WRITE  _IOWR('U', 0x1b, struct px_ctl_tlv)
#define PX_CTL_ELEM_UNLOCK _IOW('U', 0x15, struct px_ctl_elem_id)

/* The RK817's "Master Playback Volume": 0-255 on both channels, NOT inverted -
 * 255 is 0 dB and 0 is -95 dB, read with amixer 2026-10-01. It has no switch,
 * so 0 is the cut. Speaker or headphones is "Playback Mux", which the system's
 * jackswitch daemon drives.
 *
 * The windows were set by ear on 2026-10-02, the way the Brick's were: a game
 * playing, the register stepped over SSH until Eric called each end.
 *
 * Speaker: full volume is comfortable and does not distort, so position 20 is
 * raw 255. The floor was walked up from the old guess (raw 140, too quiet):
 * 148 and 156 too quiet, 164 too quiet beside 172, and 172 called right for
 * position 1. About 31 dB, so about 1.6 dB a press.
 *
 * Headphones (Apple EarPods): walked up from quiet to the most wanted - full
 * volume was a step too far, raw 244 is the top. The floor was walked down
 * from 172, 6 dB at a time, everything too loud until raw 76. About 63 dB,
 * 3.3 dB a press; EarPods are efficient, and a less sensitive pair will want
 * a different floor, as on the Brick.
 *
 * The constants are the windows that put positions 1 and 20 exactly on those
 * raw values with aout_level_to_raw's rounding: speaker 0-87, headphones
 * 11-188, in attenuation.
 *
 * Kept as ATTENUATION from 255, so the shared aout_level_to_raw - written for
 * the Brick's inverted register, loud end low - lays the positions out with
 * the same rounding. Diatom's port uses the same numbers and the same
 * arithmetic: a level that crosses the socket has to mean the same thing on
 * both sides. Change one, change the other. */
#define GAIN_CTL      "Master Playback Volume"
#define GAIN_RAW_MAX  255
#define SPK_ATT_TOP   0      /* attenuation at position 20 */
#define SPK_ATT_BOTTOM 87    /* and at position 0, which the cut replaces */
#define HP_ATT_TOP    11
#define HP_ATT_BOTTOM 188
#define VOL_MAX       PLAT_VOL_MAX

/* The HDMI sound's volume: a software one, "HDMI Playback Volume" on this
 * card, which plastron's ALSA config puts in front of the output (its
 * pcm.hdmi), as HDMI has none of its own. This one is always here, so it is
 * written with every level, the codec's too, and plugging a screen in needs
 * nothing re-applied.
 *
 * 0-255 over -95.625 to 0 dB: 0.375 dB a step, the codec's step, so the
 * window is in the same units as the codec's. 0 is silence.
 *
 * The window is the speaker's: the top is all of it, for the screen's own
 * volume to turn down. Diatom's port writes the same control with the same
 * numbers. Change one, change the other, and asound.conf's min_dB with them. */
#define HDMI_CTL        "HDMI Playback Volume"
#define HDMI_RAW_MAX    255
#define HDMI_DB_MIN     (-9562)   /* hundredths of a dB, as alsa-lib rounds -95.625 */
#define HDMI_DB_STEP    37        /* and 0.375 */
#define HDMI_ATT_TOP    0
#define HDMI_ATT_BOTTOM 87

/* sysfs, 0-1666, 0 dark. The kernel's own table, along the CIE 1931 curve, so
 * equal steps look equal and the rungs are evenly spaced. The floor is 6.7% of
 * full on the PWM, the Pixel 2's floor, not yet checked by eye here. Diatom's
 * port holds the same rungs; change one, change the other. */
#define BACKLIGHT       "/sys/class/backlight/backlight/brightness"
static const int bright_ladder[] = {
	516, 621, 725, 830, 934, 1039, 1143, 1248, 1352, 1457, 1561, 1666
};
#define BRIGHT_MAX ((int)(sizeof bright_ladder / sizeof bright_ladder[0]) - 1)
_Static_assert(BRIGHT_MAX == PLAT_BRIGHT_MAX, "bright_ladder vs PLAT_BRIGHT_MAX");

static int mixer_fd = -1;
static int cur_vol = -1, cur_bright = -1;
static int jack_was = -1;

static int clampi(int v, int lo, int hi)
{
	return v < lo ? lo : (v > hi ? hi : v);
}

static void write_file(const char *path, const char *text)
{
	int fd = open(path, O_WRONLY | O_CLOEXEC);

	if (fd < 0) return;
	if (write(fd, text, strlen(text)) < 0) { /* best effort */ }
	close(fd);
}

static int read_int(const char *path)
{
	char buf[16];
	int fd = open(path, O_RDONLY | O_CLOEXEC);
	ssize_t n;

	if (fd < 0) return -1;
	n = read(fd, buf, sizeof buf - 1);
	close(fd);
	if (n <= 0) return -1;
	buf[n] = '\0';
	return atoi(buf);
}

/* Found by input_scan with the buttons, which plat_input_init runs first. */
static void jack_open(void)
{
	if (jack_fd < 0) input_scan();
	if (jack_fd < 0) fprintf(stderr, "settings: no headphone jack input node\n");
}

static int jack_present(void)
{
	unsigned long bits[NLONGS(SW_MAX)];

	if (jack_fd < 0) return 0;
	memset(bits, 0, sizeof bits);
	if (ioctl(jack_fd, EVIOCGSW(sizeof bits), bits) < 0) return 0;
	return BIT_IS_SET(bits, SW_HEADPHONE_INSERT) ? 1 : 0;
}

static void ctl_write(const char *name, long raw)
{
	struct px_ctl_elem_value c;

	if (mixer_fd < 0) return;
	memset(&c, 0, sizeof c);
	c.id.iface = 2;                                 /* SNDRV_CTL_ELEM_IFACE_MIXER */
	snprintf((char *)c.id.name, sizeof c.id.name, "%s", name);
	/* Both channels: one written alone reads as a balance problem. */
	c.value.integer.value[0] = raw;
	c.value.integer.value[1] = raw;
	if (ioctl(mixer_fd, PX_CTL_ELEM_WRITE, &c) < 0)
		fprintf(stderr, "settings: mixer rejected '%s' = %ld\n", name, raw);
}

static long hdmi_raw(int v)
{
	return v == 0 ? 0
	     : HDMI_RAW_MAX - aout_level_to_raw(v, VOL_MAX, HDMI_ATT_TOP, HDMI_ATT_BOTTOM);
}

static void apply_volume(int v)
{
	int hp = jack_present();
	long raw = v == 0 ? 0
	         : GAIN_RAW_MAX - aout_level_to_raw(v, VOL_MAX,
	                                            hp ? HP_ATT_TOP : SPK_ATT_TOP,
	                                            hp ? HP_ATT_BOTTOM : SPK_ATT_BOTTOM);

	jack_was = hp;
	cur_vol = v;
	ctl_write(GAIN_CTL, raw);
	ctl_write(HDMI_CTL, hdmi_raw(v));
}

/* alsa-lib makes the HDMI control itself the first time something plays
 * through it, at 0 dB, the loudest there is. Made here first, before Muse
 * or a game can play, it is kept as it is, at the player's level. It has to
 * be the shape alsa-lib checks for, or it is replaced: two channels, 0-255,
 * and a dB scale. A control added by hand stays until the next boot, so a
 * restart finds it there. */
static void hdmi_volume_create(void)
{
	struct px_ctl_elem_info info;
	unsigned int tlv[6];

	if (mixer_fd < 0) return;
	memset(&info, 0, sizeof info);
	info.id.iface = 2;                              /* SNDRV_CTL_ELEM_IFACE_MIXER */
	snprintf((char *)info.id.name, sizeof info.id.name, "%s", HDMI_CTL);
	if (ioctl(mixer_fd, PX_CTL_ELEM_INFO, &info) == 0) return;
	info.type   = 2;                                /* SNDRV_CTL_ELEM_TYPE_INTEGER */
	info.access = 0x3 | 0x20;                       /* READWRITE, TLV_WRITE */
	info.count  = 2;
	info.owner  = 1;                                /* one element, on adding */
	info.value.integer.max = HDMI_RAW_MAX;
	if (ioctl(mixer_fd, PX_CTL_ELEM_ADD, &info) < 0) {
		fprintf(stderr, "settings: could not add '%s'\n", HDMI_CTL);
		return;
	}
	tlv[0] = info.id.numid;
	tlv[1] = 4 * sizeof tlv[0];
	tlv[2] = 1;                                     /* SNDRV_CTL_TLVT_DB_SCALE */
	tlv[3] = 2 * sizeof tlv[0];
	tlv[4] = (unsigned int)HDMI_DB_MIN;
	tlv[5] = HDMI_DB_STEP;
	if (ioctl(mixer_fd, PX_CTL_TLV_WRITE, tlv) < 0)
		fprintf(stderr, "settings: no dB scale for '%s'\n", HDMI_CTL);
	/* The kernel locks a control added by hand to whoever added it, for as
	 * long as they hold the card open, and this holds it open for good: a
	 * game's volume presses, written by Diatom, were refused until the menu
	 * had the launcher write the level (seen 2026-10-05). */
	if (ioctl(mixer_fd, PX_CTL_ELEM_UNLOCK, &info.id) < 0)
		fprintf(stderr, "settings: could not unlock '%s'\n", HDMI_CTL);
	/* Added at 0, silence: the middle until a level is known. */
	ctl_write(HDMI_CTL, hdmi_raw(VOL_MAX / 2));
}

static void apply_brightness(int b)
{
	char text[8];

	cur_bright = b;
	snprintf(text, sizeof text, "%d\n", bright_ladder[b]);
	write_file(BACKLIGHT, text);
}

static void levels_save(void)
{
	db_set_int(db_dev(), "volume", cur_vol);
	db_set_int(db_dev(), "brightness", cur_bright);
}

void plat_settings_init(void)
{
	int v, b, raw;

	mixer_fd = open("/dev/snd/controlC0", O_RDWR | O_CLOEXEC);
	if (mixer_fd < 0) fprintf(stderr, "settings: no /dev/snd/controlC0\n");
	jack_open();

	/* The player's last choice wins, as on the Brick; failing that, whatever
	 * the panel is already at, to the nearest rung. */
	v = db_get_int(db_dev(), "volume", -1);
	b = db_get_int(db_dev(), "brightness", -1);
	if (b < 0 && (raw = read_int(BACKLIGHT)) >= 0) {
		int i;

		b = 0;
		for (i = 1; i <= BRIGHT_MAX; i++)
			if (abs(bright_ladder[i] - raw) < abs(bright_ladder[b] - raw)) b = i;
	}
	cur_vol    = v >= 0 ? clampi(v, 0, VOL_MAX)    : -1;
	cur_bright = b >= 0 ? clampi(b, 0, BRIGHT_MAX) : BRIGHT_MAX / 2;
	hdmi_volume_create();
	if (cur_vol >= 0) apply_volume(cur_vol);
	apply_brightness(cur_bright);
}

/* Off and back on at the same level: bl_power, the backlight's own switch, so
 * the brightness is not touched. Muse's pocket lock. On is for when nothing is
 * on HDMI. */
void plat_backlight(bool on)
{
	light_wanted = on;
	panel_light();
}

/* The windows differ by jack, so the level is re-applied when a plug goes in
 * or out, as on the Brick. */
void plat_audio_jack_poll(void)
{
	if (!aout_should_reapply(jack_was, jack_present() != 0, cur_vol >= 0)) return;
	apply_volume(cur_vol);
}

bool plat_headphones_present(void) { return jack_present() != 0; }

/* The USB port is never a host here yet. */
bool plat_usb_audio_present(void) { return false; }

/* A screen on HDMI that takes sound: its EDID's CEA block says so, and the
 * sound card is there, whose driver plastron loads after the codec's. A
 * monitor without speakers of its own often says so too; that is what the
 * Audio Output row's Speaker is for. The EDID is read from the screen when the
 * picture goes to it, a moment after the plug, so it is looked at again for as
 * long as there is none. */
bool plat_hdmi_audio_present(void)
{
	static bool was, sound;
	static unsigned len;
	unsigned char e[512];
	bool plugged = hdmi_plugged(false);
	ssize_t n, b;
	int fd;

	if (plugged != was) { was = plugged; len = 0; sound = false; }
	if (!plugged) return false;
	if (!len && (fd = hdmi_sysfs("edid")) >= 0) {
		n = read(fd, e, sizeof e);
		close(fd);
		len = n > 0 ? (unsigned)n : 0;
		for (b = 128; b + 128 <= n; b += 128)
			if (e[b] == 0x02 && (e[b + 3] & 0x40)) sound = true;
	}
	return sound && access("/proc/asound/HDMI", F_OK) == 0;
}

/* Files over the USB cable: plastron gives usb0 this address and hands the
 * computer one of its own (S40usbgadget). The link's carrier says whether a
 * computer is on the cable; without one, files go over Wi-Fi. */
#define CABLE_ADDR    "10.42.0.1"
#define CABLE_CARRIER "/sys/class/net/usb0/carrier"

bool plat_cable_link(char *addr, size_t n)
{
	if (read_int(CABLE_CARRIER) != 1) return false;
	if (addr && n) snprintf(addr, n, "%s", CABLE_ADDR);
	return true;
}

/* The USB controller lets go of the cable and takes it again, so the computer
 * sees a new device plugged in. Seen 2026-10-08: the Mac dropped the Pixel as
 * if unplugged while the controller here went on saying "configured" and never
 * offered itself again; a restart was the only way back. A third of a second
 * apart, long enough for the computer to notice it went. */
void plat_cable_reconnect(void)
{
	static const struct timespec gap = { 0, 300 * 1000000L };
	DIR *d = opendir("/sys/class/udc");
	struct dirent *e;

	if (!d) return;
	while ((e = readdir(d))) {
		char path[300];
		int fd;

		if (e->d_name[0] == '.') continue;
		snprintf(path, sizeof path, "/sys/class/udc/%s/soft_connect", e->d_name);
		if ((fd = open(path, O_WRONLY | O_CLOEXEC)) < 0) continue;
		if (write(fd, "disconnect", 10) < 0) { /* left as it was */ }
		close(fd);
		nanosleep(&gap, NULL);
		if ((fd = open(path, O_WRONLY | O_CLOEXEC)) < 0) continue;
		if (write(fd, "connect", 7) < 0) { /* the next screen tries again */ }
		close(fd);
		fprintf(stderr, "wire: the cable connection made fresh\n");
		break;
	}
	closedir(d);
}

/* Not needed here, as far as is known. */
void plat_cable_slow_charge(bool on) { (void)on; }

/* No mute switch on this device. */
bool plat_mute_poll(bool own_volume) { (void)own_volume; return false; }
bool plat_muted(void) { return false; }

void device_levels_forget(void) { jack_was = -1; }

int plat_volume_get(void)     { return cur_vol; }
int plat_brightness_get(void) { return cur_bright; }

void plat_volume_nudge(int delta)
{
	if (mixer_fd < 0) return;
	apply_volume(clampi((cur_vol < 0 ? 0 : cur_vol) + delta, 0, VOL_MAX));
	levels_save();
	plat_osd_show(2, cur_vol, VOL_MAX);
}

void plat_brightness_nudge(int delta)
{
	apply_brightness(clampi(cur_bright + delta, 0, BRIGHT_MAX));
	levels_save();
	plat_osd_show(1, cur_bright, BRIGHT_MAX);
}

void plat_volume_set_pct(int pct)
{
	if (mixer_fd < 0) return;
	apply_volume(clampi((pct * VOL_MAX + 50) / 100, 0, VOL_MAX));
	levels_save();
}

void plat_brightness_set(int level)
{
	apply_brightness(clampi(level, 0, BRIGHT_MAX));
	levels_save();
}

/* The radio is on the board; wlan0 is there once its driver has loaded.
 * Bluetooth is on the same chip, and comes up only when it is turned on, by
 * plastron's /etc/init.d/bluetooth: a system that has the script has it. */
bool plat_has_wifi(void)      { return access("/sys/class/net/wlan0", F_OK) == 0; }
bool plat_has_bluetooth(void) { return access("/etc/init.d/bluetooth", X_OK) == 0; }
/* plastron starts bluealsa without --a2dp-volume: one headset took the volume
 * it was sent and played at full whatever it was */
bool plat_bt_soft_volume(void) { return true; }

const char *plat_device_name(void) { return "rk3566"; }

/* As on the Pixel 2: busybox init runs its ::shutdown: lines on SIGQUIT and
 * then execs the ::restart: one, plastron's /usr/sbin/tortos-update. Only
 * where that is on the root: 2.3.1 and before have no such line to run. */
bool plat_update_handoff(void)
{
	if (access("/usr/sbin/tortos-update", X_OK) != 0) return false;
	sync();
	return kill(1, SIGQUIT) == 0;
}

/* FUNCTION with volume up or down (key_event). */
bool plat_brightness_on_volume(void) { return true; }

bool plat_battery_lights(void) { return false; }

/* ---- battery ---- */

#define CABLE_HOLDS_PCT 20

/* A level written to /tmp/tortos_fake_batt stands in for the gauge, off the
 * charger, for testing the low and empty battery: written from a shell, so it
 * can change while a game runs, and gone at power-off. */
bool plat_battery(int *pct, bool *charging)
{
	int fake = read_int("/tmp/tortos_fake_batt");
	char st[32] = { 0 };
	FILE *s;
	int v;

	if (fake >= 0) {
		if (pct) *pct = fake;
		if (charging) *charging = false;
		return true;
	}
	if ((v = read_int("/sys/class/power_supply/battery/capacity")) < 0) return false;
	if (pct) *pct = v;
	if (charging) {
		*charging = false;
		if ((s = fopen("/sys/class/power_supply/battery/status", "r"))) {
			if (fgets(st, sizeof st, s) &&
			    (strncmp(st, "Charging", 8) == 0 || strncmp(st, "Full", 4) == 0))
				*charging = true;
			fclose(s);
		}
		/* A full battery on the cable says "Discharging": the charger has
		 * stopped and a little current still goes out, 54 mA on an RG ARC-D.
		 * So the cable counts too, and Auto Off waits. Not with the battery at a
		 * fifth or less, when a cable that can't keep up must not hide that. */
		if (!*charging && v > CABLE_HOLDS_PCT &&
		    read_int("/sys/class/power_supply/rk817-charger/online") == 1)
			*charging = true;
	}
	return true;
}

bool plat_battery_mv(int *mv)
{
	int v = read_int("/tmp/tortos_fake_batt_mv");

	if (v <= 0) {
		/* The RK817's gauge has no voltage_now, only this */
		if ((v = read_int("/sys/class/power_supply/battery/voltage_avg")) <= 0) return false;
		v /= 1000;
	}
	if (mv) *mv = v;
	return true;
}

/* By the gauge's level: it counts the charge going out, so its percentage
 * falls steadily to the end, and 2% came 22 minutes before the power cut
 * under a game. Its voltage holds and then, under a game, drops off a cliff
 * in the last 15, which leaves little to go by. */
int plat_battery_critical_mv(void) { return 0; }
int plat_battery_empty_mv(void)    { return 0; }
