/*  XMMS - Cross-platform multimedia player
 *  Copyright (C) 1998-2002  Peter Alm, Mikael Alm, Olle Hallnas,
 *                           Thomas Nilsson and 4Front Technologies
 *  Copyright (C) 1999-2006  Haavard Kvaalen
 *
 *  This program is free software; you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation; either version 2 of the License, or
 *  (at your option) any later version.
 *
 *  This program is distributed in the hope that it will be useful,
 *  but WITHOUT ANY WARRANTY; without even the implied warranty of
 *  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 *  GNU General Public License for more details.
 *
 *  You should have received a copy of the GNU General Public License
 *  along with this program; if not, write to the Free Software
 *  Foundation, Inc., 59 Temple Place - Suite 330, Boston, MA 02111-1307, USA.
 */
#include "playlistwin_internal.h"
#include "libxmms/dirbrowser.h"
#include "libxmms/util.h"

static GtkWidget *playlistwin_url_window = NULL;
static GtkWidget *playlistwin_save_filesel, *playlistwin_load_filesel;
static GtkWidget *playlistwin_save_entry, *playlistwin_save_pls;
static GtkWidget *playlistwin_load_entry;

struct overwrite_data {
	char *filename;
	int pls;
	GtkWidget *fsel;
};

static void playlistwin_widget_destroyed(GtkWidget *widget, gpointer data)
{
	*(GtkWidget **) data = NULL;
}

void playlistwin_show_filebrowser(void)
{
	static GtkWidget *filebrowser;
	if (filebrowser != NULL)
		return;

	filebrowser = util_create_filebrowser(FALSE);
	g_signal_connect(filebrowser, "destroy",
			 G_CALLBACK(playlistwin_widget_destroyed), &filebrowser);
}

static void playlistwin_url_ok_clicked(GtkWidget * w, GtkWidget * entry)
{
	const char *text;
	char *temp, *stripped;

	text = gtk_editable_get_text(GTK_EDITABLE(entry));
	if (text && *text)
	{
		stripped = g_strdup(text);
		g_strstrip(stripped);
		if(strstr(stripped, ":/") == NULL && stripped[0] != '/')
			temp = g_strconcat("http://", stripped, NULL);
		else
			temp = g_strdup(stripped);
		playlist_add_url_string(temp);
		g_free(temp);
		g_free(stripped);
	}
	gtk_window_destroy(GTK_WINDOW(playlistwin_url_window));
}

void playlistwin_show_add_url_window(void)
{
	if(!playlistwin_url_window)
	{
		playlistwin_url_window = util_create_add_url_window(_("Enter URL to add:"), playlistwin_url_ok_clicked, NULL);
		gtk_window_set_transient_for(GTK_WINDOW(playlistwin_url_window), GTK_WINDOW(playlistwin));
		g_signal_connect(playlistwin_url_window, "destroy",
				 G_CALLBACK(playlistwin_widget_destroyed),
				 &playlistwin_url_window);
		gtk_window_present(GTK_WINDOW(playlistwin_url_window));
	}

}

static void playlistwin_add_dir_handler(char * dir)
{
	g_free(cfg.filesel_path);
	cfg.filesel_path = g_strdup(dir);
	playlist_add_dir(dir);
}

void playlistwin_show_dirbrowser(void)
{
	static GtkWidget *dir_browser;

	if (dir_browser)
		return;

	dir_browser = xmms_create_dir_browser(_("Select directory to add:"),
					      cfg.filesel_path,
					      GTK_SELECTION_MULTIPLE,
					      playlistwin_add_dir_handler);
	g_signal_connect(dir_browser, "destroy",
			 G_CALLBACK(playlistwin_widget_destroyed), &dir_browser);
	gtk_window_set_transient_for(GTK_WINDOW(dir_browser),
				     GTK_WINDOW(playlistwin));
	gtk_widget_show(dir_browser);
}

void playlistwin_fileinfo(void)
{
	GList *list = playlist_get_selected();
	if (list != NULL)
	{
		playlist_fileinfo(GPOINTER_TO_INT(list->data));
		g_list_free(list);
	}
	else
		playlist_fileinfo_current();
}

static void playlistwin_dialog_response_destroy(GtkDialog *dialog,
						gint response,
						gpointer data)
{
	gtk_window_destroy(GTK_WINDOW(dialog));
}

static void playlistwin_save_playlist_error(char* path, GtkWidget *filesel)
{
	GtkWidget *dialog, *label, *ok;
	char *text;

	text = g_strdup_printf(_("Error writing playlist \"%s\": %s"),
			       path, strerror(errno));
	dialog = gtk_dialog_new_with_buttons(_("Unable to write playlist!"),
					     GTK_WINDOW(filesel), 0,
					     _("OK"), GTK_RESPONSE_OK, NULL);
	label = gtk_label_new(text);
	g_free(text);
	gtk_widget_set_margin_start(label, 10);
	gtk_widget_set_margin_end(label, 10);
	gtk_widget_set_margin_top(label, 10);
	gtk_widget_set_margin_bottom(label, 10);
	gtk_box_append(GTK_BOX(gtk_dialog_get_content_area(GTK_DIALOG(dialog))),
		       label);

	ok = gtk_dialog_get_widget_for_response(GTK_DIALOG(dialog),
						GTK_RESPONSE_OK);
	gtk_window_set_default_widget(GTK_WINDOW(dialog), ok);
	g_signal_connect(dialog, "response",
			 G_CALLBACK(playlistwin_dialog_response_destroy), NULL);

	gtk_widget_show(dialog);
}

static void playlistwin_check_overwrite_response(GtkDialog *dialog,
						 gint response,
						 gpointer user_data)
{
	struct overwrite_data *data = user_data;

	if (response == GTK_RESPONSE_OK)
	{
		if (!playlist_save(data->filename, data->pls))
			playlistwin_save_playlist_error(data->filename,
							data->fsel);
	}
	g_free(data->filename);
	g_free(data);
	gtk_window_destroy(GTK_WINDOW(dialog));
}

static void playlistwin_check_overwrite(GtkWidget *filesel, char *filename, int pls)
{
	GtkWidget *dialog, *label, *overwrite;
	char *text;
	struct overwrite_data *data;

	data = g_malloc0(sizeof (*data));
	data->filename = filename;
	data->pls = pls;
	data->fsel = filesel;

	dialog = gtk_dialog_new_with_buttons(_("File exists!"),
					     GTK_WINDOW(filesel), 0,
					     _("Overwrite"), GTK_RESPONSE_OK,
					     _("Cancel"), GTK_RESPONSE_CANCEL,
					     NULL);

	text = g_strdup_printf(_("%s already exists."), filename);
	label = gtk_label_new(text);
	g_free(text);
	gtk_widget_set_margin_start(label, 10);
	gtk_widget_set_margin_end(label, 10);
	gtk_widget_set_margin_top(label, 10);
	gtk_widget_set_margin_bottom(label, 10);
	gtk_box_append(GTK_BOX(gtk_dialog_get_content_area(GTK_DIALOG(dialog))),
		       label);

	overwrite = gtk_dialog_get_widget_for_response(GTK_DIALOG(dialog),
						       GTK_RESPONSE_OK);
	gtk_window_set_default_widget(GTK_WINDOW(dialog), overwrite);
	g_signal_connect(dialog, "response",
			 G_CALLBACK(playlistwin_check_overwrite_response),
			 data);

	gtk_widget_show(dialog);
}

static void playlistwin_save_to(char *filename, gboolean pls)
{
	char *slash;
	struct stat statd;
	int len;

	if (util_filebrowser_is_dir(filename))
	{
		g_free(filename);
		return;
	}

	if ((slash = strrchr(filename, '/')) != NULL)
		len = slash - filename + 1;
	else
		len = strlen(filename);

	g_free(cfg.playlist_path);
	cfg.playlist_path = g_strndup(filename, len);

	if (stat(filename, &statd) == 0)
	{
		playlistwin_check_overwrite(playlistwin, filename, pls);
		return;
	}
	if (!playlist_save(filename, pls))
		playlistwin_save_playlist_error(filename, playlistwin);
	g_free(filename);
}

static gchar *playlistwin_compose_playlist_path(const gchar * name)
{
	gchar *path;

	if (strchr(name, '/') || !cfg.playlist_path)
		return g_strdup(name);
	path = g_strconcat(cfg.playlist_path, name, NULL);
	return path;
}

static gchar *playlistwin_apply_playlist_extension(const gchar * name,
						   gboolean pls)
{
	const gchar *ext = pls ? ".pls" : ".m3u";
	const gchar *dot = strrchr(name, '.');

	if (dot && dot > name && (!strcmp(dot, ".m3u") || !strcmp(dot, ".pls")))
		return g_strndup(name, dot - name + strlen(ext));
	return g_strconcat(name, ext, NULL);
}

static void playlistwin_save_filesel_response(GtkDialog * dialog,
					     gint response, gpointer data)
{
	if (response == GTK_RESPONSE_ACCEPT)
	{
		const gchar *name = gtk_editable_get_text(GTK_EDITABLE(playlistwin_save_entry));
		gboolean pls = gtk_check_button_get_active(GTK_CHECK_BUTTON(playlistwin_save_pls));
		gchar *path, *full;

		if (name && *name)
		{
			full = playlistwin_apply_playlist_extension(name, pls);
			path = playlistwin_compose_playlist_path(full);
			g_free(full);
			playlistwin_save_to(path, pls);
		}
	}
	gtk_window_destroy(GTK_WINDOW(dialog));
	playlistwin_save_filesel = NULL;
}

static void playlistwin_load_filesel_response(GtkDialog * dialog,
					     gint response, gpointer data)
{
	if (response == GTK_RESPONSE_ACCEPT)
	{
		const gchar *name = gtk_editable_get_text(GTK_EDITABLE(playlistwin_load_entry));
		gchar *path;

		if (name && *name)
		{
			char *text, *tmp;

			path = playlistwin_compose_playlist_path(name);
			text = g_strdup(path);
			if ((tmp = strrchr(text, '/')) != NULL)
				*(tmp + 1) = '\0';
			g_free(cfg.playlist_path);
			cfg.playlist_path = g_strdup(text);
			g_free(text);

			playlist_clear();
			mainwin_clear_song_info();
			mainwin_set_info_text();

			playlist_load(path);
			g_free(path);
		}
	}
	gtk_window_destroy(GTK_WINDOW(dialog));
	playlistwin_load_filesel = NULL;
}

void playlistwin_show_load_filesel(void)
{
	GtkWidget *dialog, *box, *label, *entry;

	if (playlistwin_load_filesel)
	{
		gtk_window_present(GTK_WINDOW(playlistwin_load_filesel));
		return;
	}
	dialog = gtk_dialog_new_with_buttons(_("Load playlist"),
					     GTK_WINDOW(playlistwin),
					     GTK_DIALOG_MODAL |
					     GTK_DIALOG_DESTROY_WITH_PARENT,
					     _("_Cancel"), GTK_RESPONSE_CANCEL,
					     _("_Load"), GTK_RESPONSE_ACCEPT,
					     NULL);

	box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 5);
	gtk_widget_set_margin_start(box, 10);
	gtk_widget_set_margin_end(box, 10);
	gtk_widget_set_margin_top(box, 10);
	gtk_widget_set_margin_bottom(box, 10);
	label = gtk_label_new(_("Playlist file:"));
	gtk_box_append(GTK_BOX(box), label);
	entry = gtk_entry_new();
	g_object_set(entry, "width-chars", 32, NULL);
	if (cfg.playlist_path)
		gtk_editable_set_text(GTK_EDITABLE(entry), cfg.playlist_path);
	gtk_box_append(GTK_BOX(box), entry);
	gtk_box_append(GTK_BOX(gtk_dialog_get_content_area(GTK_DIALOG(dialog))),
		       box);
	playlistwin_load_entry = entry;

	g_signal_connect(dialog, "response",
			 G_CALLBACK(playlistwin_load_filesel_response), NULL);
	playlistwin_load_filesel = dialog;
	gtk_window_present(GTK_WINDOW(dialog));
}

void playlistwin_show_save_filesel(void)
{
	GtkWidget *dialog, *box, *label, *entry, *m3u, *pls;
	gchar *preset;

	if (playlistwin_save_filesel)
	{
		gtk_window_present(GTK_WINDOW(playlistwin_save_filesel));
		return;
	}
	dialog = gtk_dialog_new_with_buttons(_("Save playlist"),
					     GTK_WINDOW(playlistwin),
					     GTK_DIALOG_MODAL |
					     GTK_DIALOG_DESTROY_WITH_PARENT,
					     _("_Cancel"), GTK_RESPONSE_CANCEL,
					     _("_Save"), GTK_RESPONSE_ACCEPT,
					     NULL);

	/* File name and format in one dialog: the extension of the saved
	 * playlist is the format radio, applied on Save. */
	box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 5);
	gtk_widget_set_margin_start(box, 10);
	gtk_widget_set_margin_end(box, 10);
	gtk_widget_set_margin_top(box, 10);
	gtk_widget_set_margin_bottom(box, 10);
	label = gtk_label_new(_("Playlist file:"));
	gtk_box_append(GTK_BOX(box), label);
	entry = gtk_entry_new();
	g_object_set(entry, "width-chars", 24, NULL);
	preset = g_strdup_printf("%s%s",
				 cfg.playlist_path ? cfg.playlist_path : "",
				 "playlist.m3u");
	gtk_editable_set_text(GTK_EDITABLE(entry), preset);
	g_free(preset);
	gtk_box_append(GTK_BOX(box), entry);
	gtk_box_append(GTK_BOX(gtk_dialog_get_content_area(GTK_DIALOG(dialog))),
		       box);
	playlistwin_save_entry = entry;

	box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 5);
	gtk_widget_set_margin_start(box, 10);
	gtk_widget_set_margin_end(box, 10);
	gtk_widget_set_margin_bottom(box, 10);
	label = gtk_label_new(_("Format:"));
	gtk_box_append(GTK_BOX(box), label);
	m3u = gtk_check_button_new_with_mnemonic(_("M3U"));
	gtk_check_button_set_active(GTK_CHECK_BUTTON(m3u), TRUE);
	gtk_box_append(GTK_BOX(box), m3u);
	pls = gtk_check_button_new_with_mnemonic(_("PLS"));
	gtk_check_button_set_group(GTK_CHECK_BUTTON(pls), GTK_CHECK_BUTTON(m3u));
	gtk_box_append(GTK_BOX(box), pls);
	gtk_box_append(GTK_BOX(gtk_dialog_get_content_area(GTK_DIALOG(dialog))),
		       box);
	playlistwin_save_pls = pls;

	g_signal_connect(dialog, "response",
			 G_CALLBACK(playlistwin_save_filesel_response), NULL);
	playlistwin_save_filesel = dialog;
	gtk_window_present(GTK_WINDOW(dialog));
}
