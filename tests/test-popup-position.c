#include <gtk/gtk.h>
#include <gdk/x11/gdkx.h>
#include <X11/Xlib.h>

#include "../xmms/widget.h"
#include "../xmms/util.h"

static void surface_root_geometry(GtkWidget * widget, gint * x, gint * y,
				  guint * width, guint * height)
{
	GdkSurface *surface;
	GdkDisplay *display;
	Window root, child;
	int ox = 0, oy = 0, wx = 0, wy = 0;
	unsigned int border = 0, depth = 0;

	*x = *y = -1;
	*width = *height = 0;
	surface = gtk_native_get_surface(GTK_NATIVE(widget));
	if (!surface)
		return;
	display = gdk_surface_get_display(surface);
	if (!XTranslateCoordinates(GDK_DISPLAY_XDISPLAY(display),
				   GDK_SURFACE_XID(surface),
				   gdk_x11_display_get_xrootwindow(display),
				   0, 0, &ox, &oy, &child))
		return;
	*x = ox;
	*y = oy;
	XGetGeometry(GDK_DISPLAY_XDISPLAY(display), GDK_SURFACE_XID(surface),
		     &root, &wx, &wy, width, height, &border, &depth);
}

static void pump(void)
{
	gint i;

	for (i = 0; i < 50; i++)
	{
		g_usleep(2000);
		while (g_main_context_iteration(NULL, FALSE))
			;
	}
}

static GtkWidget *find_popover(GtkWidget * window)
{
	GtkWidget *child;

	for (child = gtk_widget_get_first_child(window); child;
	     child = gtk_widget_get_next_sibling(child))
		if (GTK_IS_POPOVER(child))
			return child;
	return NULL;
}

static void test_popup_window_uses_requested_coordinates(void)
{
	GtkWidget *popup;
	gint x = -1;
	gint y = -1;
	guint width = 0;
	guint height = 0;

	popup = gtk_window_new();
	gtk_window_set_decorated(GTK_WINDOW(popup), FALSE);
	gtk_window_set_default_size(GTK_WINDOW(popup), 25, 54);
	gtk_widget_realize(popup);

	util_move_popup_window(popup, 300, 250);
	gtk_widget_show(popup);
	while (!gtk_widget_get_mapped(popup))
		g_main_context_iteration(NULL, TRUE);

	surface_root_geometry(popup, &x, &y, &width, &height);
	g_test_message("popup origin: %d,%d (%ux%u)", x, y, width, height);
	g_assert_cmpint(x, ==, 300);
	g_assert_cmpint(y, ==, 250);

	gtk_window_destroy(GTK_WINDOW(popup));
}

static void test_popup_uses_requested_coordinates(void)
{
	GtkWidget *window;
	GtkWidget *popover;
	GMenu *menu;
	gint x = -1;
	gint y = -1;
	guint width = 0;
	guint height = 0;

	window = gtk_window_new();
	gtk_window_set_default_size(GTK_WINDOW(window), 275, 116);
	gtk_widget_show(window);
	while (!gtk_widget_get_mapped(window))
		g_main_context_iteration(NULL, TRUE);

	menu = g_menu_new();
	g_menu_append(menu, "Test item", "pp.test");

	util_menu_popup(menu, 300, 250);
	pump();

	popover = find_popover(window);
	g_assert_nonnull(popover);
	g_assert_true(gtk_widget_get_mapped(popover));

	surface_root_geometry(popover, &x, &y, &width, &height);
	g_test_message("popover: %d,%d %ux%u", x, y, width, height);
	g_assert_cmpint(300, >=, x - 8);
	g_assert_cmpint(300, <=, x + (gint) width + 8);
	g_assert_cmpint(250, >=, y - 8);
	g_assert_cmpint(250, <=, y + (gint) height + 8);

	gtk_popover_popdown(GTK_POPOVER(popover));
	gtk_widget_unparent(popover);
	gtk_window_destroy(GTK_WINDOW(window));
	g_object_unref(menu);
}

int main(int argc, char **argv)
{
	g_setenv("GDK_BACKEND", "x11", TRUE);
	gtk_init();
	g_test_init(&argc, &argv, NULL);

	g_test_add_func("/popup-position/popup-window-uses-requested-coordinates",
			test_popup_window_uses_requested_coordinates);
	g_test_add_func("/popup-position/uses-requested-coordinates",
			test_popup_uses_requested_coordinates);

	return g_test_run();
}
