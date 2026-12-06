#include "Sun.h"
#include <sys/ioctl.h>
#include <strings.h>
#include <math.h>
#include <xmms/i18n.h>

static GtkWidget *configure_win;

/* Audio device tab widgets */
static GtkWidget *audio_device_option;
static GtkWidget *audio_device_always_audiodev;

static GtkWidget *port_chk_speaker, *port_chk_headphones, *port_chk_lineout;

/* buffer size tab widgets */
static GtkWidget *buffer_pre_spin, *buffer_size_spin;

static gchar *audio_device;

/* The device path behind each row of the audio-device GtkDropDown,
 * parallel to the GtkStringList scan_devices() builds. The array is
 * never freed: audio_device and sun_cfg.audio_device keep pointing
 * into it, the way the GTK2 option menu items' data used to leak with
 * the menu. */
static GPtrArray *audio_device_paths = NULL;

/* configure_write(); Write configuration to file */
static void configure_write()
{
	ConfigFile *cfgfile;

	cfgfile = xmms_cfg_open_default_file();
	
	xmms_cfg_write_string(cfgfile, "Sun", "audio_device", sun_cfg.audio_device);
	xmms_cfg_write_int(cfgfile, "Sun", "always_use_audiodev", sun_cfg.always_audiodev );
	xmms_cfg_write_int(cfgfile, "Sun", "buffer_size", sun_cfg.buffer_size);
	xmms_cfg_write_int(cfgfile, "Sun", "prebuffer", sun_cfg.prebuffer);
	xmms_cfg_write_int(cfgfile, "Sun", "speaker", (sun_cfg.channel_flags & AUDIO_SPEAKER) != 0);
	xmms_cfg_write_int(cfgfile, "Sun", "line_out", (sun_cfg.channel_flags & AUDIO_LINE_OUT) != 0);
	xmms_cfg_write_int(cfgfile, "Sun", "headphone", (sun_cfg.channel_flags & AUDIO_HEADPHONE) != 0);
	xmms_cfg_write_default_file(cfgfile);
	xmms_cfg_free(cfgfile);
}

/* Handler for "APPLY"/"OK" buttons */
static void configure_win_apply_cb(GtkWidget *w, gpointer data)
{
	sun_cfg.audio_device = audio_device;
	sun_cfg.buffer_size = gtk_spin_button_get_value_as_int(GTK_SPIN_BUTTON(buffer_size_spin));
	sun_cfg.prebuffer = gtk_spin_button_get_value_as_int(GTK_SPIN_BUTTON(buffer_pre_spin));
	sun_cfg.channel_flags = ((gtk_check_button_get_active(GTK_CHECK_BUTTON(port_chk_lineout)) ? AUDIO_LINE_OUT : 0) |
				 (gtk_check_button_get_active(GTK_CHECK_BUTTON(port_chk_speaker)) ? AUDIO_SPEAKER : 0) |
				 (gtk_check_button_get_active(GTK_CHECK_BUTTON(port_chk_headphones)) ? AUDIO_HEADPHONE : 0));
	sun_cfg.always_audiodev = gtk_check_button_get_active(GTK_CHECK_BUTTON(audio_device_always_audiodev));
	configure_write();

	abuffer_set_dev();
}

static void configure_win_audio_dev_cb(GtkWidget *widget, gchar *device)
{
	audio_device = device;
}

/* notify::selected on the audio-device GtkDropDown: the row's device
 * path is what each GTK2 option menu item's activate used to carry. */
static void configure_win_audio_dev_selected(GtkDropDown *dropdown,
					     GParamSpec *pspec, gpointer data)
{
	guint index = gtk_drop_down_get_selected(dropdown);

	if (index == GTK_INVALID_LIST_POSITION || !audio_device_paths ||
	    index >= audio_device_paths->len)
		return;
	configure_win_audio_dev_cb(GTK_WIDGET(dropdown),
				   g_ptr_array_index(audio_device_paths,
						     index));
}

static gchar * device_name(gchar *file_name)
{
	int fd;
	gchar *name = NULL;
	gchar *ctl_name;

	/* Use the ctl device to prevent a lock on any device being
	   used by another process; also for CD output */
	ctl_name = g_strconcat(file_name, "ctl", NULL);
  
	fd = open(ctl_name, O_RDONLY);
	g_free(ctl_name);
	if (fd != -1)
	{
		audio_device_t device;
		if (ioctl(fd, AUDIO_GETDEV, &device) >= 0)
			name = g_strdup(device.name);

		close (fd);
	}

	return name;
}

/* The /dev/sound scan fills a GtkStringList behind the device
 * GtkDropDown (GTK2 option menu's menu items become rows); returns the
 * row matching default_name, like the old menu index. */
static gint scan_devices(gchar *type, GtkDropDown *dropdown,
			 gchar *default_name)
{
	gchar *name;
	gchar *default_device;
	GtkStringList *devices;

	gint index;
	gint menu_index = 0;
	gint default_index = -1;

	devices = gtk_string_list_new(NULL);
	if (!audio_device_paths)
		audio_device_paths = g_ptr_array_new_with_free_func(g_free);

	default_device = getenv("AUDIODEV");
	if (! default_device)
		default_device = "/dev/audio";

	/* Check first the default audio device. */
	name = device_name (default_device);
	if (name)
	{
		gchar *tem = g_strdup_printf(_("Default - %s"), name);
		gtk_string_list_append(devices, tem);
		g_free(tem);
		g_ptr_array_add(audio_device_paths,
				g_strdup(default_device));
		g_free(name);
		
		if (default_name && strcmp (default_name, default_device) == 0)
			default_index = menu_index;
		menu_index ++;
	}

	/* Scan up to ten devices. */
	for (index = 0; index < 10; index ++)
	{
		gchar *devname = g_strdup_printf("/dev/sound/%d", index);

		name = device_name(devname);
		if (name)
		{
			gchar *tem = g_strdup_printf(_("Soundcard #%d - %s"), index, name);
			gtk_string_list_append(devices, tem);
			g_free(tem);
			g_ptr_array_add(audio_device_paths, devname);
			g_free(name);

			if (default_name && strcmp(default_name, devname) == 0)
				default_index = menu_index;
			menu_index ++;
		}
		else
			g_free(devname);
	}

	gtk_drop_down_set_model(dropdown, G_LIST_MODEL(devices));
	g_object_unref(devices);
	return default_index;
}

void abuffer_configure(void)
{
	GtkWidget *vbox, *notebook;
	GtkWidget *port_frame, *port_vbox;
	GtkWidget *audio_vbox, *audio_device_frame, *audio_device_box;
	GtkAdjustment *buffer_size_adj, *buffer_pre_adj;
	GtkWidget *buffer_frame, *buffer_vbox, *buffer_table;
	GtkWidget *buffer_size_box, *buffer_size_label;
	GtkWidget *buffer_pre_box, *buffer_pre_label;
	GtkWidget *bbox, *ok, *cancel, *apply;

	int default_index = -1;
	guint n_rows, selected;

	configure_win = gtk_window_new();
	gtk_window_set_title(GTK_WINDOW(configure_win), _("Configure Solaris driver"));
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

	/********************/
	/* Audio device tab */
	/********************/
	audio_vbox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 5);
	gtk_widget_set_margin_start(audio_vbox, 5);
	gtk_widget_set_margin_end(audio_vbox, 5);
	gtk_widget_set_margin_top(audio_vbox, 5);
	gtk_widget_set_margin_bottom(audio_vbox, 5);

	audio_device_frame = gtk_frame_new("Audio device:");
	gtk_box_append(GTK_BOX(audio_vbox), audio_device_frame);

	audio_device_box = gtk_box_new (GTK_ORIENTATION_VERTICAL, 0);
	gtk_widget_set_margin_start(audio_device_box, 5);
	gtk_widget_set_margin_end(audio_device_box, 5);
	gtk_widget_set_margin_top(audio_device_box, 5);
	gtk_widget_set_margin_bottom(audio_device_box, 5);
	gtk_frame_set_child(GTK_FRAME(audio_device_frame),
			  audio_device_box);

	/* GTK2 option menu becomes a GtkDropDown; notify::selected
	 * replaces each menu item's "activate". */
	audio_device_option = gtk_drop_down_new(NULL, NULL);
	gtk_box_append(GTK_BOX(audio_device_box), audio_device_option);
	gtk_widget_set_hexpand(audio_device_option, TRUE);
	gtk_widget_set_vexpand(audio_device_option, TRUE);
	default_index = scan_devices("Audio devices:",
				     GTK_DROP_DOWN(audio_device_option),
				     sun_cfg.audio_device);
	audio_device = sun_cfg.audio_device;
	/* set_history() used to activate the item; select before the
	 * connect below so the initial display keeps audio_device at
	 * the configured value, and show the first row when the
	 * configured device is not in the list (GTK2's default). */
	n_rows = g_list_model_get_n_items(
		G_LIST_MODEL(gtk_drop_down_get_model(
			GTK_DROP_DOWN(audio_device_option))));
	selected = GTK_INVALID_LIST_POSITION;
	if (default_index >= 0 && (guint) default_index < n_rows)
		selected = default_index;
	else if (n_rows > 0)
		selected = 0;
	if (selected != GTK_INVALID_LIST_POSITION)
		gtk_drop_down_set_selected(GTK_DROP_DOWN(audio_device_option),
					   selected);
	g_signal_connect(audio_device_option, "notify::selected",
			 G_CALLBACK(configure_win_audio_dev_selected), NULL);

	audio_device_always_audiodev = gtk_check_button_new_with_label(_("Always use AUDIODEV environment variable"));
	gtk_check_button_set_active(GTK_CHECK_BUTTON(audio_device_always_audiodev),
				     sun_cfg.always_audiodev == 1);
	gtk_box_append(GTK_BOX(audio_device_box), audio_device_always_audiodev);

	port_frame = gtk_frame_new(_("Output ports:"));
	
	gtk_box_append(GTK_BOX(audio_vbox), port_frame);

	port_vbox = gtk_box_new(GTK_ORIENTATION_VERTICAL,0);
	gtk_frame_set_child(GTK_FRAME(port_frame), port_vbox);

	gtk_widget_set_margin_start(port_vbox, 5);
	gtk_widget_set_margin_end(port_vbox, 5);
	gtk_widget_set_margin_top(port_vbox, 5);
	gtk_widget_set_margin_bottom(port_vbox, 5);

	port_chk_lineout = gtk_check_button_new_with_label(_("Line out"));
	port_chk_headphones = gtk_check_button_new_with_label(_("Headphones"));
	port_chk_speaker = gtk_check_button_new_with_label(_("Internal speaker"));
	gtk_box_append(GTK_BOX(port_vbox), port_chk_lineout);
	gtk_box_append(GTK_BOX(port_vbox), port_chk_headphones);
	gtk_box_append(GTK_BOX(port_vbox), port_chk_speaker);

	/*
	 * Set buttons to correct state
	 * First, get current state of buttons in case they've been changed by
	 * eg audiocontrol
	 */
	if (abuffer_isopen())
		abuffer_update_dev();

	/* gtk_toggle_button_set_state() becomes
	 * gtk_check_button_set_active(). */
	gtk_check_button_set_active(GTK_CHECK_BUTTON(port_chk_lineout),
				    !!(sun_cfg.channel_flags & AUDIO_LINE_OUT));
	gtk_check_button_set_active(GTK_CHECK_BUTTON(port_chk_headphones), 
				    !!(sun_cfg.channel_flags & AUDIO_HEADPHONE));
	gtk_check_button_set_active(GTK_CHECK_BUTTON(port_chk_speaker),
				    !!(sun_cfg.channel_flags & AUDIO_SPEAKER));

	gtk_notebook_append_page(GTK_NOTEBOOK(notebook),
				 audio_vbox, gtk_label_new(_("Devices")));

	buffer_frame = gtk_frame_new(_("Buffering:"));
	gtk_widget_set_margin_start(buffer_frame, 5);
	gtk_widget_set_margin_end(buffer_frame, 5);
	gtk_widget_set_margin_top(buffer_frame, 5);
	gtk_widget_set_margin_bottom(buffer_frame, 5);

	buffer_vbox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
	gtk_frame_set_child(GTK_FRAME(buffer_frame), buffer_vbox);

	/* gtk_table_new(1, 2, TRUE) + attach_defaults becomes a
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
	buffer_size_adj = gtk_adjustment_new(sun_cfg.buffer_size, 100, 10000, 100, 100, 100);
	buffer_size_spin = gtk_spin_button_new(buffer_size_adj, 8, 0);
	/* gtk_widget_set_usize() becomes set_size_request(). */
	gtk_widget_set_size_request(buffer_size_spin, 60, -1);
	gtk_box_append(GTK_BOX(buffer_size_box), buffer_size_spin);
    
	buffer_pre_box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 5);
	gtk_grid_attach(GTK_GRID(buffer_table), buffer_pre_box, 1, 0, 1, 1);
	buffer_pre_label = gtk_label_new(_("Pre-buffer (percent):"));
	gtk_box_append(GTK_BOX(buffer_pre_box), buffer_pre_label);
	buffer_pre_adj = gtk_adjustment_new(sun_cfg.prebuffer, 0, 90, 1, 1, 1);
	buffer_pre_spin = gtk_spin_button_new(buffer_pre_adj, 1, 0);
	gtk_widget_set_size_request(buffer_pre_spin, 60, -1);
	gtk_box_append(GTK_BOX(buffer_pre_box), buffer_pre_spin);

	gtk_notebook_append_page(GTK_NOTEBOOK(notebook), buffer_frame, gtk_label_new(_("Buffering")));

	/* gtk_hbutton_box_new() + GTK_BUTTONBOX_END becomes a
	 * homogeneous box aligned to the end of the window. */
	bbox = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 5);
	gtk_box_set_homogeneous(GTK_BOX(bbox), TRUE);
	gtk_widget_set_halign(bbox, GTK_ALIGN_END);
	gtk_box_append(GTK_BOX(vbox), bbox);
    
	ok = gtk_button_new_with_label(_("OK"));
	g_signal_connect(ok, "clicked", G_CALLBACK(configure_win_apply_cb), NULL);
	g_signal_connect_swapped(ok, "clicked",
				 G_CALLBACK(gtk_window_destroy), configure_win);
	gtk_box_append(GTK_BOX(bbox), ok);
	/* GTK2 flagged the buttons GTK_CAN_DEFAULT and grabbed one;
	 * GTK4 has one default widget per window. */
	gtk_window_set_default_widget(GTK_WINDOW(configure_win), ok);

	apply = gtk_button_new_with_label(_("Apply"));
	g_signal_connect(apply, "clicked", G_CALLBACK(configure_win_apply_cb), NULL);
	gtk_box_append(GTK_BOX(bbox), apply);
	
	cancel = gtk_button_new_with_label(_("Cancel"));
	g_signal_connect_swapped(cancel, "clicked",
				 G_CALLBACK(gtk_window_destroy), configure_win);
	gtk_box_append(GTK_BOX(bbox), cancel);
	
	/* Children are visible by default in GTK4; present() replaces
	 * gtk_widget_show_all(). */
	gtk_window_present(GTK_WINDOW(configure_win));
}
