/* Holds a playlist editor bottom button under XTest, asserts the skinned
 * popup tracks the pointer and applies the highlighted action, with and
 * without a window manager imposing placement policy (see mini-wm.c).
 */
#include <X11/Xlib.h>
#include <X11/Xatom.h>
#include <X11/Xutil.h>
#include <X11/extensions/XTest.h>
#include <glib.h>
#include <glib/gstdio.h>
#include <fcntl.h>
#include <signal.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

#ifndef XMMS_BINARY
#define XMMS_BINARY "../xmms/xmms"
#endif
#ifndef MINI_WM_BINARY
#define MINI_WM_BINARY "./mini-wm"
#endif

#define WINDOW_WAIT_ATTEMPTS 250
#define WINDOW_WAIT_DELAY_US 20000
#define POPUP_WAIT_ATTEMPTS 100
#define SETTLE_ATTEMPTS 40

#define PLAYLIST_ENTRIES 40

/* SUB button logical region: x [41,66), y [H-29,H-11); popup: 25 wide,
 * 4 items * 18 px tall, placed at (xpos + 41 - 1, ypos + H - 4*18 - 11 - 1). */
#define SUB_POPUP_ITEMS 4
#define SUB_POPUP_WIDTH 25
#define SUB_POPUP_HEIGHT (SUB_POPUP_ITEMS * 18)
#define SUB_BUTTON_LOGICAL_X 53
#define SUB_ITEM1_LOGICAL_Y 27

#define HIGHLIGHT_DIFF_THRESHOLD 50
#define PLAYLIST_CLEAR_DIFF_THRESHOLD 500

#define CONFIG \
	"[xmms]\n" \
	"player_x=20\n" \
	"player_y=20\n" \
	"playlist_x=20\n" \
	"playlist_y=252\n" \
	"playlist_width=300\n" \
	"playlist_height=232\n" \
	"playlist_visible=TRUE\n" \
	"equalizer_visible=FALSE\n" \
	"skin_autoscale=FALSE\n"

static gint unexpected_x_error;
static gint child_log_fd = -1;

static int record_x_error(Display *display, XErrorEvent *event)
{
	(void) display;
	if (event->error_code != BadWindow)
		unexpected_x_error = event->error_code;

	return 0;
}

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

static Window wait_for_window(Display *display, const gchar *title)
{
	Window window = None;
	guint attempt;

	for (attempt = 0; attempt < WINDOW_WAIT_ATTEMPTS; attempt++)
	{
		window = find_mapped_window(display,
					    DefaultRootWindow(display),
					    title);
		if (window != None)
			break;
		g_usleep(WINDOW_WAIT_DELAY_US);
	}

	return window;
}

static void terminate_child(GPid child)
{
	gint status = 0;
	guint attempt;

	kill(child, SIGTERM);
	for (attempt = 0; attempt < WINDOW_WAIT_ATTEMPTS; attempt++)
	{
		if (waitpid(child, &status, WNOHANG) == child)
			break;
		g_usleep(WINDOW_WAIT_DELAY_US);
	}
	if (waitpid(child, &status, WNOHANG) != child)
	{
		kill(child, SIGKILL);
		waitpid(child, &status, 0);
	}
	g_spawn_close_pid(child);
}

static gboolean child_alive(GPid child)
{
	gint status = 0;

	return waitpid(child, &status, WNOHANG) == 0;
}

static void x11_displayfd_child_setup(gpointer data)
{
	dup2(GPOINTER_TO_INT(data), 3);
	if (child_log_fd >= 0)
	{
		dup2(child_log_fd, 1);
		dup2(child_log_fd, 2);
	}
}

static void child_stdio_setup(gpointer data)
{
	if (child_log_fd >= 0)
	{
		dup2(child_log_fd, 1);
		dup2(child_log_fd, 2);
	}
}

static gboolean start_xvfb(const gchar *geometry, GPid *xvfb_pid,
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
	child_log_fd = -1;
	if (!g_spawn_async(NULL, arguments, NULL,
			   G_SPAWN_DO_NOT_REAP_CHILD | G_SPAWN_SEARCH_PATH,
			   x11_displayfd_child_setup,
			   GINT_TO_POINTER(fds[1]), xvfb_pid, &error))
	{
		g_error_free(error);
		close(fds[0]);
		close(fds[1]);
		return FALSE;
	}
	close(fds[1]);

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
		terminate_child(*xvfb_pid);
		return FALSE;
	}
	buffer[length] = '\0';
	*display_name = g_strdup_printf(":%s", buffer);
	return TRUE;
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

static void write_config(const gchar *home, const gchar *content)
{
	gchar *directory = g_build_filename(home, ".xmms", NULL);
	gchar *filename = g_build_filename(directory, "config", NULL);
	GError *error = NULL;
	gboolean written;

	g_mkdir_with_parents(directory, 0700);
	written = g_file_set_contents(filename, content, -1, &error);
	g_assert_true(written);
	if (error)
		g_error_free(error);

	g_free(filename);
	g_free(directory);
}

static void write_playlist(const gchar *home, gint count)
{
	gchar *directory = g_build_filename(home, ".xmms", NULL);
	gchar *filename = g_build_filename(directory, "xmms.m3u", NULL);
	GString *content;
	GError *error = NULL;
	gboolean written;
	gint i;

	g_mkdir_with_parents(directory, 0700);
	content = g_string_new("");
	for (i = 0; i < count; i++)
		g_string_append_printf(content,
				       "/tmp/xmms-wheel-entry-%02d.mp3\n", i);
	written = g_file_set_contents(filename, content->str, -1, &error);
	g_assert_true(written);
	if (error)
		g_error_free(error);

	g_string_free(content, TRUE);
	g_free(filename);
	g_free(directory);
}

static void spawn_on_display(const gchar *display_name,
			     const gchar *const *arguments,
			     const gchar *env1_name, const gchar *env1_value,
			     const gchar *env2_name, const gchar *env2_value,
			     const gchar *log_path, GPid *child_out)
{
	gchar **environment;
	GError *error = NULL;

	if (log_path)
		child_log_fd = open(log_path, O_WRONLY | O_CREAT | O_APPEND,
				    0600);
	else
		child_log_fd = -1;
	environment = g_get_environ();
	environment = g_environ_setenv(environment, "DISPLAY", display_name,
				       TRUE);
	if (env1_name)
		environment = g_environ_setenv(environment, env1_name,
					       env1_value, TRUE);
	if (env2_name)
		environment = g_environ_setenv(environment, env2_name,
					       env2_value, TRUE);
	g_assert_true(g_spawn_async(NULL, (gchar **) arguments, environment,
				    G_SPAWN_DO_NOT_REAP_CHILD,
				    child_stdio_setup, NULL,
				    child_out, &error));
	g_assert_no_error(error);
	g_strfreev(environment);
	if (child_log_fd >= 0)
		close(child_log_fd);
	child_log_fd = -1;
}

static gboolean launch_mini_wm(const gchar *display_name,
			       const gchar *runtime_directory, GPid *wm_pid)
{
	const gchar *arguments[] = { MINI_WM_BINARY, NULL };
	gchar *log_path;
	gboolean alive;

	log_path = g_build_filename(runtime_directory, "mini-wm.log", NULL);
	spawn_on_display(display_name, arguments, NULL, NULL, NULL, NULL,
			 log_path, wm_pid);
	g_free(log_path);
	g_usleep(200000);
	alive = child_alive(*wm_pid);
	if (!alive)
		g_test_message("mini-wm exited immediately");
	return alive;
}

static gboolean launch_xmms(const gchar *display_name,
			    const gchar *runtime_directory,
			    const gchar *xmms_log, GPid *child_out,
			    Window *playlist_out)
{
	const gchar *arguments[] = { XMMS_BINARY, NULL };
	GPid child = 0;
	Display *display;
	Window playlist_window;

	write_config(runtime_directory, CONFIG);
	write_playlist(runtime_directory, PLAYLIST_ENTRIES);

	spawn_on_display(display_name, arguments, "HOME", runtime_directory,
			 "TMPDIR", runtime_directory, xmms_log, &child);

	display = XOpenDisplay(display_name);
	g_assert_nonnull(display);
	XSetErrorHandler(record_x_error);

	playlist_window = wait_for_window(display, "XMMS Playlist");
	if (playlist_window == None)
	{
		g_test_message("xmms playlist window never appeared");
		*child_out = child;
		*playlist_out = None;
		return FALSE;
	}
	g_usleep(500000);

	*child_out = child;
	*playlist_out = playlist_window;
	return TRUE;
}

static void dump_log_tail(const gchar *path, const gchar *label)
{
	gchar *content = NULL;
	gsize length = 0;
	gsize start = 0;
	gint newlines = 0;
	gsize i;

	if (!g_file_test(path, G_FILE_TEST_EXISTS) ||
	    !g_file_get_contents(path, &content, &length, NULL))
	{
		g_test_message("%s log: unreadable", label);
		return;
	}
	for (i = length; i > 0 && newlines <= 40; i--)
	{
		if (content[i - 1] == '\n')
		{
			start = i;
			newlines++;
		}
	}
	g_test_message("%s log tail:\n%s", label, content + start);
	g_free(content);
}

static Display *open_input_display(const gchar *display_name)
{
	Display *display;

	display = XOpenDisplay(display_name);
	g_assert_nonnull(display);
	XSetErrorHandler(record_x_error);
	return display;
}

static void root_children(Display *display, Window **children_out,
			  guint *count_out)
{
	Window root, parent;

	g_assert_true(XQueryTree(display, DefaultRootWindow(display),
				 &root, &parent, children_out, count_out));
}

static gboolean window_in_set(Window *set, guint count, Window window)
{
	guint i;

	for (i = 0; i < count; i++)
		if (set[i] == window)
			return TRUE;
	return FALSE;
}

/* New viewable window of the expected size, mapped since the baseline
 * snapshot was taken. */
static Window find_new_popup(Display *display, Window *before,
			     guint before_count, gint width, gint height)
{
	Window *after = NULL;
	guint after_count = 0;
	Window match = None;
	guint i;

	root_children(display, &after, &after_count);
	for (i = 0; i < after_count && match == None; i++)
	{
		XWindowAttributes attributes;

		if (window_in_set(before, before_count, after[i]))
			continue;
		if (!XGetWindowAttributes(display, after[i], &attributes))
			continue;
		if (attributes.map_state != IsViewable)
			continue;
		if (abs(attributes.width - width) > 2 ||
		    abs(attributes.height - height) > 2)
			continue;
		match = after[i];
	}
	if (after)
		XFree(after);
	return match;
}

static Window wait_for_popup(Display *display, Window *before,
			     guint before_count)
{
	Window popup = None;
	guint attempt;

	for (attempt = 0; attempt < POPUP_WAIT_ATTEMPTS; attempt++)
	{
		popup = find_new_popup(display, before, before_count,
				       SUB_POPUP_WIDTH, SUB_POPUP_HEIGHT);
		if (popup != None)
			break;
		g_usleep(WINDOW_WAIT_DELAY_US);
	}
	return popup;
}

static gboolean popup_gone(Display *display, Window *before,
			   guint before_count)
{
	Window *after = NULL;
	guint after_count = 0;
	gboolean gone = TRUE;
	guint i;

	root_children(display, &after, &after_count);
	for (i = 0; i < after_count; i++)
	{
		XWindowAttributes attributes;

		if (window_in_set(before, before_count, after[i]))
			continue;
		if (XGetWindowAttributes(display, after[i], &attributes) &&
		    attributes.map_state != IsUnmapped)
			gone = FALSE;
	}
	if (after)
		XFree(after);
	return gone;
}

static void popup_root_origin(Display *display, Window popup, gint *x,
			      gint *y)
{
	Window child;

	if (!XTranslateCoordinates(display, popup,
				   DefaultRootWindow(display), 0, 0,
				   x, y, &child))
		*x = *y = -1;
}

static XImage *grab_window(Display *display, Window window)
{
	XWindowAttributes attributes;
	gboolean ok;
	XImage *image;

	ok = XGetWindowAttributes(display, window, &attributes);
	g_assert_true(ok);
	image = XGetImage(display, window, 0, 0, attributes.width,
			  attributes.height, AllPlanes, ZPixmap);
	g_assert_nonnull(image);
	return image;
}

static glong count_pixel_diffs(XImage *a, XImage *b)
{
	glong differing = 0;
	gint x, y;

	for (y = 0; y < a->height && y < b->height; y++)
		for (x = 0; x < a->width && x < b->width; x++)
			if (XGetPixel(a, x, y) != XGetPixel(b, x, y))
				differing++;

	return differing;
}

static void wait_for_stable_frame(Display *display, Window window,
				  XImage **image_out)
{
	XImage *previous, *current;
	gint stable_reads = 0;
	gint attempt;

	previous = grab_window(display, window);
	for (attempt = 0; attempt < SETTLE_ATTEMPTS; attempt++)
	{
		g_usleep(WINDOW_WAIT_DELAY_US);
		current = grab_window(display, window);
		if (count_pixel_diffs(previous, current) == 0)
		{
			stable_reads++;
			XDestroyImage(previous);
			previous = current;
			if (stable_reads >= 2)
				break;
		}
		else
		{
			stable_reads = 0;
			XDestroyImage(previous);
			previous = current;
		}
	}
	*image_out = previous;
}

static void fake_pointer(Display *display, gint x, gint y)
{
	XTestFakeMotionEvent(display, -1, x, y, CurrentTime);
	XFlush(display);
}

static void fake_button(Display *display, guint button, gboolean press)
{
	XTestFakeButtonEvent(display, button, press, CurrentTime);
	XFlush(display);
}

/* Full interaction: hold the SUB button, watch the popup appear at the
 * requested spot, drag the highlight to an item, release, and verify the
 * action ran (the playlist empties). Measurements are collected so one
 * run reports the complete picture instead of bailing at the first
 * broken step. */
static void run_popup_interaction(const gchar *test_label,
				  gboolean with_window_manager)
{
	GPid xvfb_pid = 0, wm_pid = 0, child = 0;
	gchar *display_name = NULL, *runtime_directory = NULL;
	gchar *xmms_log = NULL;
	Display *display;
	Window playlist_window, popup = None;
	Window *before = NULL;
	guint before_count = 0;
	guint gone_wait = 0;
	XWindowAttributes playlist_attributes;
	XImage *playlist_baseline = NULL, *playlist_after = NULL;
	XImage *popup_initial = NULL, *popup_moved = NULL;
	gint playlist_h = 0;
	gint wx = 0, wy = 0;
	gint expect_x, expect_y, button_x, button_y;
	gint popup_x = -1, popup_y = -1;
	glong highlight_diffs = -1, clear_diffs = -1;
	gboolean failed = FALSE;
	GError *error = NULL;

	if (!start_xvfb("1280x1024x24", &xvfb_pid, &display_name))
	{
		g_test_skip("Xvfb is not available");
		return;
	}

	runtime_directory = g_dir_make_tmp("xmms-popup-interaction-XXXXXX",
					   &error);
	g_assert_no_error(error);
	g_assert_nonnull(runtime_directory);
	xmms_log = g_build_filename(runtime_directory, "xmms.log", NULL);

	if (with_window_manager)
	{
		if (!launch_mini_wm(display_name, runtime_directory,
				    &wm_pid))
		{
			failed = TRUE;
			goto cleanup;
		}
	}

	launch_xmms(display_name, runtime_directory, xmms_log, &child,
		    &playlist_window);
	if (playlist_window == None)
	{
		g_test_message("%s: FAIL xmms playlist window never appeared",
			       test_label);
		failed = TRUE;
		dump_log_tail(xmms_log, test_label);
		goto cleanup;
	}
	display = open_input_display(display_name);
	g_assert_cmpint(unexpected_x_error, ==, 0);

	wait_for_stable_frame(display, playlist_window, &playlist_baseline);
	g_assert_true(XGetWindowAttributes(display, playlist_window,
					   &playlist_attributes));
	playlist_h = playlist_attributes.height;
	popup_root_origin(display, playlist_window, &wx, &wy);

	/* Button centre and popup target, per playlistwin_press(). */
	button_x = wx + SUB_BUTTON_LOGICAL_X;
	button_y = wy + playlist_h - 20;
	expect_x = wx + 40;
	expect_y = wy + (playlist_h - SUB_POPUP_HEIGHT - 11) - 1;

	root_children(display, &before, &before_count);

	fake_pointer(display, button_x, button_y);
	fake_button(display, Button1, TRUE);
	g_test_message("%s: holding SUB at %d,%d", test_label, button_x,
		       button_y);

	popup = wait_for_popup(display, before, before_count);
	g_test_message("%s: popup window 0x%lx", test_label,
		       (unsigned long) popup);
	if (popup == None)
	{
		g_test_message("%s: FAIL popup did not appear", test_label);
		failed = TRUE;
	}

	if (popup != None)
	{
		/* Settle the map dance, then verify placement. */
		wait_for_stable_frame(display, popup, &popup_initial);
		popup_root_origin(display, popup, &popup_x, &popup_y);
		g_test_message("%s: popup origin %d,%d (expected %d,%d)",
			       test_label, popup_x, popup_y, expect_x,
			       expect_y);
		if (abs(popup_x - expect_x) > 2 || abs(popup_y - expect_y) > 2)
		{
			g_test_message("%s: FAIL popup placement off",
				       test_label);
			failed = TRUE;
		}

		/* Drag the highlight to the second item. */
		fake_pointer(display, popup_x + 12,
			     popup_y + SUB_ITEM1_LOGICAL_Y);
		wait_for_stable_frame(display, popup, &popup_moved);
		highlight_diffs = count_pixel_diffs(popup_initial,
						    popup_moved);
		g_test_message("%s: highlight tracking diff: %ld",
			       test_label, highlight_diffs);
		if (highlight_diffs <= HIGHLIGHT_DIFF_THRESHOLD)
		{
			g_test_message("%s: FAIL highlight does not track",
				       test_label);
			failed = TRUE;
		}
	}

	/* Release on the item: SUB_ALL clears the playlist. */
	fake_button(display, Button1, FALSE);

	{
		guint attempt;

		for (attempt = 0; attempt < POPUP_WAIT_ATTEMPTS; attempt++)
		{
			if (popup_gone(display, before, before_count))
				break;
			g_usleep(WINDOW_WAIT_DELAY_US);
		}
		gone_wait = attempt;
		g_test_message("%s: popup gone after release: %s", test_label,
			       attempt < POPUP_WAIT_ATTEMPTS ? "yes" : "NO");
		if (attempt >= POPUP_WAIT_ATTEMPTS)
		{
			g_test_message("%s: FAIL popup stuck after release",
				       test_label);
			failed = TRUE;
		}
	}

	if (popup != None)
	{
		wait_for_stable_frame(display, playlist_window,
				      &playlist_after);
		clear_diffs = count_pixel_diffs(playlist_baseline,
						playlist_after);
		g_test_message("%s: playlist clear diff: %ld", test_label,
			       clear_diffs);
		if (clear_diffs <= PLAYLIST_CLEAR_DIFF_THRESHOLD)
		{
			g_test_message("%s: FAIL popup action not applied",
				       test_label);
			failed = TRUE;
		}
	}

	g_test_message("%s: xmms alive at end: %s", test_label,
		       child_alive(child) ? "yes" : "NO");
	if (!child_alive(child))
	{
		g_test_message("%s: FAIL xmms died during interaction",
			       test_label);
		failed = TRUE;
	}

	dump_log_tail(xmms_log, test_label);

	g_assert_cmpint(unexpected_x_error, ==, 0);
	g_assert_false(failed);

cleanup:
	if (popup_initial)
		XDestroyImage(popup_initial);
	if (popup_moved)
		XDestroyImage(popup_moved);
	if (playlist_baseline)
		XDestroyImage(playlist_baseline);
	if (playlist_after)
		XDestroyImage(playlist_after);
	if (before)
		XFree(before);
	if (child)
		terminate_child(child);
	if (display)
		XCloseDisplay(display);
	remove_tree(runtime_directory);
	g_free(runtime_directory);
	g_free(xmms_log);
	if (wm_pid)
		terminate_child(wm_pid);
	terminate_child(xvfb_pid);
	g_free(display_name);
}

static void test_popup_interaction_with_wm(void)
{
	run_popup_interaction("wm", TRUE);
}

static void test_popup_interaction_wm_less(void)
{
	run_popup_interaction("wm-less", FALSE);
}

int main(int argc, char **argv)
{
	setlinebuf(stdout);
	g_test_init(&argc, &argv, NULL);

	g_test_add_func("/popup-interaction/highlight-and-select-with-wm",
			test_popup_interaction_with_wm);
	g_test_add_func("/popup-interaction/highlight-and-select-wm-less",
			test_popup_interaction_wm_less);

	return g_test_run();
}
