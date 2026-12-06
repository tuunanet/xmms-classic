/* Tests for util.c's stock dialogs (xmms-gtk4-s9m): the multi-file file
 * browser that the playlist window and the main window open, and the
 * add-URL window. Both are driven through the same public surface the
 * callers use - create the window, type into its entry, press its
 * buttons - so the tests survive changes to the widget layout inside. */

#include <glib.h>
#include <glib/gstdio.h>
#include <gtk/gtk.h>
#include <locale.h>
#include <string.h>

#include "../xmms/xmms.h"

Config cfg;
static GList *added_files;

void playlist_ins(gchar *filename, glong pos)
{
	added_files = g_list_append(added_files, g_strdup(filename));
}

void playlistwin_update_list(void)
{
}

GList *input_scan_dir(gchar *directory)
{
	return NULL;
}

void playlist_clear(void)
{
}

void playlist_play(void)
{
}

static void process_events(void)
{
	/* gtk_events_pending()/gtk_main_iteration() are gone in GTK4;
	 * pump the default context until it runs dry. */
	while (g_main_context_iteration(NULL, FALSE))
		;
}

static GtkWidget *find_button(GtkWidget *widget, const gchar *label)
{
	GtkWidget *child, *found;

	for (child = gtk_widget_get_first_child(widget);
	     child; child = gtk_widget_get_next_sibling(child))
	{
		if (GTK_IS_BUTTON(child))
		{
			const gchar *text = gtk_button_get_label(GTK_BUTTON(child));

			if (text && !g_strcmp0(text, label))
				return child;
		}
		found = find_button(child, label);
		if (found)
			return found;
	}
	return NULL;
}

static GtkWidget *find_entry(GtkWidget *widget)
{
	GtkWidget *child, *found;

	if (GTK_IS_ENTRY(widget))
		return widget;
	for (child = gtk_widget_get_first_child(widget);
	     child; child = gtk_widget_get_next_sibling(child))
	{
		found = find_entry(child);
		if (found)
			return found;
	}
	return NULL;
}

/* The list box that shows a row labelled @name: the browser has a
 * directory list and a file list, both GtkListBox, and the tests need
 * the file one. */
static GtkWidget *find_list_with_row(GtkWidget *widget, const gchar *name)
{
	GtkWidget *child, *found;
	int index;

	if (GTK_IS_LIST_BOX(widget))
	{
		for (index = 0;; index++)
		{
			GtkListBoxRow *row = gtk_list_box_get_row_at_index(
				GTK_LIST_BOX(widget), index);
			GtkWidget *label;

			if (!row)
				break;
			label = gtk_list_box_row_get_child(row);
			if (label && GTK_IS_LABEL(label) &&
			    !g_strcmp0(gtk_label_get_text(GTK_LABEL(label)), name))
				return widget;
		}
	}
	for (child = gtk_widget_get_first_child(widget);
	     child; child = gtk_widget_get_next_sibling(child))
	{
		found = find_list_with_row(child, name);
		if (found)
			return found;
	}
	return NULL;
}

static void test_add_selected_file(void)
{
	gchar directory[] = "/tmp/xmms-filebrowser-XXXXXX";
	gchar *file;
	GtkWidget *window, *entry, *list, *add_selected;

	g_assert_nonnull(g_mkdtemp(directory));
	file = g_build_filename(directory, "Electronic Fridays.mp3", NULL);
	g_assert_true(g_file_set_contents(file, "", 0, NULL));

	window = util_create_filebrowser(FALSE);
	g_assert_true(GTK_IS_WINDOW(window));
	process_events();

	entry = find_entry(window);
	g_assert_nonnull(entry);
	{
		gchar *directory_with_slash = g_strconcat(directory, "/", NULL);

		gtk_editable_set_text(GTK_EDITABLE(entry), directory_with_slash);
		g_free(directory_with_slash);
	}
	g_signal_emit_by_name(entry, "activate");
	process_events();

	list = find_list_with_row(window, "Electronic Fridays.mp3");
	g_assert_nonnull(list);
	gtk_list_box_select_all(GTK_LIST_BOX(list));

	add_selected = find_button(window, "Add selected files");
	g_assert_nonnull(add_selected);
	g_signal_emit_by_name(add_selected, "clicked");

	g_assert_cmpuint(g_list_length(added_files), ==, 1);
	g_assert_cmpstr(added_files->data, ==, file);

	g_list_free_full(added_files, g_free);
	added_files = NULL;
	g_free(cfg.filesel_path);
	cfg.filesel_path = NULL;
	gtk_window_destroy(GTK_WINDOW(window));
	g_remove(file);
	g_rmdir(directory);
	g_free(file);
}

static void test_add_all_files_in_directory(void)
{
	gchar directory[] = "/tmp/xmms-filebrowser-XXXXXX";
	gchar *first_file, *second_file;
	GtkWidget *window, *entry, *add_all;

	g_assert_nonnull(g_mkdtemp(directory));
	first_file = g_build_filename(directory, "first.mp3", NULL);
	second_file = g_build_filename(directory, "second.ogg", NULL);
	g_assert_true(g_file_set_contents(first_file, "", 0, NULL));
	g_assert_true(g_file_set_contents(second_file, "", 0, NULL));

	window = util_create_filebrowser(FALSE);
	g_assert_true(GTK_IS_WINDOW(window));
	process_events();

	entry = find_entry(window);
	g_assert_nonnull(entry);
	{
		gchar *directory_with_slash = g_strconcat(directory, "/", NULL);

		gtk_editable_set_text(GTK_EDITABLE(entry), directory_with_slash);
		g_free(directory_with_slash);
	}
	g_signal_emit_by_name(entry, "activate");
	process_events();

	add_all = find_button(window, "Add all files in directory");
	g_assert_nonnull(add_all);
	g_signal_emit_by_name(add_all, "clicked");

	g_assert_cmpuint(g_list_length(added_files), ==, 2);
	g_assert_cmpstr(added_files->data, ==, first_file);
	g_assert_cmpstr(added_files->next->data, ==, second_file);

	g_list_free_full(added_files, g_free);
	added_files = NULL;
	g_free(cfg.filesel_path);
	cfg.filesel_path = NULL;
	gtk_window_destroy(GTK_WINDOW(window));
	g_remove(first_file);
	g_remove(second_file);
	g_rmdir(directory);
	g_free(first_file);
	g_free(second_file);
}

/* --- add-URL window ---------------------------------------------------- */

static gint url_ok_calls;
static gint url_enqueue_calls;
static gchar *url_last_text;

static void url_ok(GtkWidget *button, GtkWidget *entry)
{
	url_ok_calls++;
	g_free(url_last_text);
	url_last_text = g_strdup(gtk_editable_get_text(GTK_EDITABLE(entry)));
}

static void url_enqueue(GtkWidget *button, GtkWidget *entry)
{
	url_enqueue_calls++;
	g_free(url_last_text);
	url_last_text = g_strdup(gtk_editable_get_text(GTK_EDITABLE(entry)));
}

static void url_history_clear(void)
{
	g_list_free_full(cfg.url_history, g_free);
	cfg.url_history = NULL;
	g_free(url_last_text);
	url_last_text = NULL;
	url_ok_calls = 0;
	url_enqueue_calls = 0;
}

static void test_add_url_ok(void)
{
	GtkWidget *window, *entry, *ok;

	window = util_create_add_url_window("Enter URL to add:", url_ok, NULL);
	g_assert_true(GTK_IS_WINDOW(window));

	entry = find_entry(window);
	g_assert_nonnull(entry);
	ok = find_button(window, "OK");
	g_assert_nonnull(ok);
	g_assert_null(find_button(window, "Enqueue"));

	gtk_editable_set_text(GTK_EDITABLE(entry),
			      "http://example.com/stream");
	g_signal_emit_by_name(ok, "clicked");

	/* The ok callback gets the entry as its user data, and the URL
	 * lands in the history the next window offers. */
	g_assert_cmpint(url_ok_calls, ==, 1);
	g_assert_cmpstr(url_last_text, ==, "http://example.com/stream");
	g_assert_cmpuint(g_list_length(cfg.url_history), ==, 1);
	g_assert_cmpstr(cfg.url_history->data, ==, "http://example.com/stream");

	url_history_clear();
	gtk_window_destroy(GTK_WINDOW(window));
}

static void test_add_url_enqueue(void)
{
	GtkWidget *window, *entry, *ok, *enqueue;

	window = util_create_add_url_window("Enter URL to add:", url_ok,
					    url_enqueue);
	entry = find_entry(window);
	g_assert_nonnull(entry);
	ok = find_button(window, "OK");
	g_assert_nonnull(ok);
	/* The enqueue button only exists when the caller passed an
	 * enqueue callback (the playlist window passes NULL). */
	enqueue = find_button(window, "Enqueue");
	g_assert_nonnull(enqueue);

	gtk_editable_set_text(GTK_EDITABLE(entry), "http://example.com/next");
	g_signal_emit_by_name(enqueue, "clicked");

	g_assert_cmpint(url_enqueue_calls, ==, 1);
	g_assert_cmpint(url_ok_calls, ==, 0);
	g_assert_cmpstr(url_last_text, ==, "http://example.com/next");

	url_history_clear();
	gtk_window_destroy(GTK_WINDOW(window));
}

int main(int argc, char **argv)
{
	setlocale(LC_ALL, "C");
	/* Pin X11: this session also has a Wayland compositor, and GTK4
	 * would pick it over the Xvfb the suite runs under. */
	g_setenv("GDK_BACKEND", "x11", TRUE);
	gtk_init();
	g_test_init(&argc, &argv, NULL);
	g_test_add_func("/filebrowser/add-selected-file",
			test_add_selected_file);
	g_test_add_func("/filebrowser/add-all-files-in-directory",
			test_add_all_files_in_directory);
	g_test_add_func("/add-url/ok", test_add_url_ok);
	g_test_add_func("/add-url/enqueue", test_add_url_enqueue);

	return g_test_run();
}
