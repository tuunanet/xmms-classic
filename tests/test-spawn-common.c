/* Shared spawn/scaffold helpers for the integration tests that launch
 * the real xmms binary on a throwaway Xvfb display. */
#include "test-spawn-common.h"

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

gint test_unexpected_x_error = 0;
static gint child_log_fd = -1;

int test_record_x_error(Display *display, XErrorEvent *event)
{
	(void) display;
	if (event->error_code != BadWindow)
		test_unexpected_x_error = event->error_code;

	return 0;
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

gboolean test_start_xvfb(const gchar *geometry, GPid *xvfb_pid,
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
		test_terminate_child(*xvfb_pid);
		return FALSE;
	}
	buffer[length] = '\0';
	*display_name = g_strdup_printf(":%s", buffer);
	return TRUE;
}

void test_spawn_on_display(const gchar *display_name,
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
	environment = g_environ_unsetenv(environment, "XDG_CURRENT_DESKTOP");
	environment = g_environ_setenv(environment, "GTK_USE_PORTAL", "0",
				       TRUE);
	/* Xvfb has no usable Vulkan device; the GSK Vulkan renderer loses
	 * the device and GDK aborts when a window is torn down mid-present.
	 * The Cairo renderer is pure software and stable there. */
	environment = g_environ_setenv(environment, "GSK_RENDERER", "cairo",
				       TRUE);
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

gboolean test_launch_mini_wm(const gchar *display_name,
			     const gchar *runtime_directory, GPid *wm_pid)
{
#ifdef MINI_WM_BINARY
	const gchar *arguments[] = { MINI_WM_BINARY, NULL };
#else
	const gchar *arguments[] = { "./mini-wm", NULL };
#endif
	gchar *log_path;
	gboolean alive;

	log_path = g_build_filename(runtime_directory, "mini-wm.log", NULL);
	test_spawn_on_display(display_name, arguments, NULL, NULL, NULL,
			      NULL, log_path, wm_pid);
	g_free(log_path);
	g_usleep(200000);
	alive = test_child_alive(*wm_pid);
	if (!alive)
		g_test_message("mini-wm exited immediately");
	return alive;
}

void test_terminate_child(GPid child)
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

gboolean test_child_alive(GPid child)
{
	gint status = 0;

	return waitpid(child, &status, WNOHANG) == 0;
}

void test_remove_tree(const gchar *path)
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
			test_remove_tree(child);
		else
			g_remove(child);
		g_free(child);
	}
	g_dir_close(directory);
	g_rmdir(path);
}

void test_write_config(const gchar *home, const gchar *content)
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

void test_write_playlist(const gchar *home, gint count)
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

Window test_find_mapped_window(Display *display, Window window,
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
		match = test_find_mapped_window(display, children[i], title);
	if (children)
		XFree(children);

	return match;
}

Window test_wait_for_window(Display *display, const gchar *title)
{
	Window window = None;
	guint attempt;

	for (attempt = 0; attempt < WINDOW_WAIT_ATTEMPTS; attempt++)
	{
		window = test_find_mapped_window(display,
						 DefaultRootWindow(display),
						 title);
		if (window != None)
			break;
		g_usleep(WINDOW_WAIT_DELAY_US);
	}

	return window;
}

XImage *test_grab_window(Display *display, Window window)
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

glong test_count_pixel_diffs(XImage *a, XImage *b)
{
	glong differing = 0;
	gint x, y;

	for (y = 0; y < a->height && y < b->height; y++)
		for (x = 0; x < a->width && x < b->width; x++)
			if (XGetPixel(a, x, y) != XGetPixel(b, x, y))
				differing++;

	return differing;
}

void test_wait_for_stable_frame(Display *display, Window window,
				XImage **image_out)
{
	XImage *previous, *current;
	gint stable_reads = 0;
	gint attempt;

	previous = test_grab_window(display, window);
	for (attempt = 0; attempt < SETTLE_ATTEMPTS_FALLBACK; attempt++)
	{
		g_usleep(WINDOW_WAIT_DELAY_US);
		current = test_grab_window(display, window);
		if (test_count_pixel_diffs(previous, current) == 0)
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

void test_dump_log_tail(const gchar *path, const gchar *label)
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

void test_fake_pointer(Display *display, gint x, gint y)
{
	XTestFakeMotionEvent(display, -1, x, y, CurrentTime);
	XFlush(display);
}

void test_fake_button(Display *display, guint button, gboolean press)
{
	XTestFakeButtonEvent(display, button, press, CurrentTime);
	XFlush(display);
}
