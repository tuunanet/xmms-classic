/*  XMMS - Cross-platform multimedia player
 *  Copyright (C) 1998-2001  Peter Alm, Mikael Alm, Olle Hallnas, Thomas Nilsson and 4Front Technologies
 *  Copyright (C) 1999-2001  Håvard Kvålen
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
#include "xmms/i18n.h"
#include "OSS.h"

static GtkWidget *configure_win = NULL;
static GtkWidget *mixer_usemaster_check, *buffer_size_spin, *buffer_pre_spin;
static GtkWidget *adevice_use_alt_check, *audio_alt_device_entry;
static GtkWidget *mdevice_use_alt_check, *mixer_alt_device_entry;
static gint audio_device, mixer_device;

/* gtk_widget_destroyed() is gone in GTK4: clear the static pointer
 * when the window dies so Configure can open it again. */
static void configure_win_destroyed(GtkWidget * widget, gpointer data)
{
	*(GtkWidget **) data = NULL;
}

static void configure_win_ok_cb(GtkWidget * w, gpointer data)
{
	ConfigFile *cfgfile;

	oss_cfg.audio_device = audio_device;
	oss_cfg.mixer_device = mixer_device;
	oss_cfg.buffer_size =
		gtk_spin_button_get_value_as_int(GTK_SPIN_BUTTON(buffer_size_spin));
	oss_cfg.prebuffer =
		gtk_spin_button_get_value_as_int(GTK_SPIN_BUTTON(buffer_pre_spin));
	oss_cfg.use_master =
		gtk_check_button_get_active(GTK_CHECK_BUTTON(mixer_usemaster_check));
	oss_cfg.use_alt_audio_device =
		gtk_check_button_get_active(GTK_CHECK_BUTTON(adevice_use_alt_check));
	oss_cfg.use_alt_mixer_device =
		gtk_check_button_get_active(GTK_CHECK_BUTTON(mdevice_use_alt_check));
	g_free(oss_cfg.alt_audio_device);
	oss_cfg.alt_audio_device =
		gtk_editable_get_chars(GTK_EDITABLE(audio_alt_device_entry), 0, -1);
	g_strstrip(oss_cfg.alt_audio_device);
	g_free(oss_cfg.alt_mixer_device);
	oss_cfg.alt_mixer_device =
		gtk_editable_get_chars(GTK_EDITABLE(mixer_alt_device_entry), 0, -1);
	g_strstrip(oss_cfg.alt_mixer_device);

	if (oss_cfg.use_alt_audio_device)
		/* do a minimum of sanity checking */
		if (oss_cfg.alt_audio_device[0] != '/') 
			oss_cfg.use_alt_audio_device = FALSE;
	if (oss_cfg.use_alt_mixer_device)
		if (oss_cfg.alt_mixer_device[0] != '/') 
			oss_cfg.use_alt_mixer_device = FALSE;
	
	cfgfile = xmms_cfg_open_default_file();

	xmms_cfg_write_int(cfgfile, "OSS", "audio_device", oss_cfg.audio_device);
	xmms_cfg_write_int(cfgfile, "OSS", "mixer_device", oss_cfg.mixer_device);
	xmms_cfg_write_int(cfgfile, "OSS", "buffer_size", oss_cfg.buffer_size);
	xmms_cfg_write_int(cfgfile, "OSS", "prebuffer", oss_cfg.prebuffer);
	xmms_cfg_write_boolean(cfgfile,"OSS","use_master",oss_cfg.use_master);
	xmms_cfg_write_boolean(cfgfile, "OSS", "use_alt_audio_device", oss_cfg.use_alt_audio_device);
	xmms_cfg_write_string(cfgfile, "OSS", "alt_audio_device", oss_cfg.alt_audio_device);
	xmms_cfg_write_boolean(cfgfile, "OSS", "use_alt_mixer_device", oss_cfg.use_alt_mixer_device);
	xmms_cfg_write_string(cfgfile, "OSS", "alt_mixer_device", oss_cfg.alt_mixer_device);
	xmms_cfg_write_default_file(cfgfile);
	xmms_cfg_free(cfgfile);

	gtk_window_destroy(GTK_WINDOW(configure_win));
}

static void configure_win_audio_dev_cb(GtkWidget * widget, gpointer device)
{
	audio_device = GPOINTER_TO_INT(device);
}

static void configure_win_mixer_dev_cb(GtkWidget * widget, gpointer device)
{
	mixer_device = GPOINTER_TO_INT(device);
}

/* notify::selected on a device GtkDropDown: the row index is the
 * device number each GTK2 option menu item's activate used to carry. */
static void audio_device_selected_cb(GtkDropDown * dropdown,
				     GParamSpec * pspec, gpointer data)
{
	guint index = gtk_drop_down_get_selected(dropdown);

	if (index == GTK_INVALID_LIST_POSITION)
		return;
	configure_win_audio_dev_cb(GTK_WIDGET(dropdown), GINT_TO_POINTER(index));
}

static void mixer_device_selected_cb(GtkDropDown * dropdown,
				     GParamSpec * pspec, gpointer data)
{
	guint index = gtk_drop_down_get_selected(dropdown);

	if (index == GTK_INVALID_LIST_POSITION)
		return;
	configure_win_mixer_dev_cb(GTK_WIDGET(dropdown), GINT_TO_POINTER(index));
}

static void audio_device_toggled(GtkCheckButton * widget, gpointer data)
{
	gboolean use_alt_audio_device = gtk_check_button_get_active(widget);
	gtk_widget_set_sensitive(GTK_WIDGET(data), !use_alt_audio_device);
	gtk_widget_set_sensitive(audio_alt_device_entry, use_alt_audio_device);
}

static void mixer_device_toggled(GtkCheckButton * widget, gpointer data)
{
	gboolean use_alt_device = gtk_check_button_get_active(widget);
	gtk_widget_set_sensitive(GTK_WIDGET(data), !use_alt_device);
	gtk_widget_set_sensitive(mixer_alt_device_entry, use_alt_device);
}

/* The /dev/sndstat scan fills a GtkStringList behind the device
 * GtkDropDown (GTK2 option menu's menu items become rows). */
static void scan_devices(gchar * type, GtkDropDown * dropdown)
{
	GtkStringList *devices;
	FILE *file;
	gchar buffer[256], *temp, *tmp2;
	gboolean found = FALSE;
	gint index = 0;

	devices = gtk_string_list_new(NULL);

	if ((file = fopen("/dev/sndstat", "r")))
	{
		while (fgets(buffer, 255, file))
		{
			if (found && buffer[0] == '\n')
				break;
			if (buffer[strlen(buffer) - 1] == '\n')
				buffer[strlen(buffer) - 1] = '\0';
			if (found)
			{
				if (index == 0)
				{
					tmp2 = strchr(buffer, ':');
					if (tmp2)
					{
						tmp2++;
						while (*tmp2 == ' ')
							tmp2++;
					}
					else
						tmp2 = buffer;
					temp = g_strdup_printf(_("Default (%s)"), tmp2);
					gtk_string_list_append(devices, temp);
					g_free(temp);
				}
				else
					gtk_string_list_append(devices, buffer);
				index++;
			}
			if (!strcasecmp(buffer, type))
				found = 1;

		}
		fclose(file);
	}
	else
	{
		gtk_string_list_append(devices, _("Default"));
	}
	gtk_drop_down_set_model(dropdown, G_LIST_MODEL(devices));
	g_object_unref(devices);
}

void oss_configure(void)
{
	GtkWidget *vbox, *notebook;
	GtkWidget *dev_vbox, *adevice_frame, *adevice_box, *adevice;
	GtkWidget *mdevice_frame, *mdevice_box, *mdevice;
	GtkWidget *buffer_frame, *buffer_vbox, *buffer_table;
	GtkWidget *buffer_size_box, *buffer_size_label;
	GtkAdjustment *buffer_size_adj, *buffer_pre_adj;
	GtkWidget *buffer_pre_box, *buffer_pre_label;
	GtkWidget *audio_alt_box, *mixer_alt_box;
	GtkWidget *bbox, *ok, *cancel;
	GtkWidget *mixer_table, *mixer_frame;
	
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
	gtk_window_set_title(GTK_WINDOW(configure_win), _("OSS Driver configuration"));
	/* gtk_window_set_policy(FALSE, FALSE, FALSE): GTK4 only keeps
	 * the grow half as gtk_window_set_resizable(). */
	gtk_window_set_resizable(GTK_WINDOW(configure_win), FALSE);
	/* gtk_window_set_position(GTK_WIN_POS_MOUSE) is gone: GTK4
	 * leaves placement to the window manager. */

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
	
	dev_vbox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 5);
	gtk_widget_set_margin_start(dev_vbox, 5);
	gtk_widget_set_margin_end(dev_vbox, 5);
	gtk_widget_set_margin_top(dev_vbox, 5);
	gtk_widget_set_margin_bottom(dev_vbox, 5);

	adevice_frame = gtk_frame_new(_("Audio device:"));
	gtk_box_append(GTK_BOX(dev_vbox), adevice_frame);
	
	adevice_box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 5);
	gtk_widget_set_margin_start(adevice_box, 5);
	gtk_widget_set_margin_end(adevice_box, 5);
	gtk_widget_set_margin_top(adevice_box, 5);
	gtk_widget_set_margin_bottom(adevice_box, 5);
	gtk_frame_set_child(GTK_FRAME(adevice_frame), adevice_box);

	/* GTK2 option menu becomes a GtkDropDown; notify::selected
	 * replaces each menu item's "activate". */
	adevice = gtk_drop_down_new(NULL, NULL);
	gtk_box_append(GTK_BOX(adevice_box), adevice);
	gtk_widget_set_hexpand(adevice, TRUE);
#if defined(HAVE_NEWPCM)
	scan_devices("Installed devices:", GTK_DROP_DOWN(adevice));
#else
	scan_devices("Audio devices:", GTK_DROP_DOWN(adevice));
#endif
	audio_device = oss_cfg.audio_device;
	g_signal_connect(adevice, "notify::selected",
			 G_CALLBACK(audio_device_selected_cb), NULL);
	gtk_drop_down_set_selected(GTK_DROP_DOWN(adevice), oss_cfg.audio_device);
	audio_alt_box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
	gtk_box_append(GTK_BOX(adevice_box), audio_alt_box);
	gtk_widget_set_hexpand(audio_alt_box, TRUE);
	gtk_widget_set_vexpand(audio_alt_box, TRUE);
	adevice_use_alt_check = gtk_check_button_new_with_label(_("Use alternate device:"));
	gtk_check_button_set_active(GTK_CHECK_BUTTON(adevice_use_alt_check), oss_cfg.use_alt_audio_device);
	g_signal_connect(adevice_use_alt_check, "toggled",
			 G_CALLBACK(audio_device_toggled), adevice);
	gtk_box_append(GTK_BOX(audio_alt_box), adevice_use_alt_check);
	audio_alt_device_entry = gtk_entry_new();
	if (oss_cfg.alt_audio_device != NULL)
		gtk_editable_set_text(GTK_EDITABLE(audio_alt_device_entry), oss_cfg.alt_audio_device);
	else
		gtk_editable_set_text(GTK_EDITABLE(audio_alt_device_entry), DEV_DSP);
	gtk_box_append(GTK_BOX(audio_alt_box), audio_alt_device_entry);
	gtk_widget_set_hexpand(audio_alt_device_entry, TRUE);
	gtk_widget_set_vexpand(audio_alt_device_entry, TRUE);

	if (oss_cfg.use_alt_audio_device)
		gtk_widget_set_sensitive(adevice, FALSE);
	else
		gtk_widget_set_sensitive(audio_alt_device_entry, FALSE);

	mdevice_frame = gtk_frame_new(_("Mixer device:"));
	gtk_box_append(GTK_BOX(dev_vbox), mdevice_frame);
	
	mdevice_box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
	gtk_widget_set_margin_start(mdevice_box, 5);
	gtk_widget_set_margin_end(mdevice_box, 5);
	gtk_widget_set_margin_top(mdevice_box, 5);
	gtk_widget_set_margin_bottom(mdevice_box, 5);
	gtk_frame_set_child(GTK_FRAME(mdevice_frame), mdevice_box);

	mdevice = gtk_drop_down_new(NULL, NULL);
	gtk_box_append(GTK_BOX(mdevice_box), mdevice);
	gtk_widget_set_hexpand(mdevice, TRUE);
#if defined(HAVE_NEWPCM)
	scan_devices("Installed devices:", GTK_DROP_DOWN(mdevice));
#else
	scan_devices("Mixers:", GTK_DROP_DOWN(mdevice));
#endif
	mixer_device = oss_cfg.mixer_device;
	g_signal_connect(mdevice, "notify::selected",
			 G_CALLBACK(mixer_device_selected_cb), NULL);
	gtk_drop_down_set_selected(GTK_DROP_DOWN(mdevice), oss_cfg.mixer_device);
	mixer_alt_box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
	gtk_box_append(GTK_BOX(mdevice_box), mixer_alt_box);
	gtk_widget_set_hexpand(mixer_alt_box, TRUE);
	gtk_widget_set_vexpand(mixer_alt_box, TRUE);
	mdevice_use_alt_check = gtk_check_button_new_with_label(_("Use alternate device:"));
	gtk_check_button_set_active(GTK_CHECK_BUTTON(mdevice_use_alt_check), oss_cfg.use_alt_mixer_device);
	g_signal_connect(mdevice_use_alt_check, "toggled",
			 G_CALLBACK(mixer_device_toggled), mdevice);
	gtk_box_append(GTK_BOX(mixer_alt_box), mdevice_use_alt_check);
	mixer_alt_device_entry = gtk_entry_new();
	if (oss_cfg.alt_mixer_device != NULL)
		gtk_editable_set_text(GTK_EDITABLE(mixer_alt_device_entry), oss_cfg.alt_mixer_device);
	else
		gtk_editable_set_text(GTK_EDITABLE(mixer_alt_device_entry), DEV_MIXER);
	gtk_box_append(GTK_BOX(mixer_alt_box), mixer_alt_device_entry);
	gtk_widget_set_hexpand(mixer_alt_device_entry, TRUE);
	gtk_widget_set_vexpand(mixer_alt_device_entry, TRUE);

	if (oss_cfg.use_alt_mixer_device)
		gtk_widget_set_sensitive(mdevice, FALSE);
	else
		gtk_widget_set_sensitive(mixer_alt_device_entry, FALSE);

	gtk_notebook_append_page(GTK_NOTEBOOK(notebook), dev_vbox, gtk_label_new(_("Devices")));

	buffer_frame = gtk_frame_new(_("Buffering:"));
	/* gtk_container_set_border_width() becomes margins on the
	 * child in GTK4. */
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
	buffer_size_adj = gtk_adjustment_new(oss_cfg.buffer_size, 200, 10000, 100, 100, 100);
	buffer_size_spin = gtk_spin_button_new(buffer_size_adj, 8, 0);
	/* gtk_widget_set_usize() becomes set_size_request(). */
	gtk_widget_set_size_request(buffer_size_spin, 60, -1);
	gtk_box_append(GTK_BOX(buffer_size_box), buffer_size_spin);

	buffer_pre_box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 5);
	gtk_grid_attach(GTK_GRID(buffer_table), buffer_pre_box, 1, 0, 1, 1);
	buffer_pre_label = gtk_label_new(_("Pre-buffer (percent):"));
	gtk_box_append(GTK_BOX(buffer_pre_box), buffer_pre_label);
	buffer_pre_adj = gtk_adjustment_new(oss_cfg.prebuffer, 0, 90, 1, 1, 1);
	buffer_pre_spin = gtk_spin_button_new(buffer_pre_adj, 1, 0);
	gtk_widget_set_size_request(buffer_pre_spin, 60, -1);
	gtk_box_append(GTK_BOX(buffer_pre_box), buffer_pre_spin);

	gtk_notebook_append_page(GTK_NOTEBOOK(notebook), buffer_frame, gtk_label_new(_("Buffering")));
	mixer_frame = gtk_frame_new(_("Mixer Settings:"));
	gtk_widget_set_margin_start(mixer_frame, 5);
	gtk_widget_set_margin_end(mixer_frame, 5);
	gtk_widget_set_margin_top(mixer_frame, 5);
	gtk_widget_set_margin_bottom(mixer_frame, 5);
	mixer_table = gtk_grid_new();
	gtk_grid_set_row_homogeneous(GTK_GRID(mixer_table), TRUE);
	gtk_grid_set_column_homogeneous(GTK_GRID(mixer_table), TRUE);
	gtk_frame_set_child(GTK_FRAME(mixer_frame), mixer_table);
	gtk_widget_set_margin_start(mixer_table, 5);
	gtk_widget_set_margin_end(mixer_table, 5);
	gtk_widget_set_margin_top(mixer_table, 5);
	gtk_widget_set_margin_bottom(mixer_table, 5);
	mixer_usemaster_check=gtk_check_button_new_with_label(_("Volume controls Master not PCM"));
	gtk_check_button_set_active(GTK_CHECK_BUTTON(mixer_usemaster_check),oss_cfg.use_master);
	gtk_grid_attach(GTK_GRID(mixer_table), mixer_usemaster_check, 0, 0, 1, 1);
	gtk_notebook_append_page(GTK_NOTEBOOK(notebook), mixer_frame, gtk_label_new(_("Mixer")));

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
