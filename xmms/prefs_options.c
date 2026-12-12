#include "xmms.h"
#include "libxmms/util.h"
#include "libxmms/titlestring.h"
#include "prefs_options.h"

struct option_info {
	GtkWidget *button;
	gboolean *cfg;
};

struct PrefsOptions {
	GtkWidget *options_page;
	GtkWidget *fonts_page;
	GtkWidget *title_page;
	GtkWidget *snap_entry;
	GtkWidget *pause_entry;
	GtkWidget *mouse_spin;
	GtkWidget *playlist_font_entry;
	GtkWidget *mainwin_font_entry;
	GtkWidget *title_entry;
	GList *option_list;
	gboolean is_opening;
};

static void rt_toggled(GtkCheckButton *button, gpointer data)
{
	PrefsOptions *options = data;

	if (!gtk_check_button_get_active(button) || options->is_opening)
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

static GtkWidget *option_new(PrefsOptions *options, gboolean *cfg)
{
	struct option_info *info;

	info = g_malloc(sizeof(struct option_info));
	info->button = gtk_check_button_new();
	info->cfg = cfg;
	options->option_list = g_list_prepend(options->option_list, info);

	return info->button;
}

static GtkWidget *option_new_with_label(PrefsOptions *options, gboolean *cfg,
					const char *label)
{
	GtkWidget *button;

	button = option_new(options, cfg);
	gtk_check_button_set_label(GTK_CHECK_BUTTON(button), label);

	return button;
}

static GtkWidget *option_new_to_grid(PrefsOptions *options, gboolean *cfg,
				     const char *label, GtkGrid *grid,
				     int x, int y)
{
	GtkWidget *button;

	button = option_new_with_label(options, cfg, label);
	gtk_grid_attach(grid, button, x, y, 1, 1);

	return button;
}

static GtkWidget *radio_new(PrefsOptions *options, gboolean *cfg,
			    GtkCheckButton *group)
{
	struct option_info *info;
	GtkWidget *button = gtk_check_button_new();

	if (group)
		gtk_check_button_set_group(GTK_CHECK_BUTTON(button), group);
	if (cfg != NULL)
	{
		info = g_malloc(sizeof(struct option_info));
		info->button = button;
		info->cfg = cfg;
		options->option_list = g_list_prepend(options->option_list, info);
	}

	return button;
}

static GtkWidget *radio_new_with_label(PrefsOptions *options, gboolean *cfg,
				       GtkCheckButton *group,
				       const char *label)
{
	GtkWidget *button;

	button = radio_new(options, cfg, group);
	gtk_check_button_set_label(GTK_CHECK_BUTTON(button), label);

	return button;
}

static void margins(GtkWidget *widget, gint space)
{
	gtk_widget_set_margin_start(widget, space);
	gtk_widget_set_margin_end(widget, space);
	gtk_widget_set_margin_top(widget, space);
	gtk_widget_set_margin_bottom(widget, space);
}

static GtkWidget *build_options_page(PrefsOptions *options)
{
	GtkWidget *page, *frame, *grid;
	GtkWidget *gi_box, *gi_label, *giop, *giod, *giol;
	GtkWidget *pbs_box, *pbs, *pbs_label, *sw_box, *sw, *sd_label;
	GtkWidget *mouse_box, *mouse_label, *opt;
	GtkAdjustment *mouse_adj;

	page = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
	frame = gtk_frame_new(_("Options"));
	xmms_box_pack_start(GTK_BOX(page), frame, FALSE, 0);

	grid = gtk_grid_new();
	gtk_grid_set_column_spacing(GTK_GRID(grid), 10);
	gtk_grid_set_row_spacing(GTK_GRID(grid), 2);
	margins(grid, 5);
	gtk_frame_set_child(GTK_FRAME(frame), grid);

	gi_box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 3);
	gi_label = gtk_label_new(_("Read info on"));
	gtk_box_append(GTK_BOX(gi_box), gi_label);
	giop = radio_new_with_label(options, NULL, NULL, _("play"));
	gtk_widget_set_tooltip_text(giop,
		_("Read song title and length only when starting to play"));
	gtk_box_append(GTK_BOX(gi_box), giop);
	giod = radio_new_with_label(options, &cfg.get_info_on_demand,
				    GTK_CHECK_BUTTON(giop), _("demand"));
	gtk_widget_set_tooltip_text(giod,
		_("Read song title and length when the song is visible in the playlist"));
	gtk_box_append(GTK_BOX(gi_box), giod);
	giol = radio_new_with_label(options, &cfg.get_info_on_load,
				    GTK_CHECK_BUTTON(giop), _("load"));
	gtk_widget_set_tooltip_text(giol,
		_("Read song title and length as soon as the song is loaded to the playlist"));
	gtk_box_append(GTK_BOX(gi_box), giol);
	gtk_grid_attach(GTK_GRID(grid), gi_box, 0, 0, 1, 1);
	option_new_to_grid(options, &cfg.allow_multiple_instances, _("Allow multiple instances"), GTK_GRID(grid), 1, 0);
	option_new_to_grid(options, &cfg.convert_twenty, _("Convert %20 to space"), GTK_GRID(grid), 0, 1);
	opt = option_new_to_grid(options, &cfg.always_show_cb, _("Always show clutterbar"), GTK_GRID(grid), 1, 1);
	gtk_widget_set_tooltip_text(opt, _("The \"clutterbar\" is the row of buttons at the left side of the main window"));
	option_new_to_grid(options, &cfg.convert_underscore, _("Convert underscore to space"), GTK_GRID(grid), 0, 2);
	option_new_to_grid(options, &cfg.save_window_position, _("Save window positions"), GTK_GRID(grid), 1, 2);
	option_new_to_grid(options, &cfg.dim_titlebar, _("Dim titlebar when inactive"), GTK_GRID(grid), 0, 3);
	option_new_to_grid(options, &cfg.show_numbers_in_pl, _("Show numbers in playlist"), GTK_GRID(grid), 1, 3);
	option_new_to_grid(options, &cfg.sort_jump_to_file, _("Sort \"Jump to file\" alphabetically"), GTK_GRID(grid), 0, 4);
	option_new_to_grid(options, &cfg.eq_doublesize_linked, _("Equalizer doublesize linked"), GTK_GRID(grid), 1, 4);
	opt = option_new_to_grid(options, &cfg.use_realtime, _("Use realtime priority when available"), GTK_GRID(grid), 0, 5);
	gtk_widget_set_tooltip_text(opt, _("Run XMMS with higher priority (not recommended)"));
	g_signal_connect(opt, "toggled", G_CALLBACK(rt_toggled), options);
	option_new_to_grid(options, &cfg.smooth_title_scroll, _("Smooth title scroll"), GTK_GRID(grid), 1, 5);

	pbs_box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 5);
	pbs = option_new(options, &cfg.pause_between_songs);
	gtk_check_button_set_label(GTK_CHECK_BUTTON(pbs),
				   _("Pause between songs for"));
	gtk_box_append(GTK_BOX(pbs_box), pbs);
	options->pause_entry = gtk_entry_new();
	gtk_entry_set_max_length(GTK_ENTRY(options->pause_entry), 3);
	gtk_widget_set_size_request(options->pause_entry, 30, -1);
	gtk_box_append(GTK_BOX(pbs_box), options->pause_entry);
	pbs_label = gtk_label_new(_("seconds"));
	gtk_box_append(GTK_BOX(pbs_box), pbs_label);
	gtk_grid_attach(GTK_GRID(grid), pbs_box, 0, 6, 1, 1);

	sw_box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 5);
	sw = option_new(options, &cfg.snap_windows);
	gtk_check_button_set_label(GTK_CHECK_BUTTON(sw), _("Snap windows at"));
	gtk_widget_set_tooltip_text(sw,
				    _("When moving windows around, snap them "
				      "together, and towards screen edges at "
				      "this distance"));
	gtk_box_append(GTK_BOX(sw_box), sw);
	options->snap_entry = gtk_entry_new();
	gtk_entry_set_max_length(GTK_ENTRY(options->snap_entry), 3);
	gtk_widget_set_size_request(options->snap_entry, 30, -1);
	gtk_box_append(GTK_BOX(sw_box), options->snap_entry);
	sd_label = gtk_label_new(_("pixels"));
	gtk_box_append(GTK_BOX(sw_box), sd_label);
	gtk_grid_attach(GTK_GRID(grid), sw_box, 1, 6, 1, 1);

	option_new_to_grid(options, &cfg.show_wm_decorations, _("Show window manager decorations"), GTK_GRID(grid), 0, 7);
	opt = option_new_to_grid(options, &cfg.use_backslash_as_dir_delimiter, _("Use \'\\\' as a directory delimiter"), GTK_GRID(grid), 1, 7);
	gtk_widget_set_tooltip_text(opt, _("Recommended if you want to load playlists that were created in MS Windows"));

	mouse_box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 5);
	mouse_label = gtk_label_new(_("Mouse Wheel adjusts Volume by (%)"));
	gtk_box_append(GTK_BOX(mouse_box), mouse_label);
	mouse_adj = gtk_adjustment_new(cfg.mouse_change, 1, 100, 1, 1, 1);
	options->mouse_spin = gtk_spin_button_new(GTK_ADJUSTMENT(mouse_adj), 1, 0);
	gtk_widget_set_size_request(options->mouse_spin, 45, -1);
	gtk_box_append(GTK_BOX(mouse_box), options->mouse_spin);
	gtk_grid_attach(GTK_GRID(grid), mouse_box, 0, 8, 1, 1);

	opt = option_new_to_grid(options, &cfg.use_pl_metadata, _("Use meta-data in playlists"), GTK_GRID(grid), 1, 8);
	gtk_widget_set_tooltip_text(opt, _("Store information such as song title and length to playlists"));

	return page;
}

static void font_list_response(GtkDialog *dialog, gint response, gpointer data)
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

static void font_browse_dialog(const gchar *title, GtkEntry *entry)
{
	GtkWidget *dialog, *scroller, *list;
	GList *fonts, *node;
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
	for (node = fonts; node; node = node->next)
	{
		GtkWidget *row = gtk_label_new((gchar *) node->data);

		gtk_label_set_xalign(GTK_LABEL(row), 0.0);
		gtk_list_box_append(GTK_LIST_BOX(list), row);
		if (g_ascii_strcasecmp((gchar *) node->data,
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
			 G_CALLBACK(font_list_response), entry);
	gtk_widget_show(dialog);
}

static void playlist_font_browse(GtkWidget *button, gpointer data)
{
	PrefsOptions *options = data;

	(void) button;
	font_browse_dialog(_("Select playlist font:"),
			   GTK_ENTRY(options->playlist_font_entry));
}

static void mainwin_font_browse(GtkWidget *button, gpointer data)
{
	PrefsOptions *options = data;

	(void) button;
	font_browse_dialog(_("Select main window font:"),
			   GTK_ENTRY(options->mainwin_font_entry));
}

static GtkWidget *build_fonts_page(PrefsOptions *options)
{
	GtkWidget *page, *options_frame, *options_vbox, *fontset;
	GtkWidget *playlist_frame, *font_vbox, *font_hbox, *browse;
	GtkWidget *mainwin_frame, *mainwin_vbox, *mainwin_hbox;
	GtkWidget *xfont;

	page = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
	options_frame = gtk_frame_new(_("Options"));
	xmms_box_pack_start(GTK_BOX(page), options_frame, FALSE, 0);
	options_vbox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
	margins(options_vbox, 5);
	gtk_frame_set_child(GTK_FRAME(options_frame), options_vbox);
	fontset = option_new_with_label(options, &cfg.use_fontsets,
		_("Use fontsets (Enable for multi-byte charset support)"));
	xmms_box_pack_start(GTK_BOX(options_vbox), fontset, TRUE, 0);

	playlist_frame = gtk_frame_new(_("Playlist"));
	xmms_box_pack_start(GTK_BOX(page), playlist_frame, FALSE, 0);
	font_vbox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 5);
	margins(font_vbox, 5);
	gtk_frame_set_child(GTK_FRAME(playlist_frame), font_vbox);
	font_hbox = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 5);
	xmms_box_pack_start(GTK_BOX(font_vbox), font_hbox, TRUE, 0);
	options->playlist_font_entry = gtk_entry_new();
	xmms_box_pack_start(GTK_BOX(font_hbox),
			    options->playlist_font_entry, TRUE, 0);
	browse = gtk_button_new_with_label(_("Browse"));
	g_signal_connect(browse, "clicked",
			 G_CALLBACK(playlist_font_browse), options);
	gtk_widget_set_size_request(browse, 85, 17);
	xmms_box_pack_start(GTK_BOX(font_hbox), browse, FALSE, 0);

	mainwin_frame = gtk_frame_new(_("Main Window"));
	xmms_box_pack_start(GTK_BOX(page), mainwin_frame, FALSE, 0);
	mainwin_vbox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 10);
	margins(mainwin_vbox, 5);
	gtk_frame_set_child(GTK_FRAME(mainwin_frame), mainwin_vbox);

	xfont = option_new_with_label(options, &cfg.mainwin_use_xfont,
				      _("Use X font"));
	xmms_box_pack_start(GTK_BOX(mainwin_vbox), xfont, TRUE, 0);

	mainwin_hbox = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 5);
	xmms_box_pack_start(GTK_BOX(mainwin_vbox), mainwin_hbox, TRUE, 0);
	options->mainwin_font_entry = gtk_entry_new();
	xmms_box_pack_start(GTK_BOX(mainwin_hbox),
			    options->mainwin_font_entry, TRUE, 0);
	browse = gtk_button_new_with_label(_("Browse"));
	g_signal_connect(browse, "clicked",
			 G_CALLBACK(mainwin_font_browse), options);
	gtk_widget_set_size_request(browse, 85, 17);
	xmms_box_pack_start(GTK_BOX(mainwin_hbox), browse, FALSE, 0);

	return page;
}

static GtkWidget *build_title_page(PrefsOptions *options)
{
	GtkWidget *page, *frame, *vbox, *hbox, *label;
	GtkWidget *desc, *moreinfo;

	page = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
	frame = gtk_frame_new(_("Title"));
	xmms_box_pack_start(GTK_BOX(page), frame, FALSE, 0);
	vbox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 10);
	margins(vbox, 5);
	gtk_frame_set_child(GTK_FRAME(frame), vbox);

	hbox = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 5);
	xmms_box_pack_start(GTK_BOX(vbox), hbox, FALSE, 0);
	label = gtk_label_new(_("Title format:"));
	gtk_box_append(GTK_BOX(hbox), label);
	options->title_entry = gtk_entry_new();
	xmms_box_pack_start(GTK_BOX(hbox), options->title_entry, TRUE, 0);

	desc = xmms_titlestring_descriptions("pagfFetndyc", 2);
	xmms_box_pack_start(GTK_BOX(vbox), desc, FALSE, 0);

	frame = gtk_frame_new(_("Advanced Title Options"));
	xmms_box_pack_start(GTK_BOX(page), frame, FALSE, 0);
	vbox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 10);
	margins(vbox, 5);
	gtk_frame_set_child(GTK_FRAME(frame), vbox);

	moreinfo = gtk_label_new(_(
	"%0.2n - Display a 0 padded 2 char long tracknumber\n"
	"\n"
	"For more details, please read the included README or "
	"http://www.xmms.org/docs/readme.php"));
	xmms_box_pack_start(GTK_BOX(vbox), moreinfo, FALSE, 0);
	gtk_label_set_justify(GTK_LABEL(moreinfo), GTK_JUSTIFY_LEFT);
	gtk_label_set_xalign(GTK_LABEL(moreinfo), 0.0);

	return page;
}

PrefsOptions *prefs_options_new(void)
{
	PrefsOptions *options = g_new0(PrefsOptions, 1);

	options->options_page = build_options_page(options);
	options->fonts_page = build_fonts_page(options);
	options->title_page = build_title_page(options);

	return options;
}

GtkWidget *prefs_options_options_page(PrefsOptions *options)
{
	return options->options_page;
}

GtkWidget *prefs_options_fonts_page(PrefsOptions *options)
{
	return options->fonts_page;
}

GtkWidget *prefs_options_title_page(PrefsOptions *options)
{
	return options->title_page;
}

void prefs_options_read(PrefsOptions *options)
{
	char temp[10];
	GList *node;

	options->is_opening = TRUE;
	gtk_editable_set_text(GTK_EDITABLE(options->playlist_font_entry),
			      cfg.playlist_font);
	gtk_editable_set_text(GTK_EDITABLE(options->mainwin_font_entry),
			      cfg.mainwin_font);
	gtk_editable_set_text(GTK_EDITABLE(options->title_entry),
			      cfg.gentitle_format);
	sprintf(temp, "%u", cfg.snap_distance);
	gtk_editable_set_text(GTK_EDITABLE(options->snap_entry), temp);
	for (node = options->option_list; node; node = node->next)
	{
		struct option_info *info = node->data;

		gtk_check_button_set_active(GTK_CHECK_BUTTON(info->button),
					    *(info->cfg));
	}
	sprintf(temp, "%d", cfg.pause_between_songs_time);
	gtk_editable_set_text(GTK_EDITABLE(options->pause_entry), temp);
	gtk_spin_button_set_value(GTK_SPIN_BUTTON(options->mouse_spin),
				  cfg.mouse_change);
	options->is_opening = FALSE;
}

void prefs_options_write(PrefsOptions *options)
{
	GList *node;

	g_free(cfg.playlist_font);
	g_free(cfg.mainwin_font);
	g_free(cfg.gentitle_format);
	for (node = options->option_list; node; node = node->next)
	{
		struct option_info *info = node->data;

		*(info->cfg) = gtk_check_button_get_active
			(GTK_CHECK_BUTTON(info->button));
	}
	cfg.snap_distance = CLAMP(atoi(gtk_editable_get_text
		(GTK_EDITABLE(options->snap_entry))), 0, 1000);
	cfg.playlist_font = g_strdup(gtk_editable_get_text
		(GTK_EDITABLE(options->playlist_font_entry)));
	cfg.mainwin_font = g_strdup(gtk_editable_get_text
		(GTK_EDITABLE(options->mainwin_font_entry)));
	cfg.gentitle_format = g_strdup(gtk_editable_get_text
		(GTK_EDITABLE(options->title_entry)));
	cfg.pause_between_songs_time = CLAMP(atoi(gtk_editable_get_text
		(GTK_EDITABLE(options->pause_entry))), 0, 1000);
	cfg.mouse_change = gtk_spin_button_get_value_as_int
		(GTK_SPIN_BUTTON(options->mouse_spin));
}
