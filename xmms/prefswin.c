/*  XMMS - Cross-platform multimedia player
 *  Copyright (C) 1998-2001  Peter Alm, Mikael Alm, Olle Hallnas,
 *                           Thomas Nilsson and 4Front Technologies
 *  Copyright (C) 1999-2003  Haavard Kvaalen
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
#include "libxmms/util.h"
#include "libxmms/titlestring.h"

static GtkWidget *prefswin, *prefswin_notebook, *prefswin_ok;
static GtkWidget *prefswin_audio_ie_cbox;
static GtkWidget *prefswin_audio_iconfig, *prefswin_audio_iabout;
static GtkWidget *prefswin_gplugins_config, *prefswin_gplugins_about;
static GtkWidget *prefswin_gplugins_use_cbox;
static GtkWidget *prefswin_vplugins_use_cbox, *prefswin_vplugins_list;
static GtkWidget *prefswin_vplugins_config, *prefswin_vplugins_about;
static GtkWidget *prefswin_audio_oconfig, *prefswin_audio_oabout;
static GtkWidget *prefswin_eplugins_list, *prefswin_eplugins_config;
static GtkWidget *prefswin_eplugins_about, *prefswin_eplugins_use_cbox;

static GtkWidget *prefswin_options_sd_entry, *prefswin_options_pbs_entry;
	
static GtkWidget *prefswin_options_font_entry, *prefswin_options_font_browse;
static GtkWidget *prefswin_options_fontset, *prefswin_mainwin_font_entry;
static GtkWidget *prefswin_mainwin_xfont, *prefswin_options_mouse_spin;
static gboolean updating_ilist = FALSE, updating_glist = FALSE, updating_vlist = FALSE, updating_elist = FALSE;

static GtkWidget *prefswin_title_entry;
/* The output-plugin chooser: a GtkDropDown where GTK2 had a
 * GtkOptionMenu (its model is filled by add_output_plugins()). */
static GtkWidget *prefswin_audio_odropdown;

extern MenuRow *mainwin_menurow;

extern PButton *playlistwin_shade, *playlistwin_close, *equalizerwin_close;
extern PButton *mainwin_menubtn, *mainwin_minimize, *mainwin_shade, *mainwin_close;
extern TextBox *mainwin_info;
extern gboolean mainwin_focus, equalizerwin_focus, playlistwin_focus;

static gboolean is_opening = FALSE;
static gint selected_oplugin;

static GList *option_list = NULL;

void add_input_plugins(GtkListBox *list);
void add_general_plugins(GtkListBox *list);
void add_vis_plugins(GtkListBox *list);
void add_effect_plugins(GtkListBox *list);
void add_output_plugins(GtkDropDown *omenu);
static void prefswin_options_write_data(void);

/* close-request replaces delete-event: hide the window instead of
 * destroying it, and return TRUE to stop the close. */
static gboolean prefswin_close(GtkWidget * widget, gpointer data)
{
	gtk_widget_hide(prefswin);
	return TRUE;
}

void prefswin_ilist_clicked(GtkListBox * clist, gpointer data)
{
	GtkListBoxRow *row = gtk_list_box_get_selected_row(clist);
	InputPlugin *ip;
	gint index;
	GList *iplist;

	if (row)
	{
		index = gtk_list_box_row_get_index(row);
		iplist = get_input_list();
		ip = g_list_nth(iplist, index)->data;

		gtk_widget_set_sensitive(prefswin_audio_ie_cbox, 1);
		updating_ilist = TRUE;
		gtk_check_button_set_active(GTK_CHECK_BUTTON(prefswin_audio_ie_cbox), (g_list_find(disabled_iplugins, ip) ? FALSE : TRUE));
		updating_ilist = FALSE;

		if (ip->configure != NULL)
			gtk_widget_set_sensitive(prefswin_audio_iconfig, 1);
		else
			gtk_widget_set_sensitive(prefswin_audio_iconfig, 0);

		if (ip->about != NULL)
			gtk_widget_set_sensitive(prefswin_audio_iabout, 1);
		else
			gtk_widget_set_sensitive(prefswin_audio_iabout, 0);
	}
	else
	{
		gtk_widget_set_sensitive(prefswin_audio_iconfig, FALSE);
		gtk_widget_set_sensitive(prefswin_audio_iabout, FALSE);
		gtk_widget_set_sensitive(prefswin_audio_ie_cbox, FALSE);
	}
}

/* The double click GtkCList reported through select_row with
 * event->n_press == 2 arrives as GtkListBox's "row-activated". */
void prefswin_ilist_activated(GtkListBox * clist, GtkListBoxRow * row,
			      gpointer data)
{
	if (row)
		g_signal_emit_by_name(prefswin_audio_iconfig, "clicked");
}

void prefswin_iconfigure(GtkButton * w, gpointer data)
{
	GtkListBoxRow *row = gtk_list_box_get_selected_row(GTK_LIST_BOX(data));

	if (row)
		input_configure(gtk_list_box_row_get_index(row));
}

void prefswin_iabout(GtkButton * w, gpointer data)
{
	GtkListBoxRow *row = gtk_list_box_get_selected_row(GTK_LIST_BOX(data));

	if (row)
		input_about(gtk_list_box_row_get_index(row));
}

void prefswin_oconfigure(GtkWidget * w, gpointer data)
{
	output_configure(selected_oplugin);
}

void prefswin_oabout(GtkWidget * w, gpointer data)
{
	output_about(selected_oplugin);
}

void prefswin_gconfigure(GtkButton * w, gpointer data)
{
	GtkListBoxRow *row = gtk_list_box_get_selected_row(GTK_LIST_BOX(data));

	if (row)
		general_configure(gtk_list_box_row_get_index(row));
}

void prefswin_gabout(GtkButton * w, gpointer data)
{
	GtkListBoxRow *row = gtk_list_box_get_selected_row(GTK_LIST_BOX(data));

	if (row)
		general_about(gtk_list_box_row_get_index(row));
}

void prefswin_glist_clicked(GtkListBox * clist, gpointer data)
{
	GtkListBoxRow *row = gtk_list_box_get_selected_row(clist);
	GeneralPlugin *gp;
	gint index;
	GList *gplist;

	if (row)
	{
		index = gtk_list_box_row_get_index(row);
		gplist = get_general_list();
		gp = g_list_nth(gplist, index)->data;

		gtk_widget_set_sensitive(prefswin_gplugins_use_cbox, 1);
		updating_glist = TRUE;
		gtk_check_button_set_active(GTK_CHECK_BUTTON(prefswin_gplugins_use_cbox), general_enabled(index));
		updating_glist = FALSE;

		if (gp && gp->configure)
			gtk_widget_set_sensitive(prefswin_gplugins_config, 1);
		else
			gtk_widget_set_sensitive(prefswin_gplugins_config, 0);

		if (gp && gp->about)
			gtk_widget_set_sensitive(prefswin_gplugins_about, 1);
		else
			gtk_widget_set_sensitive(prefswin_gplugins_about, 0);
	}
	else
	{
		gtk_widget_set_sensitive(prefswin_gplugins_config, FALSE);
		gtk_widget_set_sensitive(prefswin_gplugins_about, FALSE);
		gtk_widget_set_sensitive(prefswin_gplugins_use_cbox, FALSE);
	}
}

void prefswin_glist_activated(GtkListBox * clist, GtkListBoxRow * row,
			      gpointer data)
{
	if (row)
		g_signal_emit_by_name(prefswin_gplugins_config, "clicked");
}

void prefswin_vconfigure(GtkButton * w, gpointer data)
{
	GtkListBoxRow *row = gtk_list_box_get_selected_row(GTK_LIST_BOX(data));

	if (row)
		vis_configure(gtk_list_box_row_get_index(row));
}

void prefswin_vabout(GtkButton * w, gpointer data)
{
	GtkListBoxRow *row = gtk_list_box_get_selected_row(GTK_LIST_BOX(data));

	if (row)
		vis_about(gtk_list_box_row_get_index(row));
}

void prefswin_vlist_clicked(GtkListBox * clist, gpointer data)
{
	GtkListBoxRow *row = gtk_list_box_get_selected_row(clist);
	VisPlugin *vp;
	gint index;
	GList *vplist;

	if (row)
	{
		index = gtk_list_box_row_get_index(row);
		vplist = get_vis_list();
		vp = g_list_nth(vplist, index)->data;

		gtk_widget_set_sensitive(prefswin_vplugins_use_cbox, 1);
		updating_vlist = TRUE;
		gtk_check_button_set_active(GTK_CHECK_BUTTON(prefswin_vplugins_use_cbox), vis_enabled(index));
		updating_vlist = FALSE;

		if (vp && vp->configure)
			gtk_widget_set_sensitive(prefswin_vplugins_config, 1);
		else
			gtk_widget_set_sensitive(prefswin_vplugins_config, 0);

		if (vp && vp->about)
			gtk_widget_set_sensitive(prefswin_vplugins_about, 1);
		else
			gtk_widget_set_sensitive(prefswin_vplugins_about, 0);
	}
	else
	{
		gtk_widget_set_sensitive(prefswin_vplugins_config, FALSE);
		gtk_widget_set_sensitive(prefswin_vplugins_about, FALSE);
		gtk_widget_set_sensitive(prefswin_vplugins_use_cbox, FALSE);
	}
}

void prefswin_vlist_activated(GtkListBox * clist, GtkListBoxRow * row,
			      gpointer data)
{
	if (row)
		g_signal_emit_by_name(prefswin_vplugins_config, "clicked");
}

void prefswin_econfigure(GtkButton * w, gpointer data)
{
	GtkListBoxRow *row = gtk_list_box_get_selected_row(GTK_LIST_BOX(data));

	if (row)
		effect_configure(gtk_list_box_row_get_index(row));
}

void prefswin_eabout(GtkButton * w, gpointer data)
{
	GtkListBoxRow *row = gtk_list_box_get_selected_row(GTK_LIST_BOX(data));

	if (row)
		effect_about(gtk_list_box_row_get_index(row));
}

void prefswin_elist_clicked(GtkListBox * clist, gpointer data)
{
	GtkListBoxRow *row = gtk_list_box_get_selected_row(clist);
	EffectPlugin *ep;
	gint index;
	GList *eplist;

	if (row)
	{
		index = gtk_list_box_row_get_index(row);
		eplist = get_effect_list();
		ep = g_list_nth(eplist, index)->data;

		gtk_widget_set_sensitive(prefswin_eplugins_use_cbox, 1);
		updating_elist = TRUE;
		gtk_check_button_set_active(GTK_CHECK_BUTTON(prefswin_eplugins_use_cbox), effect_enabled(index));
		updating_elist = FALSE;

		if (ep && ep->configure)
			gtk_widget_set_sensitive(prefswin_eplugins_config, 1);
		else
			gtk_widget_set_sensitive(prefswin_eplugins_config, 0);

		if (ep && ep->about)
			gtk_widget_set_sensitive(prefswin_eplugins_about, 1);
		else
			gtk_widget_set_sensitive(prefswin_eplugins_about, 0);
	}
	else
	{
		gtk_widget_set_sensitive(prefswin_eplugins_config, FALSE);
		gtk_widget_set_sensitive(prefswin_eplugins_about, FALSE);
		gtk_widget_set_sensitive(prefswin_eplugins_use_cbox, FALSE);
	}
}

void prefswin_elist_activated(GtkListBox * clist, GtkListBoxRow * row,
			      gpointer data)
{
	if (row)
		g_signal_emit_by_name(prefswin_eplugins_config, "clicked");
}


void prefswin_rt_callback(GtkCheckButton * w, gpointer data)
{
	if (!gtk_check_button_get_active(w) || is_opening)
		return;

	xmms_show_message(
		_("Warning"),
		_("Realtime priority is a way for XMMS to get a higher\n"
		  "priority  for CPU time.  This might give less \"skips\".\n\n"
		  "This requires that XMMS is run with root privileges and\n"
		  "may, although it's very unusual, lock up your computer.\n"
		  "Running XMMS with root privileges might also have other\n"
		  "security implications.\n\n"
		  "Using this feature is not recommended.\n"
		  "To activate this you need to restart XMMS."),
		_("OK"), FALSE, NULL, NULL);
}

static void prefswin_toggle_wm_decorations(void)
{
	gboolean hide_player = !cfg.player_visible;
	if (hide_player)
		mainwin_real_show();
	gtk_widget_hide(mainwin);
	if (cfg.playlist_visible)
		gtk_widget_hide(playlistwin);
	if (cfg.equalizer_visible)
		gtk_widget_hide(equalizerwin);
	mainwin_recreate();
	equalizerwin_recreate();
	playlistwin_recreate();
	gtk_widget_show(mainwin);
	if (hide_player)
		mainwin_real_hide();
	if (cfg.playlist_visible)
		gtk_widget_show(playlistwin);
	if (cfg.equalizer_visible)
		gtk_widget_show(equalizerwin);
	hint_set_always(cfg.always_on_top);
	hint_set_sticky(cfg.sticky);
	hint_set_skip_winlist(equalizerwin);
	hint_set_skip_winlist(playlistwin);
	gtk_window_set_transient_for(GTK_WINDOW(prefswin), GTK_WINDOW(mainwin));
}

void prefswin_apply_changes(void)
{
	gboolean show_wm_old = cfg.show_wm_decorations;
	g_free(cfg.playlist_font);
	g_free(cfg.mainwin_font);
	g_free(cfg.gentitle_format);
	prefswin_options_write_data();
	cfg.snap_distance = CLAMP(atoi(gtk_editable_get_text(GTK_EDITABLE(prefswin_options_sd_entry))), 0, 1000);
	cfg.playlist_font = g_strdup(gtk_editable_get_text(GTK_EDITABLE(prefswin_options_font_entry)));
	cfg.mainwin_font = g_strdup(gtk_editable_get_text(GTK_EDITABLE(prefswin_mainwin_font_entry)));
	cfg.gentitle_format = g_strdup(gtk_editable_get_text(GTK_EDITABLE(prefswin_title_entry)));
	cfg.pause_between_songs_time = CLAMP(atoi(gtk_editable_get_text(GTK_EDITABLE(prefswin_options_pbs_entry))), 0, 1000);
	cfg.mouse_change = gtk_spin_button_get_value_as_int(GTK_SPIN_BUTTON(prefswin_options_mouse_spin));

	set_current_output_plugin(selected_oplugin);

	equalizerwin_set_scale(EQUALIZER_SCALE);

	if (cfg.dim_titlebar)
	{
		mainwin_menubtn->pb_allow_draw = mainwin_focus;
		mainwin_minimize->pb_allow_draw = mainwin_focus;
		mainwin_shade->pb_allow_draw = mainwin_focus;
		mainwin_close->pb_allow_draw = mainwin_focus;
		equalizerwin_close->pb_allow_draw = equalizerwin_focus;
		playlistwin_shade->pb_allow_draw = playlistwin_focus;
		playlistwin_close->pb_allow_draw = playlistwin_focus;
	}
	else
	{
		mainwin_menubtn->pb_allow_draw = TRUE;
		mainwin_minimize->pb_allow_draw = TRUE;
		mainwin_shade->pb_allow_draw = TRUE;
		mainwin_close->pb_allow_draw = TRUE;
		equalizerwin_close->pb_allow_draw = TRUE;
		playlistwin_shade->pb_allow_draw = TRUE;
		playlistwin_close->pb_allow_draw = TRUE;
	}
	
	if (cfg.get_info_on_load)
		playlist_start_get_info_scan();

	if (mainwin_info->tb_timeout_tag)
	{
		textbox_set_scroll(mainwin_info, FALSE);
		textbox_set_scroll(mainwin_info, TRUE);
	}

	if (show_wm_old != cfg.show_wm_decorations)
		prefswin_toggle_wm_decorations();

	textbox_set_xfont(mainwin_info, cfg.mainwin_use_xfont, cfg.mainwin_font);
	playlist_list_set_font(cfg.playlist_font, cfg.playlist_font_scale);
	playlistwin_update_list();
	mainwin_set_info_text();

	draw_main_window(TRUE);
	draw_playlist_window(TRUE);
	draw_equalizer_window(TRUE);

	save_config();
}

void prefswin_ok_cb(GtkWidget * w, gpointer data)
{
	prefswin_apply_changes();
	gtk_widget_hide(prefswin);
}

void prefswin_cancel_cb(GtkWidget * w, gpointer data)
{
 	gtk_widget_hide(prefswin);
}

void prefswin_apply_cb(GtkWidget * w, gpointer data)
{
	prefswin_apply_changes();
}

/*
 * D8: GtkFontSelectionDialog is gone in GTK4, and ADR-0002 limits
 * playlist/mainwin fonts to bitmap faces the in-process loader can
 * blit, so Browse opens a modal list of exactly those XLFDs instead
 * of a scalable-font picker.
 */
static void prefswin_font_list_response(GtkDialog *dialog, gint response,
					gpointer data)
{
	GtkEntry *entry = data;

	if (response == GTK_RESPONSE_OK)
	{
		GtkListBox *list;
		GtkListBoxRow *row;

		list = g_object_get_data(G_OBJECT(dialog), "bitmap-font-list");
		row = gtk_list_box_get_selected_row(list);
		if (row)
		{
			GtkLabel *label = GTK_LABEL(
				gtk_list_box_row_get_child(row));

			gtk_editable_set_text(GTK_EDITABLE(entry),
					      gtk_label_get_text(label));
		}
	}
	gtk_window_destroy(GTK_WINDOW(dialog));
}

static void prefswin_font_browse_dialog(const gchar *title, GtkEntry *entry)
{
	GtkWidget *dialog, *scroller, *list;
	GList *fonts, *l;
	gint index = 0;
	gint current_row = -1;

	dialog = gtk_dialog_new_with_buttons(title, NULL,
					     GTK_DIALOG_MODAL |
					     GTK_DIALOG_DESTROY_WITH_PARENT,
					     _("_Cancel"), GTK_RESPONSE_CANCEL,
					     _("_OK"), GTK_RESPONSE_OK,
					     NULL);
	list = gtk_list_box_new();
	gtk_list_box_set_selection_mode(GTK_LIST_BOX(list),
					GTK_SELECTION_SINGLE);
	fonts = bitmap_font_list();
	for (l = fonts; l; l = l->next)
	{
		GtkWidget *row = gtk_label_new((gchar *) l->data);

		gtk_label_set_xalign(GTK_LABEL(row), 0.0);
		gtk_list_box_append(GTK_LIST_BOX(list), row);
		if (g_ascii_strcasecmp((gchar *) l->data,
				       gtk_editable_get_text(GTK_EDITABLE(entry))) == 0)
			current_row = index;
		index++;
	}
	g_list_free_full(fonts, g_free);
	if (current_row >= 0)
		gtk_list_box_select_row(GTK_LIST_BOX(list),
					gtk_list_box_get_row_at_index(
						GTK_LIST_BOX(list),
						current_row));

	scroller = gtk_scrolled_window_new();
	gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(scroller), list);
	gtk_widget_set_size_request(scroller, 420, 300);
	gtk_box_append(GTK_BOX(gtk_dialog_get_content_area(
				GTK_DIALOG(dialog))), scroller);

	g_object_set_data(G_OBJECT(dialog), "bitmap-font-list", list);
	g_signal_connect(dialog, "response",
			 G_CALLBACK(prefswin_font_list_response), entry);
	gtk_widget_show(dialog);
}

void prefswin_font_browse_cb(GtkWidget * w, gpointer data)
{
	(void) w;
	(void) data;
	prefswin_font_browse_dialog(_("Select playlist font:"),
				    GTK_ENTRY(prefswin_options_font_entry));
}

void prefswin_mainwin_font_browse_cb(GtkWidget * w, gpointer data)
{
	(void) w;
	(void) data;
	prefswin_font_browse_dialog(_("Select main window font:"),
				    GTK_ENTRY(prefswin_mainwin_font_entry));
}

/* The list's scroll position lives on the scrolled window that holds
 * it: gtk_clist_get_vadjustment() had it directly. */
static GtkAdjustment *prefswin_list_vadjustment(GtkListBox * list)
{
	return gtk_scrolled_window_get_vadjustment(
		GTK_SCROLLED_WINDOW(gtk_widget_get_parent(GTK_WIDGET(list))));
}

/* Re-select the row a refill dropped, if there was one. */
static void prefswin_list_reselect(GtkListBox * list, gint sel)
{
	GtkListBoxRow *row;

	if (sel == -1)
		return;
	row = gtk_list_box_get_row_at_index(list, sel);
	if (row)
		gtk_list_box_select_row(list, row);
}

void prefswin_gplugins_use_cb(GtkCheckButton * w, gpointer data)
{
	gint sel;
	GtkAdjustment *adj;
	gfloat pos;
	GtkListBox *list = GTK_LIST_BOX(data);
	GtkListBoxRow *row = gtk_list_box_get_selected_row(list);

	if (!row || updating_glist)
		return;

	sel = gtk_list_box_row_get_index(row);

	enable_general_plugin(sel, gtk_check_button_get_active(w));
	adj = prefswin_list_vadjustment(list);
	pos = gtk_adjustment_get_value(adj);
	add_general_plugins(list);
	gtk_adjustment_set_value(adj, pos);
	prefswin_list_reselect(list, sel);
}

void prefswin_vplugins_rescan(void)
{
	gint sel;
	GtkAdjustment *adj;
	gfloat pos;
	GtkListBox *list = GTK_LIST_BOX(prefswin_vplugins_list);
	GtkListBoxRow *row = gtk_list_box_get_selected_row(list);

	sel = row ? gtk_list_box_row_get_index(row) : -1;
	adj = prefswin_list_vadjustment(list);
	pos = gtk_adjustment_get_value(adj);
	add_vis_plugins(list);
	gtk_adjustment_set_value(adj, pos);
	prefswin_list_reselect(list, sel);
}

void prefswin_vplugins_use_cb(GtkCheckButton * w, gpointer data)
{
	gint sel;
	GtkListBox *list = GTK_LIST_BOX(data);
	GtkListBoxRow *row = gtk_list_box_get_selected_row(list);

	if (!row || updating_vlist)
		return;

	sel = gtk_list_box_row_get_index(row);

	enable_vis_plugin(sel, gtk_check_button_get_active(w));

	prefswin_vplugins_rescan();
}

void prefswin_eplugins_rescan(void)
{
	gint sel;
	GtkAdjustment *adj;
	gfloat pos;
	GtkListBox *list = GTK_LIST_BOX(prefswin_eplugins_list);
	GtkListBoxRow *row = gtk_list_box_get_selected_row(list);

	sel = row ? gtk_list_box_row_get_index(row) : -1;
	adj = prefswin_list_vadjustment(list);
	pos = gtk_adjustment_get_value(adj);
	add_effect_plugins(list);
	gtk_adjustment_set_value(adj, pos);
	prefswin_list_reselect(list, sel);
}

void prefswin_eplugins_use_cb(GtkCheckButton * w, gpointer data)
{
	gint sel;
	GtkListBox *list = GTK_LIST_BOX(data);
	GtkListBoxRow *row = gtk_list_box_get_selected_row(list);

	if (!row || updating_elist)
		return;
	sel = gtk_list_box_row_get_index(row);
	enable_effect_plugin(sel, gtk_check_button_get_active(w));
	prefswin_eplugins_rescan();
}

void prefswin_ip_toggled(GtkCheckButton * w, gpointer data)
{
	InputPlugin *selected;
	gint sel;
	GtkAdjustment *adj;
	gfloat pos;
	GtkListBox *list = GTK_LIST_BOX(data);
	GtkListBoxRow *row = gtk_list_box_get_selected_row(list);

	if (!row || updating_ilist)
		return;

	sel = gtk_list_box_row_get_index(row);

	selected = (InputPlugin *) (g_list_nth(get_input_list(), sel)->data);

	if (!gtk_check_button_get_active(w))
		disabled_iplugins = g_list_append(disabled_iplugins, selected);
	else if (g_list_find(disabled_iplugins, selected))
		disabled_iplugins = g_list_remove(disabled_iplugins, selected);
	adj = prefswin_list_vadjustment(list);
	pos = gtk_adjustment_get_value(adj);
	add_input_plugins(list);
	gtk_adjustment_set_value(adj, pos);
	prefswin_list_reselect(list, sel);
}

static GtkWidget * prefswin_option_new(gboolean * cfg)
{
	struct option_info *info;
	info = g_malloc(sizeof(struct option_info));
	info->button = gtk_check_button_new();
	info->cfg = cfg;
	option_list = g_list_prepend(option_list, info);

	return info->button;
}

static GtkWidget * prefswin_option_new_with_label(gboolean * cfg, char * label)
{
	GtkWidget *buttonw;
	buttonw = prefswin_option_new(cfg);
	/* GTK2 built the label as the button's child; GTK4 gives the
	 * check button a label property instead. */
	gtk_check_button_set_label(GTK_CHECK_BUTTON(buttonw), label);

	return buttonw;
}

static GtkWidget * prefswin_option_new_with_label_to_table(gboolean * cfg, char * label, GtkGrid * grid, int x, int y)
{
	GtkWidget *buttonw;
	buttonw = prefswin_option_new_with_label(cfg, label);
	gtk_grid_attach(grid, buttonw, x, y, 1, 1);

	return buttonw;
}

static GtkWidget * prefswin_radio_new(gboolean *cfg, GtkCheckButton *group)
{
	struct option_info *info;
	GtkWidget *button = gtk_check_button_new();
	/* gtk_radio_button_new_from_widget(): grouped check buttons are
	 * GTK4's radio buttons. The first button starts ungrouped and
	 * becomes the group's source as soon as the next one joins it. */
	if (group)
		gtk_check_button_set_group(GTK_CHECK_BUTTON(button), group);
	if (cfg != NULL)
	{
		info = g_malloc(sizeof(struct option_info));
		info->button = button;
		info->cfg = cfg;
		option_list = g_list_prepend(option_list, info);
	}

	return button;
}

static GtkWidget * prefswin_radio_new_with_label(gboolean *cfg, GtkCheckButton *group, char *label)
{
	GtkWidget *buttonw;
	buttonw = prefswin_radio_new(cfg, group);
	gtk_check_button_set_label(GTK_CHECK_BUTTON(buttonw), label);

	return buttonw;
}

static void prefswin_options_read_data(void)
{
	GList *node;

	for (node = option_list; node; node = g_list_next(node))
	{
		struct option_info *info = node->data;
		gtk_check_button_set_active(GTK_CHECK_BUTTON(info->button), *(info->cfg));
	}
}

static void prefswin_options_write_data(void)
{
	GList *node;

	for (node = option_list; node; node = g_list_next(node))
	{
		struct option_info *info = node->data;
		*(info->cfg) = gtk_check_button_get_active(GTK_CHECK_BUTTON(info->button));
	}
}

/* gtk_box_pack_start()'s expand/fill/padding triplet becomes append
 * plus the expand flags and margins on the child. */
static void prefswin_pack_start(GtkBox * box, GtkWidget * child,
				gboolean expand, gint padding)
{
	gtk_box_append(box, child);
	if (expand)
	{
		gtk_widget_set_hexpand(child, TRUE);
		gtk_widget_set_vexpand(child, TRUE);
	}
	if (padding)
	{
		gtk_widget_set_margin_start(child, padding);
		gtk_widget_set_margin_end(child, padding);
		gtk_widget_set_margin_top(child, padding);
		gtk_widget_set_margin_bottom(child, padding);
	}
}

/* gtk_container_border_width() becomes margins on the container's
 * child. */
static void prefswin_margins(GtkWidget * widget, gint space)
{
	gtk_widget_set_margin_start(widget, space);
	gtk_widget_set_margin_end(widget, space);
	gtk_widget_set_margin_top(widget, space);
	gtk_widget_set_margin_bottom(widget, space);
}

void create_prefs_window(void)
{
	GtkWidget *prefswin_audio_vbox;
	GtkWidget *prefswin_audio_ilist, *prefswin_audio_iframe, *prefswin_audio_ivbox;
	GtkWidget *prefswin_audio_ihbox, *prefswin_audio_ihbbox;
	GtkWidget *prefswin_audio_oframe, *prefswin_audio_ovbox, *prefswin_audio_olist;
	GtkWidget *prefswin_audio_ohbox, *prefswin_eplugins_vbox;
	GtkWidget *prefswin_eplugins_frame, *prefswin_eplugins_hbox;
	GtkWidget *prefswin_eplugins_hbbox, *prefswin_gplugins_hbbox;
	GtkWidget *prefswin_gplugins_frame, *prefswin_gplugins_vbox;
	GtkWidget *prefswin_gplugins_hbox, *prefswin_gplugins_list;

	GtkWidget *prefswin_vplugins_box, *prefswin_vplugins_vbox;
	GtkWidget *prefswin_vplugins_frame, *prefswin_vplugins_hbox;
	GtkWidget *prefswin_vplugins_hbbox;

	GtkWidget *prefswin_options_frame, *prefswin_options_vbox;
	GtkWidget *prefswin_mainwin_frame, *prefswin_mainwin_vbox;
	GtkWidget *prefswin_fonts_vbox, *prefswin_fonts_playlist_frame;
	GtkWidget *prefswin_fonts_options_vbox, *prefswin_fonts_options_frame;
	GtkWidget *prefswin_mainwin_font_hbox, *prefswin_mainwin_font_browse;
	GtkWidget *scrolled_win;
	GtkWidget *prefswin_vbox, *prefswin_hbox, *prefswin_cancel, *prefswin_apply;

	GtkWidget *prefswin_title_frame, *prefswin_title_vbox;
	GtkWidget *prefswin_title_hbox, *prefswin_title_vbox2;

	GtkWidget *options_grid;
	GtkWidget *options_giop, *options_giod, *options_giol, *options_rt;
	GtkWidget *options_sw, *options_sw_box;
	GtkWidget *options_pbs, *options_pbs_box;
	GtkWidget *options_pbs_label2, *options_sd_label;
	GtkWidget *options_gi_box, *options_gi_label;
	GtkWidget *options_font_hbox, *options_font_vbox;
	GtkWidget *options_mouse_box, *options_mouse_label;
	GtkAdjustment *options_mouse_adj;
	GtkWidget *prefswin_title_desc, *prefswin_title_label, *prefswin_moreinfo_label, *opt;
	GtkWidget *header;

	prefswin = gtk_window_new();
	gtk_window_set_title(GTK_WINDOW(prefswin), _("Preferences"));
	gtk_window_set_resizable(GTK_WINDOW(prefswin), FALSE);
	gtk_window_set_transient_for(GTK_WINDOW(prefswin), GTK_WINDOW(mainwin));
	widget_connect_close(prefswin, prefswin_close, NULL);

	prefswin_vbox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 10);
	prefswin_margins(prefswin_vbox, 10);
	gtk_window_set_child(GTK_WINDOW(prefswin), prefswin_vbox);
	prefswin_notebook = gtk_notebook_new();
	prefswin_pack_start(GTK_BOX(prefswin_vbox), prefswin_notebook, TRUE, 0);

	/*
	 * Audio I/O Page
	 */

	prefswin_audio_vbox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);

	/*
	 * Input plugins
	 */

	prefswin_audio_iframe = gtk_frame_new(_("Input Plugins"));
	prefswin_pack_start(GTK_BOX(prefswin_audio_vbox), prefswin_audio_iframe, TRUE, 0);

	prefswin_audio_ivbox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 5);
	prefswin_margins(prefswin_audio_ivbox, 5);
	gtk_frame_set_child(GTK_FRAME(prefswin_audio_iframe), prefswin_audio_ivbox);

	/* GtkCList's column title becomes a plain header label. */
	header = gtk_label_new(_("Input plugins"));
	gtk_widget_set_halign(header, GTK_ALIGN_START);
	gtk_box_append(GTK_BOX(prefswin_audio_ivbox), header);
	prefswin_audio_ilist = gtk_list_box_new();
	gtk_list_box_set_selection_mode(GTK_LIST_BOX(prefswin_audio_ilist), GTK_SELECTION_SINGLE);
	/* GTK2 wired select_row AND unselect_row to this handler, so the
	 * list-level selected-rows-changed carries both (a GtkListBox has
	 * no selection-changed). Configure-on-double-click stays on
	 * row-activated below, pinned to the second click like the
	 * reference's GDK_2BUTTON_PRESS branch. */
	gtk_list_box_set_activate_on_single_click(GTK_LIST_BOX(prefswin_audio_ilist), FALSE);
	g_signal_connect(prefswin_audio_ilist, "selected-rows-changed",
			 G_CALLBACK(prefswin_ilist_clicked), NULL);
	g_signal_connect(prefswin_audio_ilist, "row-activated",
			 G_CALLBACK(prefswin_ilist_activated), NULL);
	scrolled_win = gtk_scrolled_window_new();
	gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(scrolled_win), GTK_POLICY_AUTOMATIC, GTK_POLICY_ALWAYS);
	gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(scrolled_win), prefswin_audio_ilist);
	prefswin_margins(scrolled_win, 5);
	gtk_widget_set_size_request(scrolled_win, -1, 80);
	prefswin_pack_start(GTK_BOX(prefswin_audio_ivbox), scrolled_win, TRUE, 0);

	prefswin_audio_ihbox = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
	prefswin_pack_start(GTK_BOX(prefswin_audio_ivbox), prefswin_audio_ihbox, FALSE, 5);

	/* gtk_hbutton_box_new() + GTK_BUTTONBOX_START becomes a
	 * homogeneous box aligned to the start. */
	prefswin_audio_ihbbox = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
	gtk_box_set_homogeneous(GTK_BOX(prefswin_audio_ihbbox), TRUE);
	gtk_widget_set_halign(prefswin_audio_ihbbox, GTK_ALIGN_START);
	prefswin_pack_start(GTK_BOX(prefswin_audio_ihbox), prefswin_audio_ihbbox, TRUE, 0);

	prefswin_audio_iconfig = gtk_button_new_with_label(_("Configure"));
	g_signal_connect(prefswin_audio_iconfig, "clicked", G_CALLBACK(prefswin_iconfigure), prefswin_audio_ilist);
	prefswin_pack_start(GTK_BOX(prefswin_audio_ihbbox), prefswin_audio_iconfig, TRUE, 0);
	prefswin_audio_iabout = gtk_button_new_with_label(_("About"));
	g_signal_connect(prefswin_audio_iabout, "clicked", G_CALLBACK(prefswin_iabout), prefswin_audio_ilist);
	prefswin_pack_start(GTK_BOX(prefswin_audio_ihbbox), prefswin_audio_iabout, TRUE, 0);

	prefswin_audio_ie_cbox = gtk_check_button_new_with_label(_("Enable plugin"));
	g_signal_connect(prefswin_audio_ie_cbox, "toggled", G_CALLBACK(prefswin_ip_toggled), prefswin_audio_ilist);
	prefswin_pack_start(GTK_BOX(prefswin_audio_ihbox), prefswin_audio_ie_cbox, FALSE, 10);

	/*
	 * Output plugin
	 */

	prefswin_audio_oframe = gtk_frame_new(_("Output Plugin"));
	prefswin_pack_start(GTK_BOX(prefswin_audio_vbox), prefswin_audio_oframe, FALSE, 0);

	prefswin_audio_ovbox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 10);
	prefswin_margins(prefswin_audio_ovbox, 5);
	gtk_frame_set_child(GTK_FRAME(prefswin_audio_oframe), prefswin_audio_ovbox);

	/* GtkOptionMenu becomes a GtkDropDown; add_output_plugins()
	 * fills its model. */
	prefswin_audio_olist = gtk_drop_down_new(NULL, NULL);
	prefswin_pack_start(GTK_BOX(prefswin_audio_ovbox), prefswin_audio_olist, TRUE, 0);

	prefswin_audio_ohbox = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
	gtk_box_set_homogeneous(GTK_BOX(prefswin_audio_ohbox), TRUE);
	gtk_widget_set_halign(prefswin_audio_ohbox, GTK_ALIGN_START);
	prefswin_pack_start(GTK_BOX(prefswin_audio_ovbox), prefswin_audio_ohbox, FALSE, 6);

	prefswin_audio_oconfig = gtk_button_new_with_label(_("Configure"));
	g_signal_connect(prefswin_audio_oconfig, "clicked", G_CALLBACK(prefswin_oconfigure), NULL);
	prefswin_pack_start(GTK_BOX(prefswin_audio_ohbox), prefswin_audio_oconfig, TRUE, 0);

	prefswin_audio_oabout = gtk_button_new_with_label(_("About"));
	g_signal_connect(prefswin_audio_oabout, "clicked", G_CALLBACK(prefswin_oabout), NULL);
	prefswin_pack_start(GTK_BOX(prefswin_audio_ohbox), prefswin_audio_oabout, TRUE, 0);

	gtk_notebook_append_page(GTK_NOTEBOOK(prefswin_notebook), prefswin_audio_vbox, gtk_label_new(_("Audio I/O Plugins")));

	/*
	 * Effect plugins
	 */

	prefswin_eplugins_frame = gtk_frame_new(_("Effects Plugins"));

	prefswin_eplugins_vbox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 10);
	prefswin_margins(prefswin_eplugins_vbox, 5);
	gtk_frame_set_child(GTK_FRAME(prefswin_eplugins_frame), prefswin_eplugins_vbox);

	header = gtk_label_new(_("Effects plugins"));
	gtk_widget_set_halign(header, GTK_ALIGN_START);
	gtk_box_append(GTK_BOX(prefswin_eplugins_vbox), header);
	prefswin_eplugins_list = gtk_list_box_new();
	gtk_list_box_set_selection_mode(GTK_LIST_BOX(prefswin_eplugins_list), GTK_SELECTION_SINGLE);
	gtk_list_box_set_activate_on_single_click(GTK_LIST_BOX(prefswin_eplugins_list), FALSE);
	g_signal_connect(prefswin_eplugins_list, "selected-rows-changed",
			 G_CALLBACK(prefswin_elist_clicked), NULL);
	g_signal_connect(prefswin_eplugins_list, "row-activated",
			 G_CALLBACK(prefswin_elist_activated), NULL);
	scrolled_win = gtk_scrolled_window_new();
	gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(scrolled_win), GTK_POLICY_AUTOMATIC, GTK_POLICY_ALWAYS);
	gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(scrolled_win), prefswin_eplugins_list);
	prefswin_margins(scrolled_win, 5);
	prefswin_pack_start(GTK_BOX(prefswin_eplugins_vbox), scrolled_win, TRUE, 0);

	prefswin_eplugins_hbox = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
	prefswin_pack_start(GTK_BOX(prefswin_eplugins_vbox), prefswin_eplugins_hbox, FALSE, 5);

	prefswin_eplugins_hbbox = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
	gtk_box_set_homogeneous(GTK_BOX(prefswin_eplugins_hbbox), TRUE);
	gtk_widget_set_halign(prefswin_eplugins_hbbox, GTK_ALIGN_START);
	prefswin_pack_start(GTK_BOX(prefswin_eplugins_hbox), prefswin_eplugins_hbbox, TRUE, 0);

	prefswin_eplugins_config = gtk_button_new_with_label(_("Configure"));
	g_signal_connect(prefswin_eplugins_config, "clicked", G_CALLBACK(prefswin_econfigure), prefswin_eplugins_list);
	prefswin_pack_start(GTK_BOX(prefswin_eplugins_hbbox), prefswin_eplugins_config, TRUE, 0);

	prefswin_eplugins_about = gtk_button_new_with_label(_("About"));
	g_signal_connect(prefswin_eplugins_about, "clicked", G_CALLBACK(prefswin_eabout), prefswin_eplugins_list);
	prefswin_pack_start(GTK_BOX(prefswin_eplugins_hbbox), prefswin_eplugins_about, TRUE, 0);

	prefswin_eplugins_use_cbox = gtk_check_button_new_with_label(_("Enable plugin"));
	g_signal_connect(prefswin_eplugins_use_cbox, "toggled", G_CALLBACK(prefswin_eplugins_use_cb), prefswin_eplugins_list);
	prefswin_pack_start(GTK_BOX(prefswin_eplugins_hbox), prefswin_eplugins_use_cbox, FALSE, 10);

	gtk_notebook_append_page(GTK_NOTEBOOK(prefswin_notebook), prefswin_eplugins_frame, gtk_label_new(_("Effects Plugins")));

	/*
	 * General plugins
	 */

	prefswin_gplugins_frame = gtk_frame_new(_("General Plugins"));

	prefswin_gplugins_vbox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 10);
	prefswin_margins(prefswin_gplugins_vbox, 5);
	gtk_frame_set_child(GTK_FRAME(prefswin_gplugins_frame), prefswin_gplugins_vbox);

	header = gtk_label_new(_("General plugins"));
	gtk_widget_set_halign(header, GTK_ALIGN_START);
	gtk_box_append(GTK_BOX(prefswin_gplugins_vbox), header);
	prefswin_gplugins_list = gtk_list_box_new();
	gtk_list_box_set_selection_mode(GTK_LIST_BOX(prefswin_gplugins_list), GTK_SELECTION_SINGLE);
	gtk_list_box_set_activate_on_single_click(GTK_LIST_BOX(prefswin_gplugins_list), FALSE);
	g_signal_connect(prefswin_gplugins_list, "selected-rows-changed",
			 G_CALLBACK(prefswin_glist_clicked), NULL);
	g_signal_connect(prefswin_gplugins_list, "row-activated",
			 G_CALLBACK(prefswin_glist_activated), NULL);
	scrolled_win = gtk_scrolled_window_new();
	gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(scrolled_win), GTK_POLICY_AUTOMATIC, GTK_POLICY_ALWAYS);
	gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(scrolled_win), prefswin_gplugins_list);
	prefswin_margins(scrolled_win, 5);
	prefswin_pack_start(GTK_BOX(prefswin_gplugins_vbox), scrolled_win, TRUE, 0);

	prefswin_gplugins_hbox = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
	prefswin_pack_start(GTK_BOX(prefswin_gplugins_vbox), prefswin_gplugins_hbox, FALSE, 5);

	prefswin_gplugins_hbbox = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
	gtk_box_set_homogeneous(GTK_BOX(prefswin_gplugins_hbbox), TRUE);
	gtk_widget_set_halign(prefswin_gplugins_hbbox, GTK_ALIGN_START);
	prefswin_pack_start(GTK_BOX(prefswin_gplugins_hbox), prefswin_gplugins_hbbox, TRUE, 0);

	prefswin_gplugins_config = gtk_button_new_with_label(_("Configure"));
	g_signal_connect(prefswin_gplugins_config, "clicked", G_CALLBACK(prefswin_gconfigure), prefswin_gplugins_list);
	prefswin_pack_start(GTK_BOX(prefswin_gplugins_hbbox), prefswin_gplugins_config, TRUE, 0);

	prefswin_gplugins_about = gtk_button_new_with_label(_("About"));
	g_signal_connect(prefswin_gplugins_about, "clicked", G_CALLBACK(prefswin_gabout), prefswin_gplugins_list);
	prefswin_pack_start(GTK_BOX(prefswin_gplugins_hbbox), prefswin_gplugins_about, TRUE, 0);

	prefswin_gplugins_use_cbox = gtk_check_button_new_with_label(_("Enable plugin"));
	g_signal_connect(prefswin_gplugins_use_cbox, "toggled", G_CALLBACK(prefswin_gplugins_use_cb), prefswin_gplugins_list);
	prefswin_pack_start(GTK_BOX(prefswin_gplugins_hbox), prefswin_gplugins_use_cbox, FALSE, 10);

	gtk_notebook_append_page(GTK_NOTEBOOK(prefswin_notebook), prefswin_gplugins_frame, gtk_label_new(_("General Plugins")));

	/*
	 * Visualization plugins page
	 */

	prefswin_vplugins_box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);

	prefswin_vplugins_frame = gtk_frame_new(_("Visualization Plugins"));
	prefswin_pack_start(GTK_BOX(prefswin_vplugins_box), prefswin_vplugins_frame, TRUE, 0);

	prefswin_vplugins_vbox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 10);
	prefswin_margins(prefswin_vplugins_vbox, 5);
	gtk_frame_set_child(GTK_FRAME(prefswin_vplugins_frame), prefswin_vplugins_vbox);

	header = gtk_label_new(_("Visualization plugins"));
	gtk_widget_set_halign(header, GTK_ALIGN_START);
	gtk_box_append(GTK_BOX(prefswin_vplugins_vbox), header);
	prefswin_vplugins_list = gtk_list_box_new();
	gtk_list_box_set_selection_mode(GTK_LIST_BOX(prefswin_vplugins_list), GTK_SELECTION_SINGLE);
	gtk_list_box_set_activate_on_single_click(GTK_LIST_BOX(prefswin_vplugins_list), FALSE);
	g_signal_connect(prefswin_vplugins_list, "selected-rows-changed",
			 G_CALLBACK(prefswin_vlist_clicked), NULL);
	g_signal_connect(prefswin_vplugins_list, "row-activated",
			 G_CALLBACK(prefswin_vlist_activated), NULL);

	scrolled_win = gtk_scrolled_window_new();
	gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(scrolled_win), GTK_POLICY_AUTOMATIC, GTK_POLICY_ALWAYS);
	gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(scrolled_win), prefswin_vplugins_list);
	prefswin_margins(scrolled_win, 5);
	prefswin_pack_start(GTK_BOX(prefswin_vplugins_vbox), scrolled_win, TRUE, 0);

	prefswin_vplugins_hbox = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
	prefswin_pack_start(GTK_BOX(prefswin_vplugins_vbox), prefswin_vplugins_hbox, FALSE, 5);

	prefswin_vplugins_hbbox = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
	gtk_box_set_homogeneous(GTK_BOX(prefswin_vplugins_hbbox), TRUE);
	gtk_widget_set_halign(prefswin_vplugins_hbbox, GTK_ALIGN_START);
	prefswin_pack_start(GTK_BOX(prefswin_vplugins_hbox), prefswin_vplugins_hbbox, TRUE, 0);

	prefswin_vplugins_config = gtk_button_new_with_label(_("Configure"));
	g_signal_connect(prefswin_vplugins_config, "clicked", G_CALLBACK(prefswin_vconfigure), prefswin_vplugins_list);
	prefswin_pack_start(GTK_BOX(prefswin_vplugins_hbbox), prefswin_vplugins_config, TRUE, 0);

	prefswin_vplugins_about = gtk_button_new_with_label(_("About"));
	g_signal_connect(prefswin_vplugins_about, "clicked", G_CALLBACK(prefswin_vabout), prefswin_vplugins_list);
	prefswin_pack_start(GTK_BOX(prefswin_vplugins_hbbox), prefswin_vplugins_about, TRUE, 0);

	prefswin_vplugins_use_cbox = gtk_check_button_new_with_label(_("Enable plugin"));
	g_signal_connect(prefswin_vplugins_use_cbox, "toggled", G_CALLBACK(prefswin_vplugins_use_cb), prefswin_vplugins_list);
	prefswin_pack_start(GTK_BOX(prefswin_vplugins_hbox), prefswin_vplugins_use_cbox, FALSE, 10);

	gtk_notebook_append_page(GTK_NOTEBOOK(prefswin_notebook), prefswin_vplugins_box, gtk_label_new(_("Visualization Plugins")));

	/*
	 * Options page
	 */

	prefswin_options_vbox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
	prefswin_options_frame = gtk_frame_new(_("Options"));
	prefswin_pack_start(GTK_BOX(prefswin_options_vbox), prefswin_options_frame, FALSE, 0);

	/* gtk_table_new(10, 2, FALSE) + attach_defaults becomes a grid
	 * with the same column/row coordinates. */
	options_grid = gtk_grid_new();
	gtk_grid_set_column_spacing(GTK_GRID(options_grid), 10);
	gtk_grid_set_row_spacing(GTK_GRID(options_grid), 2);
	prefswin_margins(options_grid, 5);
	gtk_frame_set_child(GTK_FRAME(prefswin_options_frame), options_grid);

	options_gi_box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 3);
	options_gi_label = gtk_label_new(_("Read info on"));
	gtk_box_append(GTK_BOX(options_gi_box), options_gi_label);
	options_giop = prefswin_radio_new_with_label(NULL, NULL, _("play"));
	gtk_widget_set_tooltip_text(options_giop, _("Read song title and length only when starting to play"));
	gtk_box_append(GTK_BOX(options_gi_box), options_giop);
	options_giod = prefswin_radio_new_with_label(&cfg.get_info_on_demand, GTK_CHECK_BUTTON(options_giop), _("demand"));
	gtk_widget_set_tooltip_text(options_giod, _("Read song title and length when the song is visible in the playlist"));
	gtk_box_append(GTK_BOX(options_gi_box), options_giod);
	options_giol = prefswin_radio_new_with_label(&cfg.get_info_on_load, GTK_CHECK_BUTTON(options_giop), _("load"));
	gtk_widget_set_tooltip_text(options_giol, _("Read song title and length as soon as the song is loaded to the playlist"));
	gtk_box_append(GTK_BOX(options_gi_box), options_giol);
	gtk_grid_attach(GTK_GRID(options_grid), options_gi_box, 0, 0, 1, 1);
	prefswin_option_new_with_label_to_table(&cfg.allow_multiple_instances, _("Allow multiple instances"), GTK_GRID(options_grid), 1, 0);

	prefswin_option_new_with_label_to_table(&cfg.convert_twenty, _("Convert %20 to space"), GTK_GRID(options_grid), 0, 1);
	opt = prefswin_option_new_with_label_to_table(&cfg.always_show_cb, _("Always show clutterbar"), GTK_GRID(options_grid), 1, 1);
	gtk_widget_set_tooltip_text(opt, _("The \"clutterbar\" is the row of buttons at the left side of the main window"));

	prefswin_option_new_with_label_to_table(&cfg.convert_underscore, _("Convert underscore to space"), GTK_GRID(options_grid), 0, 2);
	prefswin_option_new_with_label_to_table(&cfg.save_window_position, _("Save window positions"), GTK_GRID(options_grid), 1, 2);

	prefswin_option_new_with_label_to_table(&cfg.dim_titlebar, _("Dim titlebar when inactive"), GTK_GRID(options_grid), 0, 3);
	prefswin_option_new_with_label_to_table(&cfg.show_numbers_in_pl, _("Show numbers in playlist"), GTK_GRID(options_grid), 1, 3);

	prefswin_option_new_with_label_to_table(&cfg.sort_jump_to_file, _("Sort \"Jump to file\" alphabetically"), GTK_GRID(options_grid), 0, 4);
	prefswin_option_new_with_label_to_table(&cfg.eq_doublesize_linked, _("Equalizer doublesize linked"), GTK_GRID(options_grid), 1, 4);

	options_rt = prefswin_option_new_with_label_to_table(&cfg.use_realtime, _("Use realtime priority when available"), GTK_GRID(options_grid), 0, 5);
	gtk_widget_set_tooltip_text(options_rt, _("Run XMMS with higher priority (not recommended)"));
	g_signal_connect(options_rt, "toggled", G_CALLBACK(prefswin_rt_callback), NULL);
	prefswin_option_new_with_label_to_table(&cfg.smooth_title_scroll, _("Smooth title scroll"), GTK_GRID(options_grid), 1, 5);

	/* The composite checkbox rows (GTK2: a box inside the check
	 * button) become a row of checkbox plus entry: GTK4's check
	 * button takes no arbitrary child that stays clickable. */
	options_pbs_box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 5);
	options_pbs = prefswin_option_new(&cfg.pause_between_songs);
	gtk_check_button_set_label(GTK_CHECK_BUTTON(options_pbs), _("Pause between songs for"));
	gtk_box_append(GTK_BOX(options_pbs_box), options_pbs);
	prefswin_options_pbs_entry = gtk_entry_new();
	gtk_entry_set_max_length(GTK_ENTRY(prefswin_options_pbs_entry), 3);
	gtk_widget_set_size_request(prefswin_options_pbs_entry, 30, -1);
	gtk_box_append(GTK_BOX(options_pbs_box), prefswin_options_pbs_entry);
	options_pbs_label2 = gtk_label_new(_("seconds"));
	gtk_box_append(GTK_BOX(options_pbs_box), options_pbs_label2);
	gtk_grid_attach(GTK_GRID(options_grid), options_pbs_box, 0, 6, 1, 1);

	options_sw_box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 5);
	options_sw = prefswin_option_new(&cfg.snap_windows);
	gtk_check_button_set_label(GTK_CHECK_BUTTON(options_sw), _("Snap windows at"));
	gtk_widget_set_tooltip_text(options_sw,
				    _("When moving windows around, snap them "
				      "together, and towards screen edges at "
				      "this distance"));
	gtk_box_append(GTK_BOX(options_sw_box), options_sw);
	prefswin_options_sd_entry = gtk_entry_new();
	gtk_entry_set_max_length(GTK_ENTRY(prefswin_options_sd_entry), 3);
	gtk_widget_set_size_request(prefswin_options_sd_entry, 30, -1);
	gtk_box_append(GTK_BOX(options_sw_box), prefswin_options_sd_entry);
	options_sd_label = gtk_label_new(_("pixels"));
	gtk_box_append(GTK_BOX(options_sw_box), options_sd_label);
	gtk_grid_attach(GTK_GRID(options_grid), options_sw_box, 1, 6, 1, 1);

	prefswin_option_new_with_label_to_table(&cfg.show_wm_decorations,
						_("Show window manager decorations"),
						GTK_GRID(options_grid), 0, 7);
	opt = prefswin_option_new_with_label_to_table(
		&cfg.use_backslash_as_dir_delimiter,
		_("Use \'\\\' as a directory delimiter"),
		GTK_GRID(options_grid), 1, 7);
	gtk_widget_set_tooltip_text(opt,
			     _("Recommended if you want to load playlists "
			       "that were created in MS Windows"));

	options_mouse_box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 5);
	options_mouse_label = gtk_label_new(_("Mouse Wheel adjusts Volume by (%)"));
	gtk_box_append(GTK_BOX(options_mouse_box), options_mouse_label);
	options_mouse_adj = gtk_adjustment_new(cfg.mouse_change, 1, 100, 1, 1, 1);
	prefswin_options_mouse_spin = gtk_spin_button_new(GTK_ADJUSTMENT(options_mouse_adj), 1, 0);
	gtk_widget_set_size_request(prefswin_options_mouse_spin, 45, -1);
	gtk_box_append(GTK_BOX(options_mouse_box), prefswin_options_mouse_spin);
	gtk_grid_attach(GTK_GRID(options_grid), options_mouse_box, 0, 8, 1, 1);

	opt = prefswin_option_new_with_label_to_table(&cfg.use_pl_metadata,
						      _("Use meta-data in playlists"),
						      GTK_GRID(options_grid), 1, 8);
	gtk_widget_set_tooltip_text(opt,
			     _("Store information such as song title and "
			       "length to playlists"));


	gtk_notebook_append_page(GTK_NOTEBOOK(prefswin_notebook), prefswin_options_vbox, gtk_label_new(_("Options")));

	/*
	 * Fonts page
	 */

	prefswin_fonts_vbox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
	prefswin_fonts_options_frame = gtk_frame_new(_("Options"));
	prefswin_pack_start(GTK_BOX(prefswin_fonts_vbox), prefswin_fonts_options_frame, FALSE, 0);
	prefswin_fonts_options_vbox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
	prefswin_margins(prefswin_fonts_options_vbox, 5);
	gtk_frame_set_child(GTK_FRAME(prefswin_fonts_options_frame), prefswin_fonts_options_vbox);
	prefswin_options_fontset = prefswin_option_new_with_label(&cfg.use_fontsets, _("Use fontsets (Enable for multi-byte charset support)"));
	prefswin_pack_start(GTK_BOX(prefswin_fonts_options_vbox), prefswin_options_fontset, TRUE, 0);

	prefswin_fonts_playlist_frame = gtk_frame_new(_("Playlist"));
	prefswin_pack_start(GTK_BOX(prefswin_fonts_vbox), prefswin_fonts_playlist_frame, FALSE, 0);
	options_font_vbox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 5);
	prefswin_margins(options_font_vbox, 5);
	gtk_frame_set_child(GTK_FRAME(prefswin_fonts_playlist_frame), options_font_vbox);
	options_font_hbox = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 5);
	prefswin_pack_start(GTK_BOX(options_font_vbox), options_font_hbox, TRUE, 0);
	prefswin_options_font_entry = gtk_entry_new();
	prefswin_pack_start(GTK_BOX(options_font_hbox), prefswin_options_font_entry, TRUE, 0);
	prefswin_options_font_browse = gtk_button_new_with_label(_("Browse"));
	g_signal_connect(prefswin_options_font_browse, "clicked", G_CALLBACK(prefswin_font_browse_cb), NULL);
	gtk_widget_set_size_request(prefswin_options_font_browse, 85, 17);
	prefswin_pack_start(GTK_BOX(options_font_hbox), prefswin_options_font_browse, FALSE, 0);


	prefswin_mainwin_frame = gtk_frame_new(_("Main Window"));
	prefswin_pack_start(GTK_BOX(prefswin_fonts_vbox), prefswin_mainwin_frame, FALSE, 0);
	prefswin_mainwin_vbox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 10);
	prefswin_margins(prefswin_mainwin_vbox, 5);
	gtk_frame_set_child(GTK_FRAME(prefswin_mainwin_frame), prefswin_mainwin_vbox);

	prefswin_mainwin_xfont = prefswin_option_new_with_label(&cfg.mainwin_use_xfont, _("Use X font"));
	prefswin_pack_start(GTK_BOX(prefswin_mainwin_vbox), prefswin_mainwin_xfont, TRUE, 0);

	prefswin_mainwin_font_hbox = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 5);
	prefswin_pack_start(GTK_BOX(prefswin_mainwin_vbox), prefswin_mainwin_font_hbox, TRUE, 0);
	prefswin_mainwin_font_entry = gtk_entry_new();
	prefswin_pack_start(GTK_BOX(prefswin_mainwin_font_hbox), prefswin_mainwin_font_entry, TRUE, 0);
	prefswin_mainwin_font_browse = gtk_button_new_with_label(_("Browse"));
	g_signal_connect(prefswin_mainwin_font_browse, "clicked", G_CALLBACK(prefswin_mainwin_font_browse_cb), NULL);
	gtk_widget_set_size_request(prefswin_mainwin_font_browse, 85, 17);
	prefswin_pack_start(GTK_BOX(prefswin_mainwin_font_hbox), prefswin_mainwin_font_browse, FALSE, 0);

	gtk_notebook_append_page(GTK_NOTEBOOK(prefswin_notebook), prefswin_fonts_vbox, gtk_label_new(_("Fonts")));

	/*
	 * Title page
	 */
	prefswin_title_vbox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
	prefswin_title_frame = gtk_frame_new(_("Title"));
	prefswin_pack_start(GTK_BOX(prefswin_title_vbox), prefswin_title_frame, FALSE, 0);
	prefswin_title_vbox2 = gtk_box_new(GTK_ORIENTATION_VERTICAL, 10);
	prefswin_margins(prefswin_title_vbox2, 5);
	gtk_frame_set_child(GTK_FRAME(prefswin_title_frame), prefswin_title_vbox2);

	prefswin_title_hbox = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 5);
	prefswin_pack_start(GTK_BOX(prefswin_title_vbox2), prefswin_title_hbox, FALSE, 0);
	prefswin_title_label = gtk_label_new(_("Title format:"));
	gtk_box_append(GTK_BOX(prefswin_title_hbox), prefswin_title_label);
	prefswin_title_entry = gtk_entry_new();
	prefswin_pack_start(GTK_BOX(prefswin_title_hbox), prefswin_title_entry, TRUE, 0);

	prefswin_title_desc = xmms_titlestring_descriptions("pagfFetndyc", 2);
	prefswin_pack_start(GTK_BOX(prefswin_title_vbox2), prefswin_title_desc, FALSE, 0);


	prefswin_title_frame = gtk_frame_new(_("Advanced Title Options"));
	prefswin_pack_start(GTK_BOX(prefswin_title_vbox), prefswin_title_frame, FALSE, 0);
	prefswin_title_vbox2 = gtk_box_new(GTK_ORIENTATION_VERTICAL, 10);
	prefswin_margins(prefswin_title_vbox2, 5);
	gtk_frame_set_child(GTK_FRAME(prefswin_title_frame), prefswin_title_vbox2);

	prefswin_moreinfo_label = gtk_label_new(_(
	"%0.2n - Display a 0 padded 2 char long tracknumber\n"
	"\n"
	"For more details, please read the included README or "
	"http://www.xmms.org/docs/readme.php"));

	prefswin_pack_start(GTK_BOX(prefswin_title_vbox2), prefswin_moreinfo_label, FALSE, 0);
	gtk_label_set_justify (GTK_LABEL(prefswin_moreinfo_label), GTK_JUSTIFY_LEFT);
	gtk_label_set_xalign(GTK_LABEL(prefswin_moreinfo_label), 0.0);

	gtk_notebook_append_page(GTK_NOTEBOOK(prefswin_notebook), prefswin_title_vbox, gtk_label_new(_("Title")));


	/*
	 * OK, Cancel & Apply
	 */

	/* gtk_hbutton_box_new() + GTK_BUTTONBOX_END becomes a
	 * homogeneous box aligned to the end of the window. */
	prefswin_hbox = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 5);
	gtk_box_set_homogeneous(GTK_BOX(prefswin_hbox), TRUE);
	gtk_widget_set_halign(prefswin_hbox, GTK_ALIGN_END);
	prefswin_pack_start(GTK_BOX(prefswin_vbox), prefswin_hbox, FALSE, 0);

	prefswin_ok = gtk_button_new_with_label(_("OK"));
	g_signal_connect(prefswin_ok, "clicked", G_CALLBACK(prefswin_ok_cb), NULL);
	prefswin_pack_start(GTK_BOX(prefswin_hbox), prefswin_ok, TRUE, 0);
	prefswin_cancel = gtk_button_new_with_label(_("Cancel"));
	g_signal_connect(prefswin_cancel, "clicked", G_CALLBACK(prefswin_cancel_cb), NULL);
	prefswin_pack_start(GTK_BOX(prefswin_hbox), prefswin_cancel, TRUE, 0);
	prefswin_apply = gtk_button_new_with_label(_("Apply"));
	g_signal_connect(prefswin_apply, "clicked", G_CALLBACK(prefswin_apply_cb), NULL);
	prefswin_pack_start(GTK_BOX(prefswin_hbox), prefswin_apply, TRUE, 0);

	/* GTK2 flagged the buttons GTK_CAN_DEFAULT and grabbed ok;
	 * GTK4 has one default widget per window. */
	gtk_window_set_default_widget(GTK_WINDOW(prefswin), prefswin_ok);

	add_input_plugins(GTK_LIST_BOX(prefswin_audio_ilist));
	add_output_plugins(GTK_DROP_DOWN(prefswin_audio_olist));
	add_general_plugins(GTK_LIST_BOX(prefswin_gplugins_list));
	add_effect_plugins(GTK_LIST_BOX(prefswin_eplugins_list));
	add_vis_plugins(GTK_LIST_BOX(prefswin_vplugins_list));
}

/* notify::selected on the output GtkDropDown: the chosen index is the
 * plugin's position in get_output_list(), what the GtkOptionMenu item
 * carried as its action data. */
void prefswin_output_cb(GtkWidget * w, GParamSpec * pspec, gpointer data)
{
	OutputPlugin *cp;
	GList *output;
	guint selected;

	selected = gtk_drop_down_get_selected(GTK_DROP_DOWN(w));
	if (selected == GTK_INVALID_LIST_POSITION)
		return;

	selected_oplugin = selected;
	output = get_output_list();
	cp = (OutputPlugin *) g_list_nth(output, selected)->data;

	if (cp->configure != NULL)
		gtk_widget_set_sensitive(prefswin_audio_oconfig, 1);
	else
		gtk_widget_set_sensitive(prefswin_audio_oconfig, 0);

	if (cp->about != NULL)
		gtk_widget_set_sensitive(prefswin_audio_oabout, 1);
	else
		gtk_widget_set_sensitive(prefswin_audio_oabout, 0);
}

void gen_module_description(gchar * file, gchar * desc, gchar ** full_desc)
{
	(*full_desc) = g_strdup_printf("%s   [%s]", desc, g_basename(file));
}

void add_output_plugins(GtkDropDown *omenu)
{
	GList *olist = get_output_list();
	GtkStringList *descriptions;
	gchar *description;
	OutputPlugin *op, *cp = get_current_output_plugin();
	guint i = 0;

	if (!olist)
	{
		gtk_widget_set_sensitive(GTK_WIDGET(omenu), FALSE);
		gtk_widget_set_sensitive(prefswin_audio_oconfig, FALSE);
		gtk_widget_set_sensitive(prefswin_audio_oabout, FALSE);
		return;
	}

	g_signal_connect(omenu, "notify::selected",
			 G_CALLBACK(prefswin_output_cb), NULL);

	descriptions = gtk_string_list_new(NULL);
	while (olist)
	{
		op = (OutputPlugin *) olist->data;

		if (olist->data == cp)
			selected_oplugin = i;

		gen_module_description(op->filename, op->description, &description);
		gtk_string_list_append(descriptions, description);
		g_free(description);
		olist = olist->next;
		i++;
	}
	gtk_drop_down_set_model(GTK_DROP_DOWN(omenu), G_LIST_MODEL(descriptions));
	g_object_unref(descriptions);
	gtk_drop_down_set_selected(GTK_DROP_DOWN(omenu), selected_oplugin);

	if (cp->configure != NULL)
		gtk_widget_set_sensitive(prefswin_audio_oconfig, TRUE);
	else
		gtk_widget_set_sensitive(prefswin_audio_oconfig, FALSE);

	if (cp->about != NULL)
		gtk_widget_set_sensitive(prefswin_audio_oabout, TRUE);
	else
		gtk_widget_set_sensitive(prefswin_audio_oabout, FALSE);
}

/* gtk_clist_clear() + gtk_clist_append() become a row-at-index removal
 * loop plus labelled rows. */
static void prefswin_list_clear(GtkListBox * list)
{
	for (;;)
	{
		GtkListBoxRow *row = gtk_list_box_get_row_at_index(list, 0);

		if (!row)
			break;
		gtk_list_box_remove(list, GTK_WIDGET(row));
	}
}

static void prefswin_list_append(GtkListBox * list, const gchar * text)
{
	GtkWidget *row = gtk_list_box_row_new();
	GtkWidget *label = gtk_label_new(text);

	gtk_label_set_xalign(GTK_LABEL(label), 0.0);
	gtk_list_box_row_set_child(GTK_LIST_BOX_ROW(row), label);
	gtk_list_box_append(list, row);
}

void add_effect_plugins(GtkListBox *clist)
{
	GList *glist = get_effect_list();
	gchar *description, *temp;
	EffectPlugin *ep;
	gint i = 0;

	prefswin_list_clear(clist);

	while (glist)
	{
		ep = (EffectPlugin *) glist->data;
		gen_module_description(ep->filename, ep->description, &description);
		if (effect_enabled(i))
		{
			temp = g_strconcat(description, _(" (enabled)"), NULL);
			g_free(description);
			description = temp;
		}

		prefswin_list_append(clist, description);
		g_free(description);
		glist = glist->next;
		i++;
	}
	gtk_widget_set_sensitive(prefswin_eplugins_use_cbox, 0);
	gtk_widget_set_sensitive(prefswin_eplugins_config, 0);
	gtk_widget_set_sensitive(prefswin_eplugins_about, 0);
}

void add_general_plugins(GtkListBox *clist)
{
	GList *glist = get_general_list();
	gchar *description, *temp;
	GeneralPlugin *gp;
	gint i = 0;

	prefswin_list_clear(clist);

	while (glist)
	{
		gp = (GeneralPlugin *) glist->data;
		gen_module_description(gp->filename, gp->description, &description);
		if (general_enabled(i))
		{
			temp = g_strconcat(description, _(" (enabled)"), NULL);
			g_free(description);
			description = temp;
		}

		prefswin_list_append(clist, description);
		g_free(description);
		glist = glist->next;
		i++;
	}
	gtk_widget_set_sensitive(prefswin_gplugins_use_cbox, 0);
	gtk_widget_set_sensitive(prefswin_gplugins_config, 0);
	gtk_widget_set_sensitive(prefswin_gplugins_about, 0);
}

void add_vis_plugins(GtkListBox *clist)
{
	GList *glist = get_vis_list();
	gchar *description, *temp;
	VisPlugin *vp;
	gint i = 0;

	prefswin_list_clear(clist);

	while (glist)
	{
		vp = (VisPlugin *) glist->data;
		gen_module_description(vp->filename, vp->description, &description);
		if (vis_enabled(i))
		{
			temp = g_strconcat(description, _(" (enabled)"), NULL);
			g_free(description);
			description = temp;
		}

		prefswin_list_append(clist, description);
		g_free(description);
		glist = glist->next;
		i++;
	}
	gtk_widget_set_sensitive(prefswin_vplugins_use_cbox, 0);
	gtk_widget_set_sensitive(prefswin_vplugins_config, 0);
	gtk_widget_set_sensitive(prefswin_vplugins_about, 0);
}

void add_input_plugins(GtkListBox *clist)
{
	GList *ilist = get_input_list();
	gchar *description, *temp;
	InputPlugin *ip;

	prefswin_list_clear(clist);
	while (ilist)
	{
		ip = (InputPlugin *) ilist->data;

		gen_module_description(ip->filename, ip->description, &description);
		if (g_list_find(disabled_iplugins, ip))
		{
			temp = g_strconcat(description, _(" (disabled)"), NULL);
			g_free(description);
			description = temp;
		}
		prefswin_list_append(clist, description);
		g_free(description);
		ilist = ilist->next;
	}
	gtk_widget_set_sensitive(prefswin_audio_ie_cbox, 0);
	gtk_widget_set_sensitive(prefswin_audio_iconfig, 0);
	gtk_widget_set_sensitive(prefswin_audio_iabout, 0);
}

void show_prefs_window(void)
{
	char temp[10];

	if (gtk_widget_get_visible(prefswin))
	{
		/* gdk_window_raise() + prefswin->window are gone:
		 * present() raises and maps the window. */
		gtk_window_present(GTK_WINDOW(prefswin));
		return;
	}

	is_opening = TRUE;

	gtk_editable_set_text(GTK_EDITABLE(prefswin_options_font_entry), cfg.playlist_font);
	gtk_editable_set_text(GTK_EDITABLE(prefswin_mainwin_font_entry), cfg.mainwin_font);
	gtk_editable_set_text(GTK_EDITABLE(prefswin_title_entry), cfg.gentitle_format);
	sprintf(temp, "%u", cfg.snap_distance);
	gtk_editable_set_text(GTK_EDITABLE(prefswin_options_sd_entry), temp);
	prefswin_options_read_data();
	sprintf(temp, "%u", cfg.pause_between_songs_time);
	gtk_editable_set_text(GTK_EDITABLE(prefswin_options_pbs_entry), temp);
	gtk_spin_button_set_value(GTK_SPIN_BUTTON(prefswin_options_mouse_spin), cfg.mouse_change);

	/* gtk_widget_show_all() + grab_default() become present(); the
	 * default widget is set once in create_prefs_window(). The
	 * GDK_THREADS_LEAVE/ENTER pair around a main-loop spin is gone
	 * too: GTK4 has no lock to drop, and the toggled signals the
	 * spin flushed were already emitted synchronously above. */
	gtk_window_present(GTK_WINDOW(prefswin));

	is_opening = FALSE;
}

void prefswin_show_vis_plugins_page(void)
{
	gtk_notebook_set_current_page(GTK_NOTEBOOK(prefswin_notebook), 3);
}
