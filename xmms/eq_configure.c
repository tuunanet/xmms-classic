/*  XMMS - Cross-platform multimedia player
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
#include "xmms.h"

#include "eq_configure.h"

static GtkWidget *eqconfwin_options_eqdf_entry, *eqconfwin_options_eqef_entry;

static void trim_leading_dots(gchar ** value)
{
	gchar *start;

	g_strstrip(*value);
	start = *value;
	while (*start == '.')
		start++;
	if (start != *value)
		memmove(*value, start, strlen(start) + 1);
}

static void conf_apply_changes(GtkWidget * window)
{
	(void) window;

	g_free(cfg.eqpreset_default_file);
	g_free(cfg.eqpreset_extension);

	cfg.eqpreset_default_file =
		g_strdup(gtk_editable_get_text(GTK_EDITABLE(eqconfwin_options_eqdf_entry)));
	cfg.eqpreset_extension =
		g_strdup(gtk_editable_get_text(GTK_EDITABLE(eqconfwin_options_eqef_entry)));

	trim_leading_dots(&cfg.eqpreset_default_file);
	trim_leading_dots(&cfg.eqpreset_extension);
}

static void conf_ok_cb(GtkWidget * widget, gpointer data)
{
	(void) data;

	conf_apply_changes(widget);
	gtk_window_destroy(GTK_WINDOW(gtk_widget_get_root(widget)));
}

static void conf_apply_cb(GtkWidget * widget, gpointer data)
{
	(void) data;

	conf_apply_changes(widget);
}

GtkWidget *eq_configure_create(void)
{
	GtkWidget *window, *notebook;
	GtkWidget *options_eqdf_box;
	GtkWidget *options_eqe_box;
	GtkWidget *options_eqdf;
	GtkWidget *options_eqe;
	GtkWidget *options_frame, *options_vbox;
	GtkWidget *options_grid;
	GtkWidget *vbox, *hbox, *instructions;
	GtkWidget *ok, *cancel, *apply;

	window = gtk_window_new();
	gtk_window_set_title(GTK_WINDOW(window), _("Configure Equalizer"));
	gtk_window_set_resizable(GTK_WINDOW(window), FALSE);
	gtk_window_set_transient_for(GTK_WINDOW(window), GTK_WINDOW(mainwin));

	vbox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 10);
	gtk_widget_set_margin_start(vbox, 10);
	gtk_widget_set_margin_end(vbox, 10);
	gtk_widget_set_margin_top(vbox, 10);
	gtk_widget_set_margin_bottom(vbox, 10);
	gtk_window_set_child(GTK_WINDOW(window), vbox);
	notebook = gtk_notebook_new();
	gtk_box_append(GTK_BOX(vbox), notebook);
	gtk_widget_set_hexpand(notebook, TRUE);
	gtk_widget_set_vexpand(notebook, TRUE);

	options_vbox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 10);
	gtk_widget_set_margin_start(options_vbox, 5);
	gtk_widget_set_margin_end(options_vbox, 5);
	gtk_widget_set_margin_top(options_vbox, 5);
	gtk_widget_set_margin_bottom(options_vbox, 5);
	options_frame = gtk_frame_new(_("Options"));
	gtk_box_append(GTK_BOX(options_vbox), options_frame);
	options_grid = gtk_grid_new();
	gtk_grid_set_column_spacing(GTK_GRID(options_grid), 10);
	gtk_widget_set_margin_start(options_grid, 5);
	gtk_widget_set_margin_end(options_grid, 5);
	gtk_widget_set_margin_top(options_grid, 5);
	gtk_widget_set_margin_bottom(options_grid, 5);
	gtk_frame_set_child(GTK_FRAME(options_frame), options_grid);

	options_eqdf_box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 5);
	options_eqdf = gtk_label_new(_("Directory preset file:"));
	gtk_box_append(GTK_BOX(options_eqdf_box), options_eqdf);
	eqconfwin_options_eqdf_entry = gtk_entry_new();
	gtk_entry_set_max_length(GTK_ENTRY(eqconfwin_options_eqdf_entry), 40);
	gtk_widget_set_size_request(eqconfwin_options_eqdf_entry, 115, -1);
	gtk_box_append(GTK_BOX(options_eqdf_box), eqconfwin_options_eqdf_entry);
	gtk_grid_attach(GTK_GRID(options_grid), options_eqdf_box, 0, 0, 1, 1);

	options_eqe_box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 5);
	options_eqe = gtk_label_new(_("File preset extension:"));
	gtk_box_append(GTK_BOX(options_eqe_box), options_eqe);
	eqconfwin_options_eqef_entry = gtk_entry_new();
	gtk_entry_set_max_length(GTK_ENTRY(eqconfwin_options_eqef_entry), 20);
	gtk_widget_set_size_request(eqconfwin_options_eqef_entry, 55, -1);
	gtk_box_append(GTK_BOX(options_eqe_box), eqconfwin_options_eqef_entry);
	gtk_grid_attach(GTK_GRID(options_grid), options_eqe_box, 1, 0, 1, 1);
	instructions =
		gtk_label_new(_("If \"Auto\" is enabled on the equalizer, xmms "
				"will try to load equalizer presets like this:\n"
				"1: Look for a preset file in the directory of the "
				"file we are about to play.\n"
				"2: Look for a directory preset file in the same "
				"directory.\n"
				"3: Look for a preset saved with the "
				"\"auto-load\" feature\n"
				"4: Finally, try to load the \"default\" preset"));
	gtk_label_set_justify(GTK_LABEL(instructions), GTK_JUSTIFY_LEFT);
	gtk_box_append(GTK_BOX(options_vbox), instructions);
	gtk_widget_set_hexpand(instructions, TRUE);
	gtk_widget_set_vexpand(instructions, TRUE);

	gtk_notebook_append_page(GTK_NOTEBOOK(notebook), options_vbox,
				 gtk_label_new(_("Options")));

	hbox = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 5);
	gtk_box_set_homogeneous(GTK_BOX(hbox), TRUE);
	gtk_widget_set_halign(hbox, GTK_ALIGN_END);

	gtk_box_append(GTK_BOX(vbox), hbox);

	ok = gtk_button_new_with_label(_("OK"));
	g_signal_connect(ok, "clicked", G_CALLBACK(conf_ok_cb), NULL);
	gtk_box_append(GTK_BOX(hbox), ok);
	cancel = gtk_button_new_with_label(_("Cancel"));
	g_signal_connect_swapped(cancel, "clicked",
				 G_CALLBACK(gtk_window_destroy), window);
	gtk_box_append(GTK_BOX(hbox), cancel);
	apply = gtk_button_new_with_label(_("Apply"));
	g_signal_connect(apply, "clicked", G_CALLBACK(conf_apply_cb), NULL);
	gtk_box_append(GTK_BOX(hbox), apply);

	gtk_editable_set_text(GTK_EDITABLE(eqconfwin_options_eqdf_entry),
			      cfg.eqpreset_default_file);
	gtk_editable_set_text(GTK_EDITABLE(eqconfwin_options_eqef_entry),
			      cfg.eqpreset_extension);

	gtk_window_set_default_widget(GTK_WINDOW(window), ok);
	gtk_window_present(GTK_WINDOW(window));

	return window;
}
