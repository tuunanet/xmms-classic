/* Menu popups (xmms-gtk4-nt4): util_menu_popup() is the GTK4
 * replacement for gtk_item_factory_popup() - a GMenu shown as a
 * GtkPopoverMenu parented on the window the menu was opened from.
 *
 * The three things the old helper promised and this one has to keep:
 * the menu opens, it opens at the requested root coordinates, and it
 * stays on the screen. The fourth - an item activates its action -
 * only exists because the popover resolves action names through the
 * window it is parented on, which util_menu_set_action_group() sets up
 * on every pop. */

#include <gtk/gtk.h>
/* widget.h uses X11's Atom and GDK's X11 backend types, exactly as
 * xmms.h includes them before it. */
#include <gdk/x11/gdkx.h>
#include <X11/Xlib.h>

#include "../xmms/widget.h"
#include "../xmms/util.h"

static GtkWidget *test_window = NULL;
static gint screen_width, screen_height;

static void pump(void)
{
	gint i;

	/* The popover is laid out on the frame clock, so give it a few
	 * frames rather than spinning the context once. */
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

/* A popover menu item is a GtkModelButton wired to its
 * GtkMenuTrackerItem, not an actionable widget: clicking it runs the
 * tracker, which activates the action through the muxer built from the
 * popover's ancestors - the window util_menu_set_action_group() put the
 * group on. GtkModelButton is private, so the item is found through its
 * label. */
static GtkWidget *find_labeled_item(GtkWidget * widget, const gchar * label)
{
	GtkWidget *child, *found;

	if (GTK_IS_LABEL(widget))
	{
		const gchar *text = gtk_label_get_text(GTK_LABEL(widget));

		if (text && !strcmp(text, label))
			return gtk_widget_get_parent(widget);
	}
	for (child = gtk_widget_get_first_child(widget); child;
	     child = gtk_widget_get_next_sibling(child))
	{
		found = find_labeled_item(child, label);
		if (found)
			return found;
	}
	return NULL;
}

static void assert_on_screen(GtkWidget * popover, const gchar * what)
{
	GtkAllocation allocation;

	gtk_widget_get_allocation(popover, &allocation);
	g_test_message("%s: %d,%d %dx%d (screen %dx%d)", what,
		       allocation.x, allocation.y, allocation.width,
		       allocation.height, screen_width, screen_height);
	/* GtkPopover flips and clamps itself to the screen, with a few
	 * pixels of shadow tolerance - the clamp util_menu_position()
	 * did by hand in GTK2. */
	g_assert_cmpint(allocation.x, >=, -8);
	g_assert_cmpint(allocation.y, >=, -8);
	g_assert_cmpint(allocation.x + allocation.width, <=, screen_width + 8);
	g_assert_cmpint(allocation.y + allocation.height, <=, screen_height + 8);
}

static void test_popup_at_requested_point(void)
{
	GtkWidget *popover;
	GMenu *menu;
	GdkRectangle pointing;
	gint wx, wy;

	menu = g_menu_new();
	g_menu_append(menu, _("Test item"), "mw.test");

	widget_surface_root_origin(test_window, &wx, &wy);
	util_menu_popup(menu, wx + 60, wy + 40);
	pump();

	popover = find_popover(test_window);
	g_assert_nonnull(popover);
	g_assert_true(gtk_widget_get_mapped(popover));

	gtk_popover_get_pointing_to(GTK_POPOVER(popover), &pointing);
	g_assert_cmpint(pointing.x, ==, 60);
	g_assert_cmpint(pointing.y, ==, 40);
	assert_on_screen(popover, "at requested point");

	gtk_popover_popdown(GTK_POPOVER(popover));
	g_object_unref(menu);
}

static void test_popup_stays_on_screen(void)
{
	GtkWidget *popover;
	GMenu *menu;

	menu = g_menu_new();
	g_menu_append(menu, _("Test item"), "mw.test");

	/* The far corner: GTK2's util_menu_position() clamped the menu * into the screen from here, and so must the popover. */
	util_menu_popup(menu, screen_width - 2, screen_height - 2);
	pump();

	popover = find_popover(test_window);
	g_assert_nonnull(popover);
	g_assert_true(gtk_widget_get_mapped(popover));
	assert_on_screen(popover, "at the screen corner");

	gtk_popover_popdown(GTK_POPOVER(popover));
	g_object_unref(menu);
}

static gint activated = 0;

static void on_test_action(GSimpleAction * action, GVariant * parameter,
			   gpointer data)
{
	activated++;
}

static void test_item_activates_its_action(void)
{
	GtkWidget *popover, *item;
	GSimpleActionGroup *group;
	GSimpleAction *action;
	GMenu *menu;

	activated = 0;
	group = g_simple_action_group_new();
	action = g_simple_action_new("test", NULL);
	g_signal_connect(action, "activate", G_CALLBACK(on_test_action), NULL);
	g_action_map_add_action(G_ACTION_MAP(group), G_ACTION(action));
	g_object_unref(action);

	menu = g_menu_new();
	g_menu_append(menu, _("Test item"), "mw.test");
	util_menu_set_action_group("mw", G_ACTION_GROUP(group));
	util_menu_popup(menu, 100, 100);
	pump();

	popover = find_popover(test_window);
	g_assert_nonnull(popover);
	item = find_labeled_item(popover, "Test item");
	g_assert_nonnull(item);
	g_assert_true(item != popover);

	/* What a click on the item does. */
	g_signal_emit_by_name(item, "clicked");
	g_assert_cmpint(activated, ==, 1);

	gtk_popover_popdown(GTK_POPOVER(popover));
	g_object_unref(menu);
	g_object_unref(group);
	util_menu_set_action_group(NULL, NULL);
}

int main(int argc, char **argv)
{
	GdkDisplay *display;
	GdkMonitor *monitor;
	GdkRectangle geometry;

	/* The helpers translate through the X root window, so the test
	 * has to run on the X11 backend even from a Wayland session. */
	g_setenv("GDK_BACKEND", "x11", TRUE);
	gtk_init();
	g_test_init(&argc, &argv, NULL);

	display = gdk_display_get_default();
	monitor = g_list_model_get_item(gdk_display_get_monitors(display), 0);
	gdk_monitor_get_geometry(monitor, &geometry);
	screen_width = geometry.width;
	screen_height = geometry.height;
	g_object_unref(monitor);

	test_window = gtk_window_new();
	gtk_window_set_default_size(GTK_WINDOW(test_window), 275, 116);
	gtk_widget_show(test_window);
	while (!gtk_widget_get_mapped(test_window))
		g_main_context_iteration(NULL, TRUE);

	g_test_add_func("/menu-popup/at-requested-point",
			test_popup_at_requested_point);
	g_test_add_func("/menu-popup/stays-on-screen", test_popup_stays_on_screen);
	g_test_add_func("/menu-popup/item-activates-action",
			test_item_activates_its_action);

	return g_test_run();
}
