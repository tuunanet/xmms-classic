/* Spawn helpers for tests that launch xmms on a throwaway Xvfb. */
#include <X11/Xlib.h>
#include <X11/Xatom.h>
#include <X11/Xutil.h>
#include <glib.h>

#ifndef XMMS_TEST_SPAWN_COMMON_H
#define XMMS_TEST_SPAWN_COMMON_H

#define WINDOW_WAIT_ATTEMPTS 250
#define WINDOW_WAIT_DELAY_US 20000
#define SETTLE_ATTEMPTS_FALLBACK 40

extern gint test_unexpected_x_error;

int test_record_x_error(Display *display, XErrorEvent *event);
gboolean test_start_xvfb(const gchar *geometry, GPid *xvfb_pid,
			 gchar **display_name);
void test_spawn_on_display(const gchar *display_name,
			   const gchar *const *arguments,
			   const gchar *env1_name, const gchar *env1_value,
			   const gchar *env2_name, const gchar *env2_value,
			   const gchar *log_path, GPid *child_out);
gboolean test_launch_mini_wm(const gchar *display_name,
			     const gchar *runtime_directory, GPid *wm_pid);
void test_terminate_child(GPid child);
gboolean test_child_alive(GPid child);
void test_remove_tree(const gchar *path);
void test_write_config(const gchar *home, const gchar *content);
void test_write_playlist(const gchar *home, gint count);
Window test_find_mapped_window(Display *display, Window window,
			       const gchar *title);
Window test_wait_for_window(Display *display, const gchar *title);
XImage *test_grab_window(Display *display, Window window);
glong test_count_pixel_diffs(XImage *a, XImage *b);
void test_wait_for_stable_frame(Display *display, Window window,
				XImage **image_out);
void test_dump_log_tail(const gchar *path, const gchar *label);

void test_fake_pointer(Display *display, gint x, gint y);
void test_fake_button(Display *display, guint button, gboolean press);

#endif
