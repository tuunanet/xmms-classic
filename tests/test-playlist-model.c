#include <glib.h>
#include <glib/gstdio.h>
#include <string.h>
#include <unistd.h>

#include "xmms.h"
#include "playlist_internal.h"
#include "playlist_notify.h"

Config cfg;

void playlist_notify_init(pthread_t main_thread) { (void) main_thread; }
void playlist_notify_list(void) {}
void playlist_notify_position(void) {}
void playlist_notify_check_position(int pos) { (void) pos; }
void playlist_notify_clear(void) {}
void playlist_notify_info_text(void) {}
void playlist_notify_song_info(int rate, int freq, int nch)
{
	(void) rate;
	(void) freq;
	(void) nch;
}
void playlist_notify_playback_start(void) {}
void playlist_notify_playback_started(const char *filename)
{
	(void) filename;
}
void playlist_notify_set_viewport(int first, int count)
{
	(void) first;
	(void) count;
}
void playlist_notify_get_viewport(int *first, int *count)
{
	*first = 0;
	*count = 0;
}
void playlist_request_info_scan(void) {}

static PlaylistEntry *add_entry(const char *filename, const char *title,
				int length)
{
	PlaylistEntry *entry = g_new0(PlaylistEntry, 1);

	entry->filename = g_strdup(filename);
	entry->title = g_strdup(title);
	entry->length = length;
	playlist = g_list_append(playlist, entry);
	return entry;
}

static void clear_playlist(void)
{
	GList *node;

	for (node = playlist; node; node = g_list_next(node))
	{
		PlaylistEntry *entry = node->data;

		g_free(entry->filename);
		g_free(entry->title);
		g_free(entry);
	}
	g_list_free(playlist);
	playlist = NULL;
	g_list_free(queued_list);
	queued_list = NULL;
}

static void fill_playlist(void)
{
	add_entry("/tmp/a.mp3", "Bravo", 125000);
	add_entry("/tmp/b.mp3", "alpha", -1);
	add_entry("/tmp/c.mp3", NULL, 65000);
}

static PlaylistEntry *entry_at(GList *node)
{
	g_assert_nonnull(node);
	return node->data;
}

static gchar *write_temp(const char *contents, const char *suffix)
{
	gchar *path = NULL;
	gchar *named;
	gint fd = g_file_open_tmp("xmms-playlist-XXXXXX", &path, NULL);

	g_assert_cmpint(fd, >=, 0);
	close(fd);
	if (contents)
	{
		gboolean written = g_file_set_contents(path, contents, -1, NULL);

		g_assert_true(written);
	}
	if (!suffix || !*suffix)
		return path;
	named = g_strconcat(path, suffix, NULL);
	g_assert_cmpint(g_rename(path, named), ==, 0);
	g_free(path);
	return named;
}

static void test_save_m3u(void)
{
	gchar *path = write_temp(NULL, ".m3u");
	gchar *data = NULL;

	fill_playlist();
	cfg.use_pl_metadata = TRUE;
	g_assert_true(playlist_save(path, FALSE));
	{
		gboolean read_ok = g_file_get_contents(path, &data, NULL, NULL);

		g_assert_true(read_ok);
	}
	g_assert_cmpstr(data, ==,
		"#EXTM3U\n"
		"#EXTINF:125,Bravo\n/tmp/a.mp3\n"
		"#EXTINF:-1,alpha\n/tmp/b.mp3\n"
		"/tmp/c.mp3\n");
	g_free(data);
	g_unlink(path);
	g_free(path);
	clear_playlist();
}

static void test_save_pls(void)
{
	gchar *path = write_temp(NULL, ".pls");
	gchar *data = NULL;

	fill_playlist();
	cfg.use_pl_metadata = TRUE;
	g_assert_true(playlist_save(path, TRUE));
	{
		gboolean read_ok = g_file_get_contents(path, &data, NULL, NULL);

		g_assert_true(read_ok);
	}
	g_assert_cmpstr(data, ==,
		"[playlist]\n"
		"NumberOfEntries=3\n"
		"File1=/tmp/a.mp3\n"
		"File2=/tmp/b.mp3\n"
		"File3=/tmp/c.mp3\n");
	g_free(data);
	g_unlink(path);
	g_free(path);
	clear_playlist();
}

static void test_load_m3u_round_trip(void)
{
	gchar *path = write_temp(NULL, ".m3u");
	GList *node;

	fill_playlist();
	cfg.use_pl_metadata = TRUE;
	g_assert_true(playlist_save(path, FALSE));
	clear_playlist();
	g_assert_true(playlist_load(path));

	g_assert_cmpint(g_list_length(playlist), ==, 3);
	node = playlist;
	g_assert_cmpstr(entry_at(node)->filename, ==, "/tmp/a.mp3");
	g_assert_cmpstr(entry_at(node)->title, ==, "Bravo");
	g_assert_cmpint(entry_at(node)->length, ==, 125000);
	node = g_list_next(node);
	g_assert_cmpstr(entry_at(node)->title, ==, "alpha");
	g_assert_cmpint(entry_at(node)->length, ==, -1);
	node = g_list_next(node);
	g_assert_null(entry_at(node)->title);
	g_assert_cmpint(entry_at(node)->length, ==, -1);

	g_unlink(path);
	g_free(path);
	clear_playlist();
}

static void test_load_pls_metadata(void)
{
	gchar *path = write_temp(
		"[playlist]\n"
		"NumberOfEntries=2\n"
		"File1=/tmp/x.mp3\n"
		"Title1=X title\n"
		"File2=/tmp/y.mp3\n"
		"Title2=Y title\n", ".pls");
	GList *node;

	cfg.use_pl_metadata = TRUE;
	g_assert_true(playlist_load(path));
	g_assert_cmpint(g_list_length(playlist), ==, 2);
	node = playlist;
	g_assert_cmpstr(entry_at(node)->title, ==, "X title");
	node = g_list_next(node);
	g_assert_cmpstr(entry_at(node)->title, ==, "Y title");
	clear_playlist();

	cfg.use_pl_metadata = FALSE;
	g_assert_true(playlist_load(path));
	g_assert_null(entry_at(playlist)->title);
	clear_playlist();

	g_unlink(path);
	g_free(path);
}

static void test_sort_by_title(void)
{
	GList *node;

	add_entry("/tmp/3.mp3", "charlie", -1);
	add_entry("/tmp/1.mp3", "Alpha", -1);
	add_entry("/tmp/2.mp3", "bravo", -1);

	playlist_sort_by_title();
	node = playlist;
	g_assert_cmpstr(entry_at(node)->title, ==, "Alpha");
	node = g_list_next(node);
	g_assert_cmpstr(entry_at(node)->title, ==, "bravo");
	node = g_list_next(node);
	g_assert_cmpstr(entry_at(node)->title, ==, "charlie");
	clear_playlist();
}

static void test_sort_by_filename_and_reverse(void)
{
	GList *node;

	add_entry("/tmp/third.mp3", "c", -1);
	add_entry("/tmp/first.mp3", "a", -1);
	add_entry("/tmp/second.mp3", "b", -1);

	playlist_sort_by_filename();
	node = playlist;
	g_assert_cmpstr(entry_at(node)->filename, ==, "/tmp/first.mp3");
	node = g_list_next(node);
	g_assert_cmpstr(entry_at(node)->filename, ==, "/tmp/second.mp3");

	playlist_reverse();
	node = playlist;
	g_assert_cmpstr(entry_at(node)->filename, ==, "/tmp/third.mp3");
	clear_playlist();
}

static void test_selection_range_and_invert(void)
{
	GList *selected;

	add_entry("/tmp/a.mp3", "a", -1);
	add_entry("/tmp/b.mp3", "b", -1);
	add_entry("/tmp/c.mp3", "c", -1);

	playlist_select_all(TRUE);
	g_assert_cmpint(playlist_get_num_selected(), ==, 3);
	playlist_select_invert_all();
	g_assert_cmpint(playlist_get_num_selected(), ==, 0);

	playlist_select_range(1, 2, TRUE);
	selected = playlist_get_selected();
	g_assert_cmpint(g_list_length(selected), ==, 2);
	g_assert_cmpint(GPOINTER_TO_INT(selected->data), ==, 1);
	g_assert_cmpint(GPOINTER_TO_INT(g_list_next(selected)->data), ==, 2);
	g_list_free(selected);
	g_assert_cmpint(playlist_get_num_selected(), ==, 2);
	clear_playlist();
}

static void test_queue_helpers(void)
{
	add_entry("/tmp/a.mp3", "a", -1);
	add_entry("/tmp/b.mp3", "b", -1);

	g_assert_cmpint(get_playlist_queue_length(), ==, 0);
	playlist_queue_position(1);
	g_assert_cmpint(get_playlist_queue_length(), ==, 1);
	g_assert_true(playlist_is_position_queued(1));
	g_assert_false(playlist_is_position_queued(0));
	g_assert_cmpint(playlist_get_playqueue_position_from_playlist_position(1), ==, 0);
	g_assert_cmpint(playlist_get_playlist_position_from_playqueue_position(0), ==, 1);
	playlist_queue_remove(1);
	g_assert_cmpint(get_playlist_queue_length(), ==, 0);
	clear_playlist();
}

int main(int argc, char **argv)
{
	g_test_init(&argc, &argv, NULL);
	g_test_add_func("/playlist-model/save-m3u", test_save_m3u);
	g_test_add_func("/playlist-model/save-pls", test_save_pls);
	g_test_add_func("/playlist-model/load-m3u-round-trip",
			test_load_m3u_round_trip);
	g_test_add_func("/playlist-model/load-pls-metadata",
			test_load_pls_metadata);
	g_test_add_func("/playlist-model/sort-by-title", test_sort_by_title);
	g_test_add_func("/playlist-model/sort-by-filename-and-reverse",
			test_sort_by_filename_and_reverse);
	g_test_add_func("/playlist-model/selection-range-and-invert",
			test_selection_range_and_invert);
	g_test_add_func("/playlist-model/queue-helpers", test_queue_helpers);
	return g_test_run();
}
