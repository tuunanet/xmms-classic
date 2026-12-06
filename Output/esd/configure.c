/*  XMMS - Cross-platform multimedia player
 *  Copyright (C) 1998-2001  Peter Alm, Mikael Alm, Olle Hallnas,
 *                           Thomas Nilsson and 4Front Technologies
 *  Copyright (C) 1999       Galex Yen
 *  Copyright (C) 1999-2001  Haavard Kvaalen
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
#include "config.h"
#include "xmms/i18n.h"
#include "esdout.h"
#include "libxmms/configfile.h"
#include <gtk/gtk.h>

static GtkWidget *configure_win;
static GtkWidget *server_use_remote, *server_oss_mixer, *server_host_entry;
static GtkWidget *server_port_entry, *buffer_size_spin, *buffer_pre_spin;

/* gtk_widget_destroyed() is gone in GTK4: clear the static pointer
 * when the window dies so Configure can open it again. */
static void configure_win_destroyed(GtkWidget * widget, gpointer data)
{
	*(GtkWidget **) data = NULL;
}

static void configure_win_ok_cb(GtkWidget * w, gpointer data)
{
	ConfigFile *cfgfile;

	esd_cfg.use_remote = gtk_check_button_get_active(GTK_CHECK_BUTTON(server_use_remote));
	esd_cfg.use_oss_mixer = gtk_check_button_get_active(GTK_CHECK_BUTTON(server_oss_mixer));
	if (esd_cfg.server)
		g_free(esd_cfg.server);
	esd_cfg.server =
		g_strdup(gtk_editable_get_text(GTK_EDITABLE(server_host_entry)));
	esd_cfg.port = atoi(gtk_editable_get_text(GTK_EDITABLE(server_port_entry)));
	esd_cfg.buffer_size = gtk_spin_button_get_value_as_int(GTK_SPIN_BUTTON(buffer_size_spin));
	esd_cfg.prebuffer = gtk_spin_button_get_value_as_int(GTK_SPIN_BUTTON(buffer_pre_spin));

	cfgfile = xmms_cfg_open_default_file();

	xmms_cfg_write_boolean(cfgfile, "ESD", "use_remote",
			       esd_cfg.use_remote);
	xmms_cfg_write_boolean(cfgfile, "ESD", "use_oss_mixer",
			       esd_cfg.use_oss_mixer);
	xmms_cfg_write_string(cfgfile, "ESD", "remote_host", esd_cfg.server);
	xmms_cfg_write_int(cfgfile, "ESD", "remote_port", esd_cfg.port);
	xmms_cfg_write_int(cfgfile, "ESD", "buffer_size", esd_cfg.buffer_size);
	xmms_cfg_write_int(cfgfile, "ESD", "prebuffer", esd_cfg.prebuffer);
	xmms_cfg_write_default_file(cfgfile);
	xmms_cfg_free(cfgfile);

	gtk_window_destroy(GTK_WINDOW(configure_win));
}

static void use_remote_cb(GtkWidget * w, gpointer data)
{
	gboolean use_remote;
	GtkWidget *box = data;

	use_remote = gtk_check_button_get_active(GTK_CHECK_BUTTON(server_use_remote));

	gtk_widget_set_sensitive(box, use_remote);
}

void esdout_configure(void)
{
	GtkWidget *vbox, *notebook;
	GtkWidget *server_frame, *server_vbox, *server_hbox, *server_btn_hbox;
	GtkWidget *server_host_label, *server_port_label;
	GtkWidget *buffer_frame, *buffer_vbox, *buffer_table;
	GtkWidget *buffer_size_box, *buffer_size_label;
	GtkAdjustment *buffer_size_adj, *buffer_pre_adj;
	GtkWidget *buffer_pre_box, *buffer_pre_label;
	GtkWidget *bbox, *ok, *cancel;
	char *temp;

	if (configure_win)
	{
		/* gdk_window_raise() is gone: present() raises and
		 * focuses an open window. */
		gtk_window_present(GTK_WINDOW(configure_win));
		return;
	}

	configure_win = gtk_window_new();
	g_signal_connect(configure_win, "destroy",
			 G_CALLBACK(configure_win_destroyed), &configure_win);
	gtk_window_set_title(GTK_WINDOW(configure_win),
			     _("ESD Plugin configuration"));
	/* gtk_window_set_policy(FALSE, FALSE, FALSE): GTK4 only keeps
	 * the grow half as gtk_window_set_resizable(). */
	gtk_window_set_resizable(GTK_WINDOW(configure_win), FALSE);

	/* The window's container border width moves onto its child. */
	vbox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 10);
	gtk_widget_set_margin_start(vbox, 10);
	gtk_widget_set_margin_end(vbox, 10);
	gtk_widget_set_margin_top(vbox, 10);
	gtk_widget_set_margin_bottom(vbox, 10);
	gtk_window_set_child(GTK_WINDOW(configure_win), vbox);

	notebook = gtk_notebook_new();
	gtk_box_append(GTK_BOX(vbox), notebook);
	gtk_widget_set_hexpand(notebook, TRUE);
	gtk_widget_set_vexpand(notebook, TRUE);

	server_frame = gtk_frame_new(_("Host:"));
	gtk_widget_set_margin_start(server_frame, 5);
	gtk_widget_set_margin_end(server_frame, 5);
	gtk_widget_set_margin_top(server_frame, 5);
	gtk_widget_set_margin_bottom(server_frame, 5);

	server_vbox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 5);
	gtk_widget_set_margin_start(server_vbox, 5);
	gtk_widget_set_margin_end(server_vbox, 5);
	gtk_widget_set_margin_top(server_vbox, 5);
	gtk_widget_set_margin_bottom(server_vbox, 5);
	gtk_frame_set_child(GTK_FRAME(server_frame), server_vbox);

	server_btn_hbox = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 5);
	gtk_box_append(GTK_BOX(server_vbox), server_btn_hbox);

	server_use_remote =
		gtk_check_button_new_with_label(_("Use remote host"));
	gtk_check_button_set_active(GTK_CHECK_BUTTON(server_use_remote),
				     esd_cfg.use_remote);
	gtk_box_append(GTK_BOX(server_btn_hbox), server_use_remote);

	server_oss_mixer =
		gtk_check_button_new_with_label(_("Volume controls OSS mixer"));
	gtk_check_button_set_active(GTK_CHECK_BUTTON(server_oss_mixer),
				     esd_cfg.use_oss_mixer);
	gtk_box_append(GTK_BOX(server_btn_hbox), server_oss_mixer);
	gtk_widget_set_hexpand(server_oss_mixer, TRUE);
	gtk_widget_set_vexpand(server_oss_mixer, TRUE);
#ifndef HAVE_OSS
	gtk_widget_set_sensitive(server_oss_mixer, FALSE);
#endif
	server_hbox = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 5);
	gtk_widget_set_sensitive(server_hbox, esd_cfg.use_remote);
	gtk_box_append(GTK_BOX(server_vbox), server_hbox);

	server_host_label = gtk_label_new(_("Host:"));
	gtk_box_append(GTK_BOX(server_hbox), server_host_label);

	server_host_entry = gtk_entry_new();
	gtk_editable_set_text(GTK_EDITABLE(server_host_entry), esd_cfg.server);
	gtk_box_append(GTK_BOX(server_hbox), server_host_entry);
	gtk_widget_set_hexpand(server_host_entry, TRUE);
	gtk_widget_set_vexpand(server_host_entry, TRUE);

	server_port_label = gtk_label_new(_("Port:"));
	gtk_box_append(GTK_BOX(server_hbox), server_port_label);

	server_port_entry = gtk_entry_new();
	/* gtk_widget_set_usize() becomes set_size_request(). */
	gtk_widget_set_size_request(server_port_entry, 50, -1);
	temp = g_strdup_printf("%d", esd_cfg.port);
	gtk_editable_set_text(GTK_EDITABLE(server_port_entry), temp);
	g_free(temp);
	gtk_box_append(GTK_BOX(server_hbox), server_port_entry);

	/* GTK2's check button inherited GtkButton's "clicked"; GTK4's
	 * only reports state changes through "toggled". */
	g_signal_connect(server_use_remote, "toggled",
			 G_CALLBACK(use_remote_cb), server_hbox);

	gtk_notebook_append_page(GTK_NOTEBOOK(notebook), server_frame,
				 gtk_label_new(_("Server")));

	buffer_frame = gtk_frame_new(_("Buffering:"));
	gtk_widget_set_margin_start(buffer_frame, 5);
	gtk_widget_set_margin_end(buffer_frame, 5);
	gtk_widget_set_margin_top(buffer_frame, 5);
	gtk_widget_set_margin_bottom(buffer_frame, 5);

	buffer_vbox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
	gtk_frame_set_child(GTK_FRAME(buffer_frame), buffer_vbox);

	/* gtk_table_new(2, 1, TRUE) + attach_defaults becomes a
	 * homogeneous grid with the same column/row coordinates. */
	buffer_table = gtk_grid_new();
	gtk_grid_set_row_homogeneous(GTK_GRID(buffer_table), TRUE);
	gtk_grid_set_column_homogeneous(GTK_GRID(buffer_table), TRUE);
	gtk_widget_set_margin_start(buffer_table, 5);
	gtk_widget_set_margin_end(buffer_table, 5);
	gtk_widget_set_margin_top(buffer_table, 5);
	gtk_widget_set_margin_bottom(buffer_table, 5);
	gtk_box_append(GTK_BOX(buffer_vbox), buffer_table);

	buffer_size_box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 5);
	gtk_grid_attach(GTK_GRID(buffer_table), buffer_size_box, 0, 0, 1, 1);
	buffer_size_label = gtk_label_new(_("Buffer size (ms):"));
	gtk_box_append(GTK_BOX(buffer_size_box), buffer_size_label);
	buffer_size_adj = gtk_adjustment_new(esd_cfg.buffer_size,
					     200, 10000, 100, 100, 100);
	buffer_size_spin =
		gtk_spin_button_new(buffer_size_adj, 8, 0);
	gtk_widget_set_size_request(buffer_size_spin, 60, -1);
	gtk_box_append(GTK_BOX(buffer_size_box), buffer_size_spin);

	buffer_pre_box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 5);
	gtk_grid_attach(GTK_GRID(buffer_table), buffer_pre_box, 1, 0, 1, 1);
	buffer_pre_label = gtk_label_new(_("Pre-buffer (percent):"));
	gtk_box_append(GTK_BOX(buffer_pre_box), buffer_pre_label);
	buffer_pre_adj = gtk_adjustment_new(esd_cfg.prebuffer, 0, 90, 1, 1, 1);
	buffer_pre_spin =
		gtk_spin_button_new(buffer_pre_adj, 1, 0);
	gtk_widget_set_size_request(buffer_pre_spin, 60, -1);
	gtk_box_append(GTK_BOX(buffer_pre_box), buffer_pre_spin);

	gtk_notebook_append_page(GTK_NOTEBOOK(notebook),
				 buffer_frame, gtk_label_new(_("Buffering")));

	/* gtk_hbutton_box_new() + GTK_BUTTONBOX_END becomes a
	 * homogeneous box aligned to the end of the window. */
	bbox = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 5);
	gtk_box_set_homogeneous(GTK_BOX(bbox), TRUE);
	gtk_widget_set_halign(bbox, GTK_ALIGN_END);
	gtk_box_append(GTK_BOX(vbox), bbox);

	ok = gtk_button_new_with_label(_("OK"));
	g_signal_connect(ok, "clicked", G_CALLBACK(configure_win_ok_cb), NULL);
	gtk_box_append(GTK_BOX(bbox), ok);
	/* GTK2 flagged the buttons GTK_CAN_DEFAULT and grabbed one;
	 * GTK4 has one default widget per window. */
	gtk_window_set_default_widget(GTK_WINDOW(configure_win), ok);

	cancel = gtk_button_new_with_label(_("Cancel"));
	g_signal_connect_swapped(cancel, "clicked",
				 G_CALLBACK(gtk_window_destroy), configure_win);
	gtk_box_append(GTK_BOX(bbox), cancel);

	/* Children are visible by default in GTK4; present() replaces
	 * gtk_widget_show_all(). */
	gtk_window_present(GTK_WINDOW(configure_win));
}
