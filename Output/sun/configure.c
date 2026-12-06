/*
 *  Copyright (C) 2001  CubeSoft Communications, Inc.
 *  <http://www.csoft.org>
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

#include <errno.h>
#include "sun.h"
#include "libxmms/util.h"
#include "xmms/i18n.h"

#include "mixer.h"

struct sun_statsframe stats_frame;

static GtkWidget *configure_win;
static GtkWidget *buffer_size_spin, *buffer_pre_spin;
static GtkWidget *adevice_entry, *actldevice_entry, *mdevice_entry;
static GtkWidget *keepopen_cbutton;
static char devaudio[64], devaudioctl[64], devmixer[64], mixer_toggle[64];

/* One row of the volume-controls-device GtkDropDown: the mixer device
 * index behind the display name, what each GTK2 option menu item's
 * activate used to carry as its data. */
struct mixervol_dev {
	gchar name[32];
	gint index;
};
static GArray *mixervol_devs = NULL;

static void configure_win_destroy();

static void configure_win_ok_cb(GtkWidget *w, gpointer data)
{
	ConfigFile *cfgfile;

	strcpy(audio.devaudio, gtk_editable_get_text(GTK_EDITABLE(adevice_entry)));
	strcpy(audio.devmixer, gtk_editable_get_text(GTK_EDITABLE(mdevice_entry)));

	audio.req_buffer_size = gtk_spin_button_get_value_as_int(
		GTK_SPIN_BUTTON(buffer_size_spin));
	audio.req_prebuffer_size = gtk_spin_button_get_value_as_int(
		GTK_SPIN_BUTTON(buffer_pre_spin));

	if (sun_mixer_open() == 0)
	{
		audio.mixer_keepopen = gtk_check_button_get_active(
			GTK_CHECK_BUTTON(keepopen_cbutton));
		sun_mixer_close();
	}

	cfgfile = xmms_cfg_open_default_file();

	xmms_cfg_write_string(cfgfile, "sun",
			      "audio_devaudio", audio.devaudio);
	xmms_cfg_write_string(cfgfile, "sun",
			      "audio_devaudioctl", audio.devaudioctl);
	xmms_cfg_write_string(cfgfile, "sun",
			      "audio_devmixer", audio.devmixer);

	xmms_cfg_write_string(cfgfile, "sun",
			      "mixer_voldev", audio.mixer_voldev);
	xmms_cfg_write_boolean(cfgfile, "sun",
			       "mixer_keepopen", audio.mixer_keepopen);

	xmms_cfg_write_int(cfgfile, "sun",
			   "buffer_size", audio.req_buffer_size);
	xmms_cfg_write_int(cfgfile, "sun",
			   "prebuffer_size", audio.req_prebuffer_size);

	xmms_cfg_write_default_file(cfgfile);
	xmms_cfg_free(cfgfile);

	gtk_window_destroy(GTK_WINDOW(configure_win));
}

static void configure_win_cancel_cb(GtkWidget *w, gpointer data)
{
	gtk_window_destroy(GTK_WINDOW(configure_win));
}

static void mixer_cbutton_toggled_cb(GtkWidget *w, gpointer data)
{
	int id = GPOINTER_TO_INT(data);
	mixer_ctrl_t mixer;

	if (sun_mixer_open() == 0)
	{
		mixer.type = AUDIO_MIXER_ENUM;
		mixer.dev = id;
		mixer_toggle[id] = !mixer_toggle[id];
		mixer.un.ord = mixer_toggle[id];

		if (ioctl(audio.mixerfd, AUDIO_MIXER_WRITE, &mixer) != 0)
			g_warning("Could not toggle mixer setting %i", id);
		sun_mixer_close();
	}
}

static void configure_win_mixer_volume_dev_cb(GtkWidget *w, gpointer data)
{
	mixer_devinfo_t info;

	if (sun_mixer_open() == 0)
	{
		info.index = GPOINTER_TO_INT(data);
		if (!ioctl(audio.mixerfd, AUDIO_MIXER_DEVINFO, &info))
			strcpy(audio.mixer_voldev, info.label.name);
		sun_mixer_close();
	}
}

/* notify::selected on the volume-controls-device GtkDropDown: the
 * row's mixer index is what the GTK2 option menu item activate carried. */
static void configure_win_mixer_volume_dev_selected(GtkDropDown *dropdown,
						    GParamSpec *pspec,
						    gpointer data)
{
	guint index = gtk_drop_down_get_selected(dropdown);

	if (index == GTK_INVALID_LIST_POSITION || !mixervol_devs ||
	    index >= mixervol_devs->len)
		return;
	configure_win_mixer_volume_dev_cb(GTK_WIDGET(dropdown),
		GINT_TO_POINTER(g_array_index(mixervol_devs,
					       struct mixervol_dev,
					       index).index));
}

static void configure_win_destroy(void)
{
	stats_frame.active = 0;

	if (!pthread_mutex_lock(&stats_frame.active_mutex))
	{
		if (!pthread_mutex_lock(&stats_frame.audioctl_mutex))
		{
			if (stats_frame.fd)
			{
				close(stats_frame.fd);
				stats_frame.fd = 0;
			}
			pthread_mutex_unlock(&stats_frame.audioctl_mutex);
			pthread_mutex_destroy(&stats_frame.audioctl_mutex);
		}
		pthread_mutex_unlock(&stats_frame.active_mutex);
		pthread_mutex_destroy(&stats_frame.active_mutex);
	}
	configure_win = NULL;
}

static void configure_mixer_volumedev_scan(gchar *type, GtkDropDown *dropdown)
{
	mixer_devinfo_t info;
	GtkStringList *devices;
	guint i;

	if (sun_mixer_open() < 0)
		return;

	if (mixervol_devs)
		g_array_free(mixervol_devs, TRUE);
	mixervol_devs = g_array_new(FALSE, FALSE, sizeof (struct mixervol_dev));

	/* FIXME: info is used while undefined here */
	for (info.index = 0;
	     ioctl(audio.mixerfd, AUDIO_MIXER_DEVINFO, &info) == 0;
	     info.index++)
	{
		if (info.type == AUDIO_MIXER_VALUE)
		{
			struct mixervol_dev dev;

			strcpy(dev.name, info.label.name);
			dev.index = info.index;
			g_array_append_val(mixervol_devs, dev);
		}
	}

	/* The current device goes first, the way
	 * gtk_menu_reorder_child() moved it to the top. */
	for (i = 0; i < mixervol_devs->len; i++)
	{
		struct mixervol_dev *dev;

		dev = &g_array_index(mixervol_devs, struct mixervol_dev, i);
		if (!strcmp(dev->name, audio.mixer_voldev))
		{
			struct mixervol_dev current = *dev;

			g_array_remove_index(mixervol_devs, i);
			g_array_insert_val(mixervol_devs, 0, current);
			break;
		}
	}

	devices = gtk_string_list_new(NULL);
	for (i = 0; i < mixervol_devs->len; i++)
		gtk_string_list_append(devices,
			g_array_index(mixervol_devs, struct mixervol_dev,
				      i).name);
	gtk_drop_down_set_model(dropdown, G_LIST_MODEL(devices));
	g_object_unref(devices);
	/* GTK2's set_menu() showed the first row without activating
	 * it; select before the caller connects notify::selected so
	 * the initial display does not rewrite mixer_voldev. */
	if (mixervol_devs->len > 0)
		gtk_drop_down_set_selected(dropdown, 0);

	sun_mixer_close();
}

static void configure_adevice_box(GtkWidget *dev_vbox)
{
	GtkWidget *adevice_frame, *adevice_vbox;

	adevice_frame = gtk_frame_new(_("Audio device:"));
	gtk_box_append(GTK_BOX(dev_vbox), adevice_frame);

	adevice_vbox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 5);
	gtk_widget_set_margin_start(adevice_vbox, 5);
	gtk_widget_set_margin_end(adevice_vbox, 5);
	gtk_widget_set_margin_top(adevice_vbox, 5);
	gtk_widget_set_margin_bottom(adevice_vbox, 5);
	gtk_frame_set_child(GTK_FRAME(adevice_frame), adevice_vbox);

	strcpy(devaudio, audio.devaudio);

	adevice_entry = gtk_entry_new();
	gtk_editable_set_text(GTK_EDITABLE(adevice_entry), devaudio);
	gtk_box_append(GTK_BOX(adevice_vbox), adevice_entry);
	gtk_widget_set_hexpand(adevice_entry, TRUE);
	gtk_widget_set_vexpand(adevice_entry, TRUE);
}

static void configure_actldevice_box(GtkWidget *dev_vbox)
{
	GtkWidget *actldevice_frame, *actldevice_vbox;

	actldevice_frame = gtk_frame_new(_("Audio control device:"));
	gtk_box_append(GTK_BOX(dev_vbox), actldevice_frame);

	actldevice_vbox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 5);
	gtk_widget_set_margin_start(actldevice_vbox, 5);
	gtk_widget_set_margin_end(actldevice_vbox, 5);
	gtk_widget_set_margin_top(actldevice_vbox, 5);
	gtk_widget_set_margin_bottom(actldevice_vbox, 5);
	gtk_frame_set_child(GTK_FRAME(actldevice_frame), actldevice_vbox);

	strcpy(devaudioctl, audio.devaudioctl);

	actldevice_entry = gtk_entry_new();
	gtk_editable_set_text(GTK_EDITABLE(actldevice_entry), devaudioctl);
	gtk_box_append(GTK_BOX(actldevice_vbox), actldevice_entry);
	gtk_widget_set_hexpand(actldevice_entry, TRUE);
	gtk_widget_set_vexpand(actldevice_entry, TRUE);
}

static void configure_mdevice_box(GtkWidget *dev_vbox)
{
	GtkWidget *mdevice_frame, *mdevice_vbox;

	mdevice_frame = gtk_frame_new(_("Mixer device:"));
	gtk_box_append(GTK_BOX(dev_vbox), mdevice_frame);

	mdevice_vbox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
	gtk_widget_set_margin_start(mdevice_vbox, 5);
	gtk_widget_set_margin_end(mdevice_vbox, 5);
	gtk_widget_set_margin_top(mdevice_vbox, 5);
	gtk_widget_set_margin_bottom(mdevice_vbox, 5);
	gtk_frame_set_child(GTK_FRAME(mdevice_frame), mdevice_vbox);

	strcpy(devmixer, audio.devmixer);

	mdevice_entry = gtk_entry_new();
	gtk_editable_set_text(GTK_EDITABLE(mdevice_entry), devmixer);
	gtk_box_append(GTK_BOX(mdevice_vbox), mdevice_entry);
	gtk_widget_set_hexpand(mdevice_entry, TRUE);
	gtk_widget_set_vexpand(mdevice_entry, TRUE);

}


static void configure_devices_frame(GtkWidget *vbox, GtkWidget * notebook)
{
	GtkWidget *dev_vbox;

	dev_vbox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 5);
	gtk_widget_set_margin_start(dev_vbox, 5);
	gtk_widget_set_margin_end(dev_vbox, 5);
	gtk_widget_set_margin_top(dev_vbox, 5);
	gtk_widget_set_margin_bottom(dev_vbox, 5);

	configure_adevice_box(dev_vbox);
	configure_actldevice_box(dev_vbox);
	configure_mdevice_box(dev_vbox);

	gtk_notebook_append_page(GTK_NOTEBOOK(notebook), dev_vbox,
				 gtk_label_new(_("Devices")));
}


static void configure_buffering_frame(GtkWidget *vbox, GtkWidget * notebook)
{
	GtkWidget *buffer_frame, *buffer_vbox, *buffer_table;
	GtkWidget *buffer_size_box, *buffer_size_label;
	GtkAdjustment *buffer_size_adj, *buffer_pre_adj;
	GtkWidget *buffer_pre_box, *buffer_pre_label;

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

	buffer_size_adj = gtk_adjustment_new(audio.req_buffer_size,
					     200, 131072, 100, 100, 100);

	buffer_size_spin = gtk_spin_button_new(buffer_size_adj, 8, 0);

	/* gtk_widget_set_usize() becomes set_size_request(). */
	gtk_widget_set_size_request(buffer_size_spin, 60, -1);
	gtk_box_append(GTK_BOX(buffer_size_box), buffer_size_spin);

	buffer_pre_box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 5);
	gtk_grid_attach(GTK_GRID(buffer_table), buffer_pre_box, 1, 0, 1, 1);
	buffer_pre_label = gtk_label_new(_("Pre-buffer (percent):"));
	gtk_box_append(GTK_BOX(buffer_pre_box), buffer_pre_label);

	buffer_pre_adj = gtk_adjustment_new(audio.req_prebuffer_size,
					    0, 90, 1, 1, 1);
	buffer_pre_spin = gtk_spin_button_new(buffer_pre_adj, 1, 0);

	gtk_widget_set_size_request(buffer_pre_spin, 60, -1);
	gtk_box_append(GTK_BOX(buffer_pre_box), buffer_pre_spin);

	gtk_notebook_append_page(GTK_NOTEBOOK(notebook), buffer_frame,
				 gtk_label_new(_("Buffering")));
}

static void configure_mixer_toggle_button(GtkWidget *vbox, gchar *devname, gchar *label)
{
	GtkWidget *toggle_cbutton;
	gint devid;
	mixer_ctrl_t mixer;

	if (!sun_mixer_get_dev(audio.mixerfd, &devid, devname))
	{
		mixer.type = AUDIO_MIXER_ENUM;
		mixer.dev = devid;

		if (!ioctl(audio.mixerfd, AUDIO_MIXER_READ, &mixer))
		{
			toggle_cbutton =
				gtk_check_button_new_with_label(_(label));
			gtk_box_append(GTK_BOX(vbox), toggle_cbutton);
			gtk_widget_set_hexpand(toggle_cbutton, TRUE);
			gtk_widget_set_vexpand(toggle_cbutton, TRUE);

			if (mixer.un.ord)
			{
				gtk_check_button_set_active(
				    GTK_CHECK_BUTTON(toggle_cbutton), TRUE);
				mixer_toggle[mixer.dev]++;
			}
			else
			{
				mixer_toggle[mixer.dev] = 0;
			}

			g_signal_connect(toggle_cbutton, "toggled",
			    G_CALLBACK(mixer_cbutton_toggled_cb),
			    GINT_TO_POINTER(mixer.dev));
		}
	}
}


static void configure_mixer_box(GtkWidget *vbox, GtkWidget *notebook)
{
	GtkWidget *mixervol_frame, *mixervol_box;
	GtkWidget *mixervol_drop;

	mixervol_frame = gtk_frame_new(_("Volume controls device:"));
	gtk_box_append(GTK_BOX(vbox), mixervol_frame);

	mixervol_box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
	gtk_widget_set_margin_start(mixervol_box, 5);
	gtk_widget_set_margin_end(mixervol_box, 5);
	gtk_widget_set_margin_top(mixervol_box, 5);
	gtk_widget_set_margin_bottom(mixervol_box, 5);
	gtk_frame_set_child(GTK_FRAME(mixervol_frame), mixervol_box);

	/* GTK2 option menu becomes a GtkDropDown; the scan fills its
	 * model and mixervol_devs[] maps rows to mixer indexes. */
	mixervol_drop = gtk_drop_down_new(NULL, NULL);
	gtk_box_append(GTK_BOX(mixervol_box), mixervol_drop);
	gtk_widget_set_hexpand(mixervol_drop, TRUE);
	gtk_widget_set_vexpand(mixervol_drop, TRUE);

	configure_mixer_volumedev_scan("Volume devices:",
				       GTK_DROP_DOWN(mixervol_drop));
	g_signal_connect(mixervol_drop, "notify::selected",
			 G_CALLBACK(configure_win_mixer_volume_dev_selected),
			 NULL);

	keepopen_cbutton = gtk_check_button_new_with_label(
		_("XMMS uses mixer exclusively."));
	if (audio.mixer_keepopen)
		gtk_check_button_set_active(
			GTK_CHECK_BUTTON(keepopen_cbutton), TRUE);

	gtk_box_append(GTK_BOX(vbox), keepopen_cbutton);
	gtk_widget_set_hexpand(keepopen_cbutton, TRUE);
	gtk_widget_set_vexpand(keepopen_cbutton, TRUE);

	if (sun_mixer_open() == 0)
	{
		configure_mixer_toggle_button(vbox, "bassboost", "Bass boost");
		configure_mixer_toggle_button(vbox, "loudness", "Loudness");
		configure_mixer_toggle_button(vbox, "spatial", "Spatial");
		configure_mixer_toggle_button(vbox, "surround", "Surround");
		configure_mixer_toggle_button(vbox, "enhanced", "Enhanced");
		configure_mixer_toggle_button(vbox, "preamp", "Preamp");
		configure_mixer_toggle_button(vbox, "swap", "Swap channels");
		sun_mixer_close();
	}
}


static void configure_mixer_frame(GtkWidget *vbox, GtkWidget *notebook)
{
	GtkWidget *mixervol_vbox;

	mixervol_vbox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 5);
	gtk_widget_set_margin_start(mixervol_vbox, 5);
	gtk_widget_set_margin_end(mixervol_vbox, 5);
	gtk_widget_set_margin_top(mixervol_vbox, 5);
	gtk_widget_set_margin_bottom(mixervol_vbox, 5);

	configure_mixer_box(mixervol_vbox, notebook);

	gtk_notebook_append_page(GTK_NOTEBOOK(notebook),
				 mixervol_vbox, gtk_label_new(_("Mixer")));
}


static void configure_stats_loop(void)
{
	if (pthread_mutex_lock(&stats_frame.active_mutex) != 0)
	{
		perror("active_mutex");
		return;
	}

	while (stats_frame.active && stats_frame.fd)
	{
		audio_info_t info;
		int wseek;
		int rerror;
		char sl[32];

		pthread_mutex_lock(&stats_frame.audioctl_mutex);

		sl[0] = '\0';

		if (!ioctl(stats_frame.fd, AUDIO_GETINFO, &info))
		{
			char s[128];

			sprintf(s, "Currently %s",
				(info.mode == AUMODE_PLAY) ? "playing" :
				(info.mode == AUMODE_RECORD) ? "recording" :
				(info.mode == AUMODE_PLAY_ALL) ? "playing" :
				"not playing");

			if (info.mode == AUMODE_PLAY)
			{
				sprintf(s, "%s at %i Hz (%i-bit %s)", s,
					info.play.sample_rate, info.play.precision,
					audio.output->name);
				sprintf(sl,"%i samples, %i error(s). %s",
					info.play.samples, info.play.error,
					info.play.active ?
					"I/O in progress." : "");
			}
			gtk_label_set_text(GTK_LABEL(stats_frame.mode_label),
					   s);

			sprintf(s, "H/W block: %i bytes. Buffer: %i bytes",
				info.blocksize, info.play.buffer_size);
			gtk_label_set_text(
				GTK_LABEL(stats_frame.blocksize_label), s);
		}
		gtk_label_set_text(GTK_LABEL(stats_frame.ooffs_label), sl);

		pthread_mutex_unlock(&stats_frame.audioctl_mutex);
		xmms_usleep(400000);
	}
	pthread_mutex_unlock(&stats_frame.active_mutex);

	pthread_exit(NULL);
}

static void configure_status_frame(GtkWidget *vbox, GtkWidget *notebook)
{
	GtkWidget *status_vbox;
	GtkWidget *name_label, *props_label;
	pthread_t loop_thread;

	memset(&stats_frame, 0, sizeof(struct sun_statsframe));

	if (pthread_mutex_init(&stats_frame.audioctl_mutex, NULL) != 0)
	{
		perror("audioctl_mutex");
		return;
	}
	if (pthread_mutex_init(&stats_frame.active_mutex, NULL) != 0)
	{
		perror("active_mutex");
		return;
	}
	status_vbox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 5);
	gtk_widget_set_margin_start(status_vbox, 5);
	gtk_widget_set_margin_end(status_vbox, 5);
	gtk_widget_set_margin_top(status_vbox, 5);
	gtk_widget_set_margin_bottom(status_vbox, 5);

	name_label = gtk_label_new(NULL);
	gtk_box_append(GTK_BOX(status_vbox), name_label);
	props_label = gtk_label_new(NULL);
	gtk_box_append(GTK_BOX(status_vbox), props_label);

	stats_frame.mode_label = gtk_label_new(NULL);
	gtk_box_append(GTK_BOX(status_vbox), stats_frame.mode_label);
	stats_frame.blocksize_label = gtk_label_new(NULL);
	gtk_box_append(GTK_BOX(status_vbox),
	    stats_frame.blocksize_label);
	stats_frame.ooffs_label = gtk_label_new(NULL);
	gtk_box_append(GTK_BOX(status_vbox), stats_frame.ooffs_label);

	gtk_notebook_append_page(GTK_NOTEBOOK(notebook), status_vbox,
				 gtk_label_new(_("Status")));

	if ((stats_frame.fd = open(audio.devaudioctl, O_RDWR)) >= 0)
	{
		audio_device_t device;
		int props;

		if (ioctl(stats_frame.fd, AUDIO_GETDEV, &device) >= 0)
		{
			char *s = g_strdup_printf("%s - %s(4) %s",
				device.name, device.config, device.version);
			gtk_label_set_text(GTK_LABEL(name_label), s);
			g_free(s);
		}
		if (ioctl(stats_frame.fd, AUDIO_GETPROPS, &props) >= 0)
		{
			char s[32];
			s[0] = '\0';

			if ((props & AUDIO_PROP_FULLDUPLEX) ==
			    AUDIO_PROP_FULLDUPLEX)
				sprintf(s, "FULLDUPLEX ");
			if ((props & AUDIO_PROP_MMAP) == AUDIO_PROP_MMAP)
				sprintf(s, "%s MMAP ", s);
			if ((props & AUDIO_PROP_INDEPENDENT) ==
			    AUDIO_PROP_INDEPENDENT)
				sprintf(s, "%s INDEPENDENT ", s);

			gtk_label_set_text(GTK_LABEL(props_label), s);
		}
	}
	stats_frame.active++;
	pthread_create(&loop_thread, NULL, (void *) configure_stats_loop, NULL);
}

void sun_configure(void)
{
	GtkWidget *vbox, *notebook;
	GtkWidget *bbox, *ok, *cancel;

	if (configure_win)
	{
		/* gdk_window_raise() is gone: present() raises and
		 * focuses an open window. */
		gtk_window_present(GTK_WINDOW(configure_win));
		return;
	}
	configure_win = gtk_window_new();
	g_signal_connect(configure_win, "destroy",
			 G_CALLBACK(configure_win_destroy), NULL);

	gtk_window_set_title(GTK_WINDOW(configure_win),
			     _("Sun driver configuration"));
	/* gtk_window_set_policy(FALSE, FALSE, FALSE): GTK4 only keeps
	 * the grow half as gtk_window_set_resizable(); and
	 * gtk_window_set_position(GTK_WIN_POS_MOUSE) is gone - GTK4
	 * leaves placement to the window manager. */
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

	configure_devices_frame(vbox, notebook);
	configure_buffering_frame(vbox, notebook);
	configure_mixer_frame(vbox, notebook);
	configure_status_frame(vbox, notebook);

	/* gtk_hbutton_box_new() + GTK_BUTTONBOX_END becomes a
	 * homogeneous box aligned to the end of the window. */
	bbox = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 5);
	gtk_box_set_homogeneous(GTK_BOX(bbox), TRUE);
	gtk_widget_set_halign(bbox, GTK_ALIGN_END);
	gtk_box_append(GTK_BOX(vbox), bbox);

	ok = gtk_button_new_with_label(_("OK"));
	g_signal_connect(ok, "clicked",
			 G_CALLBACK(configure_win_ok_cb), NULL);
	gtk_box_append(GTK_BOX(bbox), ok);
	/* GTK2 flagged the buttons GTK_CAN_DEFAULT and grabbed one;
	 * GTK4 has one default widget per window. */
	gtk_window_set_default_widget(GTK_WINDOW(configure_win), ok);

	cancel = gtk_button_new_with_label(_("Cancel"));
	g_signal_connect(cancel, "clicked",
			 G_CALLBACK(configure_win_cancel_cb), NULL);
	gtk_box_append(GTK_BOX(bbox), cancel);

	/* Children are visible by default in GTK4; present() replaces
	 * gtk_widget_show_all(). */
	gtk_window_present(GTK_WINDOW(configure_win));
}
