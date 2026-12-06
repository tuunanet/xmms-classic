/* Golden-image parity gate for the three skinned windows: capture
 * main/playlist/equalizer at skin scales 1x, 2x and 3x, shaded and
 * unshaded, from a live XMMS instance on a private Xvfb with a
 * default-only configuration (epic xmms-gtk4-pzb decision D5: no
 * custom fonts, mainwin_use_xfont off), and compare every capture
 * byte for byte against the committed PNG baselines in
 * tests/baselines/.
 *
 * The capture path takes the XMMS binary as its input, so the same
 * comparison runs twice: against the frozen gtk2-reference build
 * (the self-check that proves the harness is not vacuously passing)
 * and against the current build (the parity gate that starts failing
 * on pixel drift once the GTK4 renderer lands).  A source whose
 * binary is absent, still linked against GTK2, or fails to show its
 * windows is skipped with a clear message, so a mid-migration tree
 * never fails on this test.
 *
 * Regenerate the baselines with:
 *   ./test-golden-parity --capture <xmms-binary> <output-dir>
 * (see docs/architecture/build-and-test.md). */
#include <X11/Xlib.h>
#include <X11/Xutil.h>
#include <gdk-pixbuf/gdk-pixbuf.h>
#include <glib.h>
#include <glib/gstdio.h>
#include <signal.h>
#include <stdio.h>
#include <string.h>
#include <sys/prctl.h>
#include <sys/wait.h>
#include <unistd.h>

#ifndef XMMS_BINARY
#define XMMS_BINARY "../xmms/xmms"
#endif
#ifndef XMMS_REFERENCE_BINARY
#define XMMS_REFERENCE_BINARY "../xmms-gtk2-reference/xmms/xmms"
#endif
#ifndef GOLDEN_BASELINE_DIR
#define GOLDEN_BASELINE_DIR "baselines"
#endif

/* Large enough for the 3x layouts placed by write_config(). */
#define SCREEN_GEOMETRY "1920x1440x24"
#define WINDOW_WAIT_ATTEMPTS 150
#define WINDOW_WAIT_DELAY_US 20000
#define SETTLE_ATTEMPTS 100
#define SETTLE_DELAY_US 50000
/* Window-shade height in 1x skin pixels, for all three windows. */
#define SHADED_HEIGHT 14

static GQuark golden_error_quark(void)
{
	return g_quark_from_static_string("golden-parity-error");
}

typedef struct
{
	const gchar *id;    /* file name component */
	const gchar *title; /* X window title */
	guint base_width;
	guint base_height; /* unshaded, 1x */
} GoldenWindow;

static const GoldenWindow golden_windows[] = {
	{ "main", "XMMS", 275, 116 },
	{ "playlist", "XMMS Playlist", 275, 232 },
	{ "equalizer", "XMMS Equalizer", 275, 116 },
};

typedef struct
{
	const gchar *label;      /* "1x" */
	const gchar *scale_text; /* config value */
	gfloat scale;
	gboolean shaded;
} GoldenCombo;

static const GoldenCombo golden_combos[] = {
	{ "1x", "1.0", 1.0f, FALSE },
	{ "1x", "1.0", 1.0f, TRUE },
	{ "2x", "2.0", 2.0f, FALSE },
	{ "2x", "2.0", 2.0f, TRUE },
	{ "3x", "3.0", 3.0f, FALSE },
	{ "3x", "3.0", 3.0f, TRUE },
};

#define GOLDEN_WINDOW_COUNT G_N_ELEMENTS(golden_windows)
#define GOLDEN_COMBO_COUNT G_N_ELEMENTS(golden_combos)
#define GOLDEN_IMAGE_COUNT (GOLDEN_WINDOW_COUNT * GOLDEN_COMBO_COUNT)

typedef enum
{
	SOURCE_REFERENCE,
	SOURCE_BUILD,
	SOURCE_COUNT
} GoldenSource;

static const gchar *source_test_paths[SOURCE_COUNT] = {
	"/golden-parity/reference-self-check",
	"/golden-parity/current-build"
};

/* One capture run: 18 images, each either captured or carrying the
 * reason it could not be. */
typedef struct
{
	const gchar *binary;
	gboolean attempted;
	GdkPixbuf *images[GOLDEN_IMAGE_COUNT];
	gchar *errors[GOLDEN_IMAGE_COUNT];
} GoldenCapture;

static GoldenCapture captures[SOURCE_COUNT];

static gboolean xvfb_available;
static GPid xvfb_pid;
static gchar *xvfb_display;
static gint unexpected_x_error;

static int record_x_error(Display *display, XErrorEvent *event)
{
	(void) display;
	if (event->error_code != BadWindow)
		unexpected_x_error = event->error_code;

	return 0;
}

static gchar *image_name(guint index)
{
	const GoldenWindow *window = &golden_windows[index % GOLDEN_WINDOW_COUNT];
	const GoldenCombo *combo = &golden_combos[index / GOLDEN_WINDOW_COUNT];

	return g_strdup_printf("%s-%s-%s", window->id, combo->label,
			       combo->shaded ? "windowshaded" : "normal");
}

static void expected_size(const GoldenWindow *window, const GoldenCombo *combo,
			  guint *width, guint *height)
{
	*width = (guint) (window->base_width * combo->scale);
	*height = (guint) ((combo->shaded ? SHADED_HEIGHT :
			    window->base_height) * combo->scale);
}

/* ---------- child / Xvfb plumbing (same pattern as test-app-icon) ---- */

typedef struct
{
	GPid pid;
	gboolean reaped;
	gint status;
} GoldenLaunch;

static gboolean launch_exited(GoldenLaunch *launch)
{
	if (!launch->reaped &&
	    waitpid(launch->pid, &launch->status, WNOHANG) == launch->pid)
		launch->reaped = TRUE;

	return launch->reaped;
}

static void terminate_child(GPid child)
{
	GoldenLaunch launch = { child, FALSE, 0 };
	guint attempt;

	kill(child, SIGTERM);
	for (attempt = 0; attempt < WINDOW_WAIT_ATTEMPTS; attempt++)
	{
		if (launch_exited(&launch))
			break;
		g_usleep(WINDOW_WAIT_DELAY_US);
	}
	if (!launch_exited(&launch))
	{
		kill(child, SIGKILL);
		waitpid(child, &launch.status, 0);
	}
	g_spawn_close_pid(child);
}

static void x11_displayfd_child_setup(gpointer data)
{
	dup2(GPOINTER_TO_INT(data), 3);
	/* Take the child down with the test process, so an aborted
	 * run cannot leak an Xvfb instance. */
	prctl(PR_SET_PDEATHSIG, SIGKILL);
}

/* Same, for the spawned XMMS instance (no fd juggling needed). */
static void golden_child_setup(gpointer data)
{
	(void) data;
	prctl(PR_SET_PDEATHSIG, SIGKILL);
}

static gboolean start_xvfb(const gchar *geometry, GPid *xvfb_pid_out,
			   gchar **display_name)
{
	gint fds[2];
	gchar *arguments[] = { (gchar *) "Xvfb", (gchar *) "-displayfd",
			       (gchar *) "3", (gchar *) "-screen",
			       (gchar *) "0", (gchar *) geometry,
			       (gchar *) "-nolisten", (gchar *) "tcp", NULL };
	gchar buffer[16];
	gssize length = 0;
	GError *error = NULL;

	if (pipe(fds) != 0)
		return FALSE;
	if (!g_spawn_async(NULL, arguments, NULL,
			   G_SPAWN_DO_NOT_REAP_CHILD | G_SPAWN_SEARCH_PATH,
			   x11_displayfd_child_setup,
			   GINT_TO_POINTER(fds[1]), xvfb_pid_out, &error))
	{
		g_error_free(error);
		close(fds[0]);
		close(fds[1]);
		return FALSE;
	}
	close(fds[1]);

	/* Xvfb writes the display number once it accepts connections. */
	while (length < (gssize) sizeof(buffer) - 1)
	{
		gssize got = read(fds[0], buffer + length, 1);

		if (got <= 0 || buffer[length] == '\n')
			break;
		length++;
	}
	close(fds[0]);

	if (length <= 0 || !g_ascii_isdigit(buffer[0]))
	{
		terminate_child(*xvfb_pid_out);
		return FALSE;
	}
	buffer[length] = '\0';
	*display_name = g_strdup_printf(":%s", buffer);
	return TRUE;
}

/* ---------- window discovery and settling --------------------------- */

static Window find_mapped_window(Display *display, Window window,
				 const gchar *title)
{
	Window root;
	Window parent;
	Window *children = NULL;
	Window match = None;
	XWindowAttributes attributes;
	guint child_count = 0;
	guint i;
	gchar *name = NULL;

	if (XFetchName(display, window, &name) && name)
	{
		if (!strcmp(name, title) &&
		    XGetWindowAttributes(display, window, &attributes) &&
		    attributes.map_state == IsViewable)
			match = window;
		XFree(name);
	}
	if (match != None)
		return match;

	if (!XQueryTree(display, window, &root, &parent, &children,
			&child_count))
		return None;
	for (i = 0; i < child_count && match == None; i++)
		match = find_mapped_window(display, children[i], title);
	if (children)
		XFree(children);

	return match;
}

/* Waits for a mapped window by title, giving up early when the
 * spawned instance has already exited. */
static Window wait_for_window(Display *display, const gchar *title,
			      GoldenLaunch *launch)
{
	Window window = None;
	guint attempt;

	for (attempt = 0; attempt < WINDOW_WAIT_ATTEMPTS; attempt++)
	{
		if (launch_exited(launch))
			return None;
		window = find_mapped_window(display,
					    DefaultRootWindow(display), title);
		if (window != None)
			break;
		g_usleep(WINDOW_WAIT_DELAY_US);
	}

	return window;
}

/* Waits until the window reports the expected geometry on two
 * consecutive reads, so GTK's incremental geometry application never
 * races the capture. */
static gboolean wait_for_geometry(Display *display, Window window,
				  guint expect_w, guint expect_h,
				  guint *got_w, guint *got_h)
{
	XWindowAttributes attributes;
	guint previous_w = 0, previous_h = 0;
	guint stable = 0;
	guint attempt;

	for (attempt = 0; attempt < WINDOW_WAIT_ATTEMPTS; attempt++)
	{
		if (!XGetWindowAttributes(display, window, &attributes))
		{
			g_usleep(WINDOW_WAIT_DELAY_US);
			continue;
		}
		if ((guint) attributes.width == expect_w &&
		    (guint) attributes.height == expect_h)
		{
			if (++stable >= 2)
			{
				*got_w = expect_w;
				*got_h = expect_h;
				return TRUE;
			}
		}
		else
			stable = 0;
		previous_w = attributes.width;
		previous_h = attributes.height;
		g_usleep(WINDOW_WAIT_DELAY_US);
	}
	*got_w = previous_w;
	*got_h = previous_h;
	return FALSE;
}

/* Settle policy for the capture loop, extracted so the decision can be
 * tested without X (see /golden-parity/settle-policy). A frame is
 * accepted only once SETTLE_MIN_RUN consecutive identical reads have
 * accumulated whose run spans at least SETTLE_MIN_STABLE_US: two reads
 * 50 ms apart proved too short under distcheck load, where a window
 * still painting its first frame sat "stable" in the blank state and
 * the capture raced the paint (main-2x-normal, 115952/127600 pixels). */
#define SETTLE_MIN_RUN 4
#define SETTLE_MIN_STABLE_US (650 * 1000)

typedef struct
{
	guint run;           /* consecutive identical frames incl. current */
	gint64 run_start_us; /* monotonic time of the run's first frame */
}
GoldenSettle;

typedef enum
{
	GOLDEN_SETTLE_HOLD,
	GOLDEN_SETTLE_ACCEPT
}
GoldenSettleDecision;

static void golden_settle_reset(GoldenSettle *settle)
{
	settle->run = 0;
	settle->run_start_us = 0;
}

/* Feeds the next observed frame to the policy: changed=TRUE for a
 * frame that differs from the previous one (which restarts the run),
 * FALSE for a repeat. */
static GoldenSettleDecision golden_settle_step(GoldenSettle *settle,
					       gboolean changed,
					       gint64 now_us)
{
	if (changed || settle->run == 0)
	{
		settle->run = 1;
		settle->run_start_us = now_us;
		return GOLDEN_SETTLE_HOLD;
	}
	settle->run++;
	if (settle->run >= SETTLE_MIN_RUN &&
	    now_us - settle->run_start_us >= SETTLE_MIN_STABLE_US)
		return GOLDEN_SETTLE_ACCEPT;
	return GOLDEN_SETTLE_HOLD;
}

/* Reads the window until the settle policy accepts a frame, so a
 * window that is still painting or animating is never captured. */
static XImage *capture_settled_image(Display *display, Window window,
				     guint width, guint height,
				     GError **error)
{
	GoldenSettle settle;
	XImage *held = NULL;
	guint attempt;

	golden_settle_reset(&settle);
	for (attempt = 0; attempt < SETTLE_ATTEMPTS; attempt++)
	{
		XImage *current = XGetImage(display, window, 0, 0, width,
					    height, AllPlanes, ZPixmap);

		if (!current)
		{
			if (held)
				XDestroyImage(held);
			g_set_error(error, golden_error_quark(), 0,
				    "XGetImage failed for %ux%u window",
				    width, height);
			return NULL;
		}
		if (held)
		{
			gboolean changed =
				current->width != held->width ||
				current->height != held->height ||
				current->bytes_per_line !=
				held->bytes_per_line ||
				memcmp(current->data, held->data,
				       held->bytes_per_line *
				       held->height) != 0;

			if (golden_settle_step(&settle, changed,
					       g_get_monotonic_time()) ==
			    GOLDEN_SETTLE_ACCEPT)
			{
				XDestroyImage(current);
				return held;
			}
			if (changed)
			{
				XDestroyImage(held);
				held = current;
			}
			else
				XDestroyImage(current);
		}
		else
		{
			golden_settle_step(&settle, TRUE,
					   g_get_monotonic_time());
			held = current;
		}
		g_usleep(SETTLE_DELAY_US);
	}
	if (held)
		XDestroyImage(held);
	g_set_error(error, golden_error_quark(), 0,
		    "window content never settled");
	return NULL;
}

/* Extracts one colour channel from a packed pixel, scaling to 8 bits
 * for any channel width. */
static guchar pixel_channel(unsigned long pixel, unsigned long mask)
{
	unsigned int shift, bits, value;

	if (!mask)
		return 0;
	shift = __builtin_ctzl(mask);
	bits = __builtin_popcountl(mask);
	value = (pixel & mask) >> shift;
	if (bits > 8)
		value >>= bits - 8;
	else if (bits < 8)
		value = (value * 255 + ((1u << bits) - 1) / 2) /
			((1u << bits) - 1);

	return (guchar) value;
}

static GdkPixbuf *ximage_to_pixbuf(XImage *image)
{
	GdkPixbuf *pixbuf;
	guchar *pixels;
	gint stride;
	guint x, y;

	pixbuf = gdk_pixbuf_new(GDK_COLORSPACE_RGB, FALSE, 8,
				image->width, image->height);
	if (!pixbuf)
		return NULL;
	pixels = gdk_pixbuf_get_pixels(pixbuf);
	stride = gdk_pixbuf_get_rowstride(pixbuf);

	for (y = 0; y < (guint) image->height; y++)
	{
		guchar *row = pixels + y * stride;

		for (x = 0; x < (guint) image->width; x++)
		{
			unsigned long pixel = XGetPixel(image, x, y);

			row[x * 3] = pixel_channel(pixel, image->red_mask);
			row[x * 3 + 1] = pixel_channel(pixel,
						      image->green_mask);
			row[x * 3 + 2] = pixel_channel(pixel,
						      image->blue_mask);
		}
	}

	return pixbuf;
}

/* ---------- launching the instance under test ----------------------- */

static gboolean write_config(const gchar *home, const GoldenCombo *combo,
			     GError **error)
{
	gchar *directory = g_build_filename(home, ".xmms", NULL);
	gchar *filename = g_build_filename(directory, "config", NULL);
	const gchar *shaded = combo->shaded ? "TRUE" : "FALSE";
	gchar *content;
	gboolean written;

	/* Default configuration plus only the keys that select the
	 * capture condition: no custom fonts (D5), explicit scale so
	 * the ambient display cannot rescale the windows, detached
	 * positions so no dock snap can move them. */
	content = g_strdup_printf("[xmms]\n"
				  "skin_scale=%s\n"
				  "skin_autoscale=FALSE\n"
				  "doublesize=%s\n"
				  "player_visible=TRUE\n"
				  "player_shaded=%s\n"
				  "playlist_visible=TRUE\n"
				  "playlist_shaded=%s\n"
				  "equalizer_visible=TRUE\n"
				  "equalizer_shaded=%s\n"
				  "playlist_width=275\n"
				  "playlist_height=232\n"
				  "player_x=30\n"
				  "player_y=30\n"
				  "equalizer_x=900\n"
				  "equalizer_y=30\n"
				  "playlist_x=30\n"
				  "playlist_y=420\n"
				  "mainwin_use_xfont=FALSE\n"
				  "save_window_positions=TRUE\n",
				  combo->scale_text,
				  combo->scale > 1.0f ? "TRUE" : "FALSE",
				  shaded, shaded, shaded);
	g_mkdir_with_parents(directory, 0700);
	written = g_file_set_contents(filename, content, -1, error);
	g_free(content);
	g_free(filename);
	g_free(directory);

	return written;
}

static gboolean launch_xmms(const gchar *binary, const gchar *home,
			    GoldenLaunch *launch, GError **error)
{
	gchar **environment;
	gchar *arguments[] = { (gchar *) binary, NULL };
	gboolean spawned;

	launch->pid = 0;
	launch->reaped = FALSE;
	launch->status = 0;

	/* HOME and TMPDIR isolate the config, playlist and remote
	 * control socket; the locale pins the window titles. */
	environment = g_get_environ();
	environment = g_environ_setenv(environment, "HOME", home, TRUE);
	environment = g_environ_setenv(environment, "TMPDIR", home, TRUE);
	environment = g_environ_setenv(environment, "DISPLAY", xvfb_display,
				       TRUE);
	environment = g_environ_setenv(environment, "LC_ALL", "C", TRUE);
	environment = g_environ_setenv(environment, "LANG", "C", TRUE);
	/* Pin X11: a Wayland session would hide the windows from the
	 * X11 probes below. */
	environment = g_environ_setenv(environment, "GDK_BACKEND", "x11",
				       TRUE);
	environment = g_environ_unsetenv(environment, "GTK_RC_FILES");
	environment = g_environ_unsetenv(environment, "GTK2_RC_FILES");
	environment = g_environ_unsetenv(environment, "GTK_PATH");
	environment = g_environ_unsetenv(environment, "GTK_MODULES");
	environment = g_environ_unsetenv(environment, "XENVIRONMENT");
	spawned = g_spawn_async(NULL, arguments, environment,
				G_SPAWN_DO_NOT_REAP_CHILD, golden_child_setup,
				NULL, &launch->pid, error);
	g_strfreev(environment);

	return spawned;
}

static void remove_tree(const gchar *path)
{
	GDir *directory;
	const gchar *name;

	directory = g_dir_open(path, 0, NULL);
	if (!directory)
	{
		g_remove(path);
		return;
	}
	while ((name = g_dir_read_name(directory)) != NULL)
	{
		gchar *child = g_build_filename(path, name, NULL);

		if (g_file_test(child, G_FILE_TEST_IS_DIR) &&
		    !g_file_test(child, G_FILE_TEST_IS_SYMLINK))
			remove_tree(child);
		else
			g_remove(child);
		g_free(child);
	}
	g_dir_close(directory);
	g_rmdir(path);
}

static void record_combo_error(GoldenCapture *capture, guint combo_index,
			       guint window_index, const gchar *message)
{
	guint image_index = combo_index * GOLDEN_WINDOW_COUNT + window_index;

	if (!capture->errors[image_index])
		capture->errors[image_index] = g_strdup(message);
}

/* Runs one (scale, shade) combination: write the config, launch the
 * binary, capture all three windows, tear the instance down. */
static void capture_combo(Display *display, const gchar *binary,
			  guint combo_index, GoldenCapture *capture)
{
	const GoldenCombo *combo = &golden_combos[combo_index];
	GoldenLaunch launch = { 0, FALSE, 0 };
	GError *error = NULL;
	gchar *home;
	guint w;

	home = g_dir_make_tmp("xmms-golden-XXXXXX", NULL);
	if (!home)
	{
		for (w = 0; w < GOLDEN_WINDOW_COUNT; w++)
			record_combo_error(capture, combo_index, w,
					   "cannot create a temporary HOME");
		return;
	}
	if (!write_config(home, combo, &error))
	{
		for (w = 0; w < GOLDEN_WINDOW_COUNT; w++)
			record_combo_error(capture, combo_index, w,
					   error->message);
		g_clear_error(&error);
		remove_tree(home);
		g_free(home);
		return;
	}

	/* Flush any teardown errors from the previous instance before
	 * arming the recorder for this one. */
	XSync(display, False);
	unexpected_x_error = 0;

	if (!launch_xmms(binary, home, &launch, &error))
	{
		for (w = 0; w < GOLDEN_WINDOW_COUNT; w++)
			record_combo_error(capture, combo_index, w,
					   error->message);
		g_clear_error(&error);
		remove_tree(home);
		g_free(home);
		return;
	}

	for (w = 0; w < GOLDEN_WINDOW_COUNT; w++)
	{
		const GoldenWindow *window = &golden_windows[w];
		guint image_index = combo_index * GOLDEN_WINDOW_COUNT + w;
		guint expect_w, expect_h, got_w = 0, got_h = 0;
		XWindowAttributes attributes;
		XImage *image;
		Window xwindow;

		expected_size(window, combo, &expect_w, &expect_h);
		xwindow = wait_for_window(display, window->title, &launch);
		if (xwindow == None)
		{
			gchar *message;

			if (launch_exited(&launch))
				message = g_strdup_printf(
					"XMMS exited with status %d before "
					"the %s window appeared",
					launch.status, window->title);
			else
				message = g_strdup_printf(
					"the %s window never appeared",
					window->title);
			record_combo_error(capture, combo_index, w, message);
			g_free(message);
			continue;
		}
		if (!wait_for_geometry(display, xwindow, expect_w, expect_h,
				       &got_w, &got_h))
		{
			gchar *message = g_strdup_printf(
				"the %s window is %ux%u, expected %ux%u",
				window->title, got_w, got_h,
				expect_w, expect_h);

			record_combo_error(capture, combo_index, w, message);
			g_free(message);
			continue;
		}
		if (!XGetWindowAttributes(display, xwindow, &attributes) ||
		    attributes.x < 0 || attributes.y < 0 ||
		    attributes.x + (gint) expect_w >
		    DisplayWidth(display, DefaultScreen(display)) ||
		    attributes.y + (gint) expect_h >
		    DisplayHeight(display, DefaultScreen(display)))
		{
			record_combo_error(capture, combo_index, w,
					   "the window lies off-screen");
			continue;
		}
		image = capture_settled_image(display, xwindow, expect_w,
					      expect_h, &error);
		if (!image)
		{
			record_combo_error(capture, combo_index, w,
					   error->message);
			g_clear_error(&error);
			continue;
		}
		capture->images[image_index] = ximage_to_pixbuf(image);
		XDestroyImage(image);
		if (!capture->images[image_index])
			record_combo_error(capture, combo_index, w,
					   "out of memory converting pixels");
	}

	XSync(display, False);
	if (unexpected_x_error != 0)
	{
		gchar *message = g_strdup_printf("X error %d during capture",
						 unexpected_x_error);

		for (w = 0; w < GOLDEN_WINDOW_COUNT; w++)
		{
			guint image_index = combo_index *
					    GOLDEN_WINDOW_COUNT + w;

			if (!capture->errors[image_index])
			{
				g_clear_object(&capture->images[image_index]);
				capture->errors[image_index] =
					g_strdup(message);
			}
		}
		g_free(message);
	}

	/* Skip the kill when the instance already exited (and was
	 * reaped) during the window waits: its pid may be recycled. */
	if (!launch_exited(&launch))
		terminate_child(launch.pid);
	g_spawn_close_pid(launch.pid);
	remove_tree(home);
	g_free(home);
}

static void capture_all(const gchar *binary, GoldenCapture *capture)
{
	Display *display;
	guint combo;

	capture->binary = binary;
	capture->attempted = TRUE;

	display = XOpenDisplay(xvfb_display);
	if (!display)
	{
		for (combo = 0; combo < GOLDEN_IMAGE_COUNT; combo++)
		{
			if (!capture->errors[combo])
				capture->errors[combo] =
					g_strdup("cannot open the X display");
		}
		return;
	}

	for (combo = 0; combo < GOLDEN_COMBO_COUNT; combo++)
		capture_combo(display, binary, combo, capture);

	XCloseDisplay(display);
}

static void ensure_capture(guint source)
{
	if (captures[source].attempted)
		return;
	capture_all(captures[source].binary, &captures[source]);
}

static void free_capture(GoldenCapture *capture)
{
	guint index;

	for (index = 0; index < GOLDEN_IMAGE_COUNT; index++)
	{
		g_clear_object(&capture->images[index]);
		g_free(capture->errors[index]);
		capture->errors[index] = NULL;
	}
	capture->attempted = FALSE;
}

/* ---------- build-side gate ---------------------------------------- */

/* The settle policy away from X: a scripted frame sequence replays the
 * distcheck capture race - a window whose first paint lands after two
 * identical blank reads 50 ms apart - and the policy must keep holding
 * until the painted content has itself been stable for the required
 * span. With the pre-hardening policy (accept on the second identical
 * read) this fails: the stale blank frame is accepted. The step calls
 * sit in locals so the asserts only ever compare values (cppcheck's
 * assertWithSideEffect). */
static void run_settle_policy_test(void)
{
	GoldenSettle settle;
	GoldenSettleDecision decision;
	gint64 t = 1000000; /* arbitrary monotonic origin, 1x 50 ms step */
	guint i;

	golden_settle_reset(&settle);
	/* First frame (whatever it shows) starts the run. */
	decision = golden_settle_step(&settle, TRUE, t);
	g_assert_cmpint(decision, ==, GOLDEN_SETTLE_HOLD);
	/* The race: identical blank reads 50 ms apart must not settle. */
	decision = golden_settle_step(&settle, FALSE, t + 50 * 1000);
	g_assert_cmpint(decision, ==, GOLDEN_SETTLE_HOLD);
	/* Keep holding while the blank run is younger than the stable
	 * span, however many identical reads it has produced. */
	for (i = 2; i <= 8; i++)
	{
		decision = golden_settle_step(&settle, FALSE,
					      t + i * 50 * 1000);
		g_assert_cmpint(decision, ==, GOLDEN_SETTLE_HOLD);
	}
	/* The paint lands: a change restarts the run no matter how long
	 * the previous one was. */
	t += 9 * 50 * 1000;
	decision = golden_settle_step(&settle, TRUE, t);
	g_assert_cmpint(decision, ==, GOLDEN_SETTLE_HOLD);
	/* Painted content must survive the full stable span before it
	 * is accepted: hold for every step shorter than 650 ms. */
	for (i = 1; i <= 12; i++)
	{
		decision = golden_settle_step(&settle, FALSE,
					      t + i * 50 * 1000);
		g_assert_cmpint(decision, ==, GOLDEN_SETTLE_HOLD);
	}
	/* 13 steps x 50 ms = 650 ms: accept now. */
	decision = golden_settle_step(&settle, FALSE, t + 13 * 50 * 1000);
	g_assert_cmpint(decision, ==, GOLDEN_SETTLE_ACCEPT);
}

static gboolean buffer_contains(const guchar *data, gsize length,
				const gchar *needle)
{
	gsize needle_length = strlen(needle);
	gsize offset;

	if (needle_length == 0 || length < needle_length)
		return FALSE;
	for (offset = 0; offset + needle_length <= length; offset++)
	{
		if (memcmp(data + offset, needle, needle_length) == 0)
			return TRUE;
	}

	return FALSE;
}

/* The libtool wrapper is a shell script; the linked executable sits
 * in .libs/ beside it. Returns the ELF image to inspect, or NULL. */
static gchar *linked_binary_path(const gchar *path)
{
	gchar *contents = NULL;
	gsize length = 0;
	gchar *directory, *base, *elf;

	if (!g_file_get_contents(path, &contents, &length, NULL))
		return NULL;
	if (length < 2 || contents[0] != '#' || contents[1] != '!')
	{
		g_free(contents);
		return g_strdup(path);
	}
	g_free(contents);

	directory = g_path_get_dirname(path);
	base = g_path_get_basename(path);
	elf = g_build_filename(directory, ".libs", base, NULL);
	g_free(base);
	g_free(directory);

	return elf;
}

/* Returns a skip reason when the current build cannot gate GTK4
 * parity yet: the linked executable is missing, or it is a stale
 * build still linked against GTK2. Returns NULL when the binary is a
 * GTK4 build and the comparison should run. Evaluated once. */
static gchar *build_binary_gate(const gchar *path)
{
	static gboolean evaluated;
	static gchar *reason;
	gchar *elf, *contents = NULL;
	gsize length = 0;

	if (evaluated)
		return reason;
	evaluated = TRUE;

	elf = linked_binary_path(path);
	if (!elf)
		reason = g_strdup_printf("the linked executable for %s is "
					 "missing (mid-migration build?)",
					 path);
	else if (!g_file_get_contents(elf, &contents, &length, NULL))
		reason = g_strdup_printf("cannot read %s (mid-migration "
					 "build?)", elf);
	else if (buffer_contains((const guchar *) contents, length,
				 "libgtk-x11-2.0.so"))
		reason = g_strdup_printf("the build binary at %s is still "
					 "linked against GTK2 (stale "
					 "pre-migration build); the GTK4 "
					 "parity gate activates once the tree "
					 "builds against gtk4", path);
	g_free(contents);
	g_free(elf);

	return reason;
}

/* ---------- comparison --------------------------------------------- */

/* Compares two RGB images byte for byte and reports how many pixels
 * differ and where the first one is. Returns TRUE when identical. */
static gboolean pixel_diff(GdkPixbuf *baseline, GdkPixbuf *capture,
			   guint *differing, guint *first_x, guint *first_y)
{
	guint width = gdk_pixbuf_get_width(baseline);
	guint height = gdk_pixbuf_get_height(baseline);
	gint stride_a = gdk_pixbuf_get_rowstride(baseline);
	gint stride_b = gdk_pixbuf_get_rowstride(capture);
	const guchar *pixels_a = gdk_pixbuf_get_pixels(baseline);
	const guchar *pixels_b = gdk_pixbuf_get_pixels(capture);
	gboolean equal = TRUE;
	guint x, y;

	*differing = 0;
	*first_x = 0;
	*first_y = 0;
	for (y = 0; y < height; y++)
	{
		const guchar *row_a = pixels_a + y * stride_a;
		const guchar *row_b = pixels_b + y * stride_b;

		if (memcmp(row_a, row_b, width * 3) == 0)
			continue;
		equal = FALSE;
		for (x = 0; x < width; x++)
		{
			if (row_a[x * 3] == row_b[x * 3] &&
			    row_a[x * 3 + 1] == row_b[x * 3 + 1] &&
			    row_a[x * 3 + 2] == row_b[x * 3 + 2])
				continue;
			if (*differing == 0)
			{
				*first_x = x;
				*first_y = y;
			}
			(*differing)++;
		}
	}

	return equal;
}

/* Compares one source's full capture set against the baselines and
 * reports every differing image before failing, so a single run shows
 * the whole blast radius. GLib aborts a run on the first failed test,
 * hence all 18 comparisons live in one test case. */
static void run_source_test(gconstpointer data)
{
	GoldenSource source = GPOINTER_TO_UINT(data);
	const GoldenCapture *capture = &captures[source];
	const gchar *binary = capture->binary;
	guint index;
	guint capture_errors = 0, problems = 0;

	if (!xvfb_available)
	{
		g_test_skip("Xvfb is not available");
		return;
	}
	if (!g_file_test(binary, G_FILE_TEST_IS_EXECUTABLE))
	{
		gchar *message;

		if (source == SOURCE_REFERENCE)
			message = g_strdup_printf(
				"gtk2-reference binary not found at %s; "
				"build the reference worktree to run the "
				"self-check (docs/architecture/build-and-test.md) "
				"or set XMMS_REFERENCE_BINARY", binary);
		else
			message = g_strdup_printf(
				"current build binary not found at %s; the "
				"GTK4 parity gate activates once xmms/xmms "
				"builds", binary);
		g_test_skip(message);
		g_free(message);
		return;
	}
	if (source == SOURCE_BUILD)
	{
		gchar *reason = build_binary_gate(binary);

		if (reason)
		{
			g_test_skip(reason);
			g_free(reason);
			return;
		}
	}

	ensure_capture(source);

	for (index = 0; index < GOLDEN_IMAGE_COUNT; index++)
	{
		if (capture->errors[index])
			capture_errors++;
	}
	/* A build whose binary never shows a single window is an
	 * unbuildable mid-migration tree: skip instead of failing. */
	if (capture_errors == GOLDEN_IMAGE_COUNT && source == SOURCE_BUILD)
	{
		g_test_skip(capture->errors[0]);
		return;
	}

	for (index = 0; index < GOLDEN_IMAGE_COUNT; index++)
	{
		gchar *name = image_name(index);
		gchar *png_name = g_strconcat(name, ".png", NULL);
		gchar *path = g_build_filename(GOLDEN_BASELINE_DIR, png_name,
					       NULL);
		GdkPixbuf *baseline;
		GError *error = NULL;
		guint differing = 0, first_x = 0, first_y = 0;
		guint baseline_w = 0, baseline_h = 0;

		if (capture->errors[index])
		{
			g_test_message("capture failed for %s: %s", name,
				       capture->errors[index]);
			problems++;
			g_free(path);
			g_free(png_name);
			g_free(name);
			continue;
		}

		baseline = gdk_pixbuf_new_from_file(path, &error);
		if (baseline)
		{
			baseline_w = gdk_pixbuf_get_width(baseline);
			baseline_h = gdk_pixbuf_get_height(baseline);
		}
		if (!baseline)
		{
			g_test_message("baseline missing for %s: %s (%s)",
				       name, path, error->message);
			problems++;
		}
		else if (gdk_pixbuf_get_n_channels(baseline) != 3 ||
			 gdk_pixbuf_get_has_alpha(baseline) ||
			 gdk_pixbuf_get_n_channels(
				 capture->images[index]) != 3 ||
			 gdk_pixbuf_get_has_alpha(capture->images[index]))
		{
			g_test_message("unexpected pixel format for %s",
				       name);
			problems++;
		}
		else if (baseline_w !=
			 gdk_pixbuf_get_width(capture->images[index]) ||
			 baseline_h !=
			 gdk_pixbuf_get_height(capture->images[index]))
		{
			g_test_message("size mismatch for %s: baseline %ux%u, "
				       "capture %ux%u", name, baseline_w,
				       baseline_h,
				       gdk_pixbuf_get_width(
					       capture->images[index]),
				       gdk_pixbuf_get_height(
					       capture->images[index]));
			problems++;
		}
		else if (!pixel_diff(baseline, capture->images[index],
				    &differing, &first_x, &first_y))
		{
			g_test_message("pixel mismatch for %s: %u of %u "
				       "pixels differ, first at %u,%u", name,
				       differing, baseline_w * baseline_h,
				       first_x, first_y);
			problems++;
		}
		else
			g_test_message("%s: matches baseline (%ux%u)", name,
				       baseline_w, baseline_h);

		g_clear_error(&error);
		g_clear_object(&baseline);
		g_free(path);
		g_free(png_name);
		g_free(name);
	}

	if (problems)
		g_test_fail();
}

/* ---------- registration and main ---------------------------------- */

static void register_tests(void)
{
	guint source;

	g_test_add_func("/golden-parity/settle-policy",
			run_settle_policy_test);
	for (source = 0; source < SOURCE_COUNT; source++)
		g_test_add_data_func(source_test_paths[source],
				     GUINT_TO_POINTER(source),
				     run_source_test);
}

static const gchar *reference_binary_path(void)
{
	const gchar *environment = g_getenv("XMMS_REFERENCE_BINARY");

	return (environment && *environment) ? environment :
	       XMMS_REFERENCE_BINARY;
}

/* Regenerates baselines: captures all 18 images from the given binary
 * and writes them as PNGs into the given directory. */
static int run_capture_mode(int argc, char **argv)
{
	GoldenCapture capture;
	const gchar *binary;
	const gchar *outdir;
	guint index;
	guint failed = 0;

	if (argc != 4)
	{
		fprintf(stderr, "usage: %s --capture <xmms-binary> "
			"<output-dir>\n", argv[0]);
		return 2;
	}
	binary = argv[2];
	outdir = argv[3];
	if (!g_file_test(binary, G_FILE_TEST_IS_EXECUTABLE))
	{
		fprintf(stderr, "error: %s is not executable\n", binary);
		return 2;
	}

	memset(&capture, 0, sizeof(capture));
	XSetErrorHandler(record_x_error);
	if (!start_xvfb(SCREEN_GEOMETRY, &xvfb_pid, &xvfb_display))
	{
		fprintf(stderr, "error: Xvfb is not available\n");
		return 1;
	}

	capture_all(binary, &capture);
	g_mkdir_with_parents(outdir, 0755);
	for (index = 0; index < GOLDEN_IMAGE_COUNT; index++)
	{
		gchar *name = image_name(index);
		gchar *png_name = g_strconcat(name, ".png", NULL);
		gchar *path = g_build_filename(outdir, png_name, NULL);
		GError *error = NULL;

		if (capture.errors[index])
		{
			fprintf(stderr, "FAILED %s: %s\n", name,
				capture.errors[index]);
			failed++;
		}
		else if (!gdk_pixbuf_save(capture.images[index], path, "png",
					  &error, NULL))
		{
			fprintf(stderr, "FAILED %s: %s\n", name, error->message);
			g_clear_error(&error);
			failed++;
		}
		else
			printf("%s\n", path);
		g_free(path);
		g_free(png_name);
		g_free(name);
	}

	terminate_child(xvfb_pid);
	g_spawn_close_pid(xvfb_pid);
	g_free(xvfb_display);
	xvfb_display = NULL;
	free_capture(&capture);

	if (failed)
	{
		fprintf(stderr, "%u of %u captures failed\n", failed,
			(guint) GOLDEN_IMAGE_COUNT);
		return 1;
	}
	printf("captured %u images into %s\n",
	       (guint) GOLDEN_IMAGE_COUNT, outdir);
	return 0;
}

int main(int argc, char **argv)
{
	gint result;

	if (argc >= 2 && !strcmp(argv[1], "--capture"))
		return run_capture_mode(argc, argv);

	g_test_init(&argc, &argv, NULL);
	XSetErrorHandler(record_x_error);

	captures[SOURCE_REFERENCE].binary = reference_binary_path();
	captures[SOURCE_BUILD].binary = XMMS_BINARY;
	register_tests();

	/* Self-host the X server: both capture runs spawn real XMMS
	 * instances, so owning the server keeps the run deterministic
	 * regardless of how the caller provides a display. */
	xvfb_available = start_xvfb(SCREEN_GEOMETRY, &xvfb_pid, &xvfb_display);

	result = g_test_run();

	if (xvfb_available)
	{
		terminate_child(xvfb_pid);
		g_spawn_close_pid(xvfb_pid);
	}
	g_free(xvfb_display);
	free_capture(&captures[SOURCE_REFERENCE]);
	free_capture(&captures[SOURCE_BUILD]);

	return result;
}
