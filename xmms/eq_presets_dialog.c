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
#include <strings.h>

#include "xmms.h"

#include "eq_presets_dialog.h"

static GtkWidget *eqpresets_load_window = NULL;
static GtkWidget *eqpresets_load_auto_window = NULL;
static GtkWidget *eqpresets_save_window = NULL, *eqpresets_save_entry;
static GtkWidget *eqpresets_save_auto_window = NULL;
static GtkWidget *eqpresets_save_auto_entry;
static GtkWidget *eqpresets_delete_window = NULL;
static GtkWidget *eqpresets_delete_auto_window = NULL;

static EqPresetDialog dialog_ctx;

static void clear_widget_ptr(GtkWidget * widget, gpointer data)
{
	*(GtkWidget **) data = NULL;
}

static gint name_compare(gconstpointer a, gconstpointer b)
{
	return strcasecmp((const gchar *) a, (const gchar *) b);
}

static const gchar *list_row_name(GtkListBoxRow * row)
{
	GtkWidget *child;

	if (!row)
		return NULL;
	child = gtk_list_box_row_get_child(row);
	if (!child || !GTK_IS_LABEL(child))
		return NULL;
	return gtk_label_get_text(GTK_LABEL(child));
}

static void list_fill(GtkListBox * listbox, const GList * preset_list)
{
	GList *names = NULL, *node;
	const GList *preset_node;

	for (preset_node = preset_list; preset_node;
	     preset_node = g_list_next(preset_node))
		names = g_list_prepend(names,
				       ((const EqPreset *) preset_node->data)->name);
	names = g_list_sort(names, name_compare);

	for (node = names; node; node = g_list_next(node))
	{
		GtkWidget *row, *label;

		label = gtk_label_new(node->data);
		gtk_label_set_xalign(GTK_LABEL(label), 0.0);
		row = gtk_list_box_row_new();
		gtk_list_box_row_set_child(GTK_LIST_BOX_ROW(row), label);
		gtk_list_box_append(listbox, row);
	}
	g_list_free(names);
}

static void apply_preset(gboolean automatic, const gchar * name)
{
	EqPreset *preset;

	if (!name)
		return;
	preset = eqp_store_find(dialog_ctx.store, automatic, name);
	if (preset && dialog_ctx.apply)
		dialog_ctx.apply(preset->preamp, preset->bands);
}

static void capture_values(gfloat * preamp, gfloat bands[EQP_BANDS])
{
	if (dialog_ctx.capture)
		dialog_ctx.capture(preamp, bands);
}

static void save_ok(GtkWidget * widget, gpointer data)
{
	const gchar *text;

	(void) widget;
	(void) data;

	text = gtk_editable_get_text(GTK_EDITABLE(eqpresets_save_entry));
	if (strlen(text) != 0)
	{
		gfloat preamp, bands[EQP_BANDS];

		capture_values(&preamp, bands);
		eqp_store_save(dialog_ctx.store, FALSE, text, preamp, bands);
	}
	gtk_window_destroy(GTK_WINDOW(eqpresets_save_window));
}

static void save_select(GtkListBox * listbox, gpointer data)
{
	const gchar *text;

	(void) data;

	text = list_row_name(gtk_list_box_get_selected_row(listbox));
	if (text)
		gtk_editable_set_text(GTK_EDITABLE(eqpresets_save_entry), text);
}

static void save_activate(GtkListBox * listbox, GtkListBoxRow * row,
			  gpointer data)
{
	(void) listbox;
	(void) row;
	(void) data;

	save_ok(NULL, NULL);
}

static void load_ok(GtkWidget * widget, gpointer data)
{
	GtkListBox *listbox = data ? GTK_LIST_BOX(data) : NULL;
	const gchar *text;

	(void) widget;

	text = list_row_name(listbox ?
			     gtk_list_box_get_selected_row(listbox) : NULL);
	apply_preset(FALSE, text);
	gtk_window_destroy(GTK_WINDOW(eqpresets_load_window));
}

static void load_select(GtkListBox * listbox, GtkListBoxRow * row,
			gpointer data)
{
	(void) row;
	(void) data;

	load_ok(GTK_WIDGET(listbox), listbox);
}

static void delete_selected(GtkListBox * listbox, gboolean automatic)
{
	GList *rows, *node;

	g_return_if_fail(listbox != NULL);

	rows = gtk_list_box_get_selected_rows(listbox);
	for (node = rows; node; node = g_list_next(node))
	{
		const gchar *name = list_row_name(node->data);

		if (name)
			eqp_store_delete(dialog_ctx.store, automatic, name);
	}
	g_list_free(rows);

	for (;;)
	{
		GtkListBoxRow *row = gtk_list_box_get_row_at_index(listbox, 0);

		if (!row)
			break;
		gtk_list_box_remove(listbox, GTK_WIDGET(row));
	}
	list_fill(listbox, eqp_store_list(dialog_ctx.store, automatic));
}

static void delete_delete(GtkWidget * widget, gpointer data)
{
	(void) widget;

	delete_selected(GTK_LIST_BOX(data), FALSE);
}

static void save_auto_ok(GtkWidget * widget, gpointer data)
{
	const gchar *text;

	(void) widget;
	(void) data;

	text = gtk_editable_get_text(GTK_EDITABLE(eqpresets_save_auto_entry));
	if (strlen(text) != 0)
	{
		gfloat preamp, bands[EQP_BANDS];

		capture_values(&preamp, bands);
		eqp_store_save(dialog_ctx.store, TRUE, text, preamp, bands);
	}
	gtk_window_destroy(GTK_WINDOW(eqpresets_save_auto_window));
}

static void save_auto_select(GtkListBox * listbox, gpointer data)
{
	const gchar *text;

	(void) data;

	text = list_row_name(gtk_list_box_get_selected_row(listbox));
	if (text)
		gtk_editable_set_text(GTK_EDITABLE(eqpresets_save_auto_entry),
				      text);
}

static void save_auto_activate(GtkListBox * listbox, GtkListBoxRow * row,
			       gpointer data)
{
	(void) listbox;
	(void) row;
	(void) data;

	save_auto_ok(NULL, NULL);
}

static void load_auto_ok(GtkWidget * widget, gpointer data)
{
	GtkListBox *listbox = data ? GTK_LIST_BOX(data) : NULL;
	const gchar *text;

	(void) widget;

	text = list_row_name(listbox ?
			     gtk_list_box_get_selected_row(listbox) : NULL);
	apply_preset(TRUE, text);
	gtk_window_destroy(GTK_WINDOW(eqpresets_load_auto_window));
}

static void load_auto_select(GtkListBox * listbox, GtkListBoxRow * row,
			     gpointer data)
{
	(void) row;
	(void) data;

	load_auto_ok(GTK_WIDGET(listbox), listbox);
}

static void delete_auto_delete(GtkWidget * widget, gpointer data)
{
	(void) widget;

	delete_selected(GTK_LIST_BOX(data), TRUE);
}

static GtkWidget *create_list_window(const GList * preset_list,
				     const gchar * title,
				     GtkWidget ** window,
				     GtkSelectionMode sel_mode,
				     GtkWidget ** entry,
				     const gchar * btn1_caption,
				     const gchar * btn2_caption,
				     GCallback btn1_func,
				     GCallback select_func,
				     GCallback activate_func)
{
	GtkWidget *vbox, *scrolled_window, *bbox, *btn1, *btn2, *listbox, *header;

	*window = gtk_window_new();
	g_signal_connect(*window, "destroy",
			 G_CALLBACK(clear_widget_ptr), window);
	gtk_window_set_transient_for(GTK_WINDOW(*window), dialog_ctx.parent);
	gtk_window_set_title(GTK_WINDOW(*window), title);
	gtk_window_set_default_size(GTK_WINDOW(*window), 350, 300);

	vbox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 10);
	gtk_widget_set_margin_start(vbox, 10);
	gtk_widget_set_margin_end(vbox, 10);
	gtk_widget_set_margin_top(vbox, 10);
	gtk_widget_set_margin_bottom(vbox, 10);
	gtk_window_set_child(GTK_WINDOW(*window), vbox);

	header = gtk_label_new(_("Presets"));
	gtk_widget_set_halign(header, GTK_ALIGN_START);
	gtk_box_append(GTK_BOX(vbox), header);

	scrolled_window = gtk_scrolled_window_new();
	gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(scrolled_window),
				       GTK_POLICY_AUTOMATIC, GTK_POLICY_ALWAYS);
	gtk_box_append(GTK_BOX(vbox), scrolled_window);
	gtk_widget_set_vexpand(scrolled_window, TRUE);

	listbox = gtk_list_box_new();
	gtk_list_box_set_selection_mode(GTK_LIST_BOX(listbox), sel_mode);
	gtk_list_box_set_activate_on_single_click(GTK_LIST_BOX(listbox), FALSE);
	gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(scrolled_window),
				      listbox);
	list_fill(GTK_LIST_BOX(listbox), preset_list);
	if (select_func)
		g_signal_connect(listbox, "selected-rows-changed", select_func,
				 NULL);
	if (activate_func)
		g_signal_connect(listbox, "row-activated", activate_func, listbox);

	if (entry)
	{
		*entry = gtk_entry_new();
		g_signal_connect(*entry, "activate", btn1_func, NULL);
		gtk_box_append(GTK_BOX(vbox), *entry);
	}

	bbox = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 5);
	gtk_box_set_homogeneous(GTK_BOX(bbox), TRUE);
	gtk_widget_set_halign(bbox, GTK_ALIGN_END);
	gtk_box_append(GTK_BOX(vbox), bbox);

	btn1 = gtk_button_new_with_label(btn1_caption);
	g_signal_connect(btn1, "clicked", btn1_func, listbox);
	gtk_box_append(GTK_BOX(bbox), btn1);

	btn2 = gtk_button_new_with_label(btn2_caption);
	g_signal_connect_swapped(btn2, "clicked",
				 G_CALLBACK(gtk_window_destroy), *window);
	gtk_box_append(GTK_BOX(bbox), btn2);

	gtk_window_set_default_widget(GTK_WINDOW(*window), btn1);
	gtk_widget_grab_focus(btn1);
	gtk_window_present(GTK_WINDOW(*window));
	return *window;
}

void eqpresets_dialog_load(const EqPresetDialog * dialog, gboolean automatic)
{
	dialog_ctx = *dialog;

	if (automatic)
	{
		if (!eqpresets_load_auto_window)
			create_list_window(eqp_store_list(dialog->store, TRUE),
					   _("Load auto-preset"),
					   &eqpresets_load_auto_window,
					   GTK_SELECTION_SINGLE, NULL,
					   _("OK"), _("Cancel"),
					   G_CALLBACK(load_auto_ok), NULL,
					   G_CALLBACK(load_auto_select));
		else
			gtk_window_present(GTK_WINDOW(eqpresets_load_auto_window));
	}
	else
	{
		if (!eqpresets_load_window)
			create_list_window(eqp_store_list(dialog->store, FALSE),
					   _("Load preset"),
					   &eqpresets_load_window,
					   GTK_SELECTION_SINGLE, NULL,
					   _("OK"), _("Cancel"),
					   G_CALLBACK(load_ok), NULL,
					   G_CALLBACK(load_select));
		else
			gtk_window_present(GTK_WINDOW(eqpresets_load_window));
	}
}

void eqpresets_dialog_save(const EqPresetDialog * dialog, gboolean automatic)
{
	gchar *name;

	dialog_ctx = *dialog;

	if (automatic)
	{
		if (!eqpresets_save_auto_window)
			create_list_window(eqp_store_list(dialog->store, TRUE),
					   _("Save auto-preset"),
					   &eqpresets_save_auto_window,
					   GTK_SELECTION_SINGLE,
					   &eqpresets_save_auto_entry,
					   _("OK"), _("Cancel"),
					   G_CALLBACK(save_auto_ok),
					   G_CALLBACK(save_auto_select),
					   G_CALLBACK(save_auto_activate));
		else
			gtk_window_present(GTK_WINDOW(eqpresets_save_auto_window));
		if ((name = playlist_get_filename(get_playlist_position())) != NULL)
		{
			gchar *base = g_path_get_basename(name);

			gtk_editable_set_text(GTK_EDITABLE(eqpresets_save_auto_entry),
					      base);
			g_free(base);
			g_free(name);
		}
	}
	else
	{
		if (!eqpresets_save_window)
			create_list_window(eqp_store_list(dialog->store, FALSE),
					   _("Save preset"),
					   &eqpresets_save_window,
					   GTK_SELECTION_SINGLE,
					   &eqpresets_save_entry,
					   _("OK"), _("Cancel"),
					   G_CALLBACK(save_ok),
					   G_CALLBACK(save_select),
					   G_CALLBACK(save_activate));
		else
			gtk_window_present(GTK_WINDOW(eqpresets_save_window));
	}
}

void eqpresets_dialog_delete(const EqPresetDialog * dialog,
			     gboolean automatic)
{
	dialog_ctx = *dialog;

	if (automatic)
	{
		if (!eqpresets_delete_auto_window)
			create_list_window(eqp_store_list(dialog->store, TRUE),
					   _("Delete auto-preset"),
					   &eqpresets_delete_auto_window,
					   GTK_SELECTION_MULTIPLE, NULL,
					   _("Delete"), _("Close"),
					   G_CALLBACK(delete_auto_delete),
					   NULL, NULL);
	}
	else
	{
		if (!eqpresets_delete_window)
			create_list_window(eqp_store_list(dialog->store, FALSE),
					   _("Delete preset"),
					   &eqpresets_delete_window,
					   GTK_SELECTION_MULTIPLE, NULL,
					   _("Delete"), _("Close"),
					   G_CALLBACK(delete_delete),
					   NULL, NULL);
	}
}
