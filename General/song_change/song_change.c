#include "config.h"

#include "xmms/i18n.h"
#include <gtk/gtk.h>
#include <sys/types.h>
#include <sys/wait.h>

#include <signal.h>
#include <unistd.h>
#include <stdio.h>

#include <string.h>

#include "xmms/plugin.h"
#include "libxmms/configfile.h"
#include "libxmms/xmmsctrl.h"
#include "libxmms/formatter.h"

static void init(void);
static void cleanup(void);
static void configure(void);
static int timeout_func(gpointer);

static int timeout_tag = 0;
static int previous_song = -1;
static char *cmd_line = NULL;
static char *cmd_line_after = NULL;
static char *cmd_line_end = NULL;
static gboolean possible_pl_end;

static GtkWidget *configure_win = NULL, *configure_vbox;
static GtkWidget *cmd_entry, *cmd_after_entry, *cmd_end_entry;

GeneralPlugin sc_gp =
{
	NULL,			/* handle */
	NULL,			/* filename */
	-1,			/* xmms_session */
	NULL,			/* Description */
	init,
	NULL,
	configure,
	cleanup,
};

GeneralPlugin *get_gplugin_info(void)
{
	sc_gp.description = g_strdup_printf(_("Song Change %s"), VERSION);
	return &sc_gp;
}

static void read_config(void)
{
	ConfigFile *cfgfile;

	g_free(cmd_line);
	g_free(cmd_line_after);
	g_free(cmd_line_end);
	cmd_line = NULL;
	cmd_line_after = NULL;
	cmd_line_end = NULL;

	if ((cfgfile = xmms_cfg_open_default_file()) != NULL)
	{
		xmms_cfg_read_string(cfgfile, "song_change", "cmd_line", &cmd_line);
		xmms_cfg_read_string(cfgfile, "song_change", "cmd_line_after", &cmd_line_after);
		xmms_cfg_read_string(cfgfile, "song_change", "cmd_line_end", &cmd_line_end);
		xmms_cfg_free(cfgfile);
	}
	if (!cmd_line)
		cmd_line = g_strdup("");
	if (!cmd_line_after)
		cmd_line_after = g_strdup("");
	if (!cmd_line_end)
		cmd_line_end = g_strdup("");
}

static void init(void)
{
	read_config();

	previous_song = -1;
	/* gtk_timeout_add() is g_timeout_add(). */
	timeout_tag = g_timeout_add(100, timeout_func, NULL);
}

static void cleanup(void)
{
	if (timeout_tag)
		g_source_remove(timeout_tag);
	timeout_tag = 0;

	g_free(cmd_line);
	g_free(cmd_line_after);
	g_free(cmd_line_end);
	cmd_line = NULL;
	cmd_line_after = NULL;
	cmd_line_end = NULL;
	signal(SIGCHLD, SIG_DFL);
}

/* gtk_widget_destroyed(): clear the static pointer when the window
 * dies. */
static void configure_destroyed(GtkWidget * widget, gpointer data)
{
	*(GtkWidget **) data = NULL;
}

static void save_and_close(GtkWidget *w, gpointer data)
{
	char *cmd, *cmd_after, *cmd_end;
	ConfigFile *cfgfile = xmms_cfg_open_default_file();

	cmd = (char *) gtk_editable_get_text(GTK_EDITABLE(cmd_entry));
	cmd_after = (char *) gtk_editable_get_text(GTK_EDITABLE(cmd_after_entry));
	cmd_end = (char *) gtk_editable_get_text(GTK_EDITABLE(cmd_end_entry));

	xmms_cfg_write_string(cfgfile, "song_change", "cmd_line", cmd);
	xmms_cfg_write_string(cfgfile, "song_change", "cmd_line_after", cmd_after);
	xmms_cfg_write_string(cfgfile, "song_change", "cmd_line_end", cmd_end);
	xmms_cfg_write_default_file(cfgfile);
	xmms_cfg_free(cfgfile);

	if (timeout_tag)
	{
		g_free(cmd_line);
		cmd_line = g_strdup(cmd);
		g_free(cmd_line_after);
		cmd_line_after = g_strdup(cmd_after);
		g_free(cmd_line_end);
		cmd_line_end = g_strdup(cmd_end);
	}
	gtk_window_destroy(GTK_WINDOW(configure_win));
}

static void warn_user(void)
{
	GtkWidget *warn_win, *warn_vbox, *warn_desc;
	GtkWidget *warn_bbox, *warn_yes, *warn_no;

	warn_win = gtk_window_new();
	gtk_window_set_title(GTK_WINDOW(warn_win), _("Warning"));
	gtk_window_set_transient_for(GTK_WINDOW(warn_win),
				     GTK_WINDOW(configure_win));
	gtk_window_set_modal(GTK_WINDOW(warn_win), TRUE);

	/* gtk_container_set_border_width() has no GTK4 equivalent: the
	 * margins live on the child. */

	warn_vbox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 10);
	gtk_widget_set_margin_start(warn_vbox, 10);
	gtk_widget_set_margin_end(warn_vbox, 10);
	gtk_widget_set_margin_top(warn_vbox, 10);
	gtk_widget_set_margin_bottom(warn_vbox, 10);
	gtk_window_set_child(GTK_WINDOW(warn_win), warn_vbox);

	warn_desc = gtk_label_new(_(
		"Filename and song title tags should be inside "
		"double quotes (\").  Not doing so might be a "
		"security risk.  Continue anyway?"));
	gtk_label_set_justify(GTK_LABEL(warn_desc), GTK_JUSTIFY_LEFT);
	/* gtk_misc_set_alignment() has no GTK4 equivalent on non-label
	 * widgets; GtkLabel uses xalign/yalign. */
	gtk_label_set_xalign(GTK_LABEL(warn_desc), 0.0);
	gtk_box_append(GTK_BOX(warn_vbox), warn_desc);
	gtk_label_set_wrap(GTK_LABEL(warn_desc), TRUE);

	/* gtk_hbutton_box_new() + GTK_BUTTONBOX_END becomes a
	 * homogeneous box aligned to the end of the window. */
	warn_bbox = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 5);
	gtk_box_set_homogeneous(GTK_BOX(warn_bbox), TRUE);
	gtk_widget_set_halign(warn_bbox, GTK_ALIGN_END);
	gtk_box_append(GTK_BOX(warn_vbox), warn_bbox);

	warn_yes = gtk_button_new_with_label(_("Yes"));
	g_signal_connect(warn_yes, "clicked",
			 G_CALLBACK(save_and_close), NULL);
	g_signal_connect_swapped(warn_yes, "clicked",
				 G_CALLBACK(gtk_window_destroy), warn_win);
	gtk_box_append(GTK_BOX(warn_bbox), warn_yes);
	/* GTK2 flagged the button GTK_CAN_DEFAULT and grabbed it;
	 * GTK4 has one default widget per window. */
	gtk_window_set_default_widget(GTK_WINDOW(warn_win), warn_yes);

	warn_no = gtk_button_new_with_label(_("No"));
	g_signal_connect_swapped(warn_no, "clicked",
				 G_CALLBACK(gtk_window_destroy), warn_win);
	gtk_box_append(GTK_BOX(warn_bbox), warn_no);

	gtk_window_present(GTK_WINDOW(warn_win));
}

static int check_command(char *command)
{
	const char *dangerous = "fns";
	char *c;
	int qu = 0;

	for (c = command; *c != '\0'; c++)
	{
		if (*c == '"' && (c == command || *(c - 1) != '\\'))
			qu = !qu;
		else if (*c == '%' && !qu && strchr(dangerous, *(c + 1)))
			return -1;
	}
	return 0;
}

static void configure_ok_cb(GtkWidget *w, gpointer data)
{
	char *cmd, *cmd_after, *cmd_end;

	cmd = (char *) gtk_editable_get_text(GTK_EDITABLE(cmd_entry));
	cmd_after = (char *) gtk_editable_get_text(GTK_EDITABLE(cmd_after_entry));
	cmd_end = (char *) gtk_editable_get_text(GTK_EDITABLE(cmd_end_entry));

	if (check_command(cmd) < 0 || check_command(cmd_after) < 0
	                           || check_command(cmd_end) < 0)
		warn_user();
	else
		save_and_close(NULL, NULL);
}


static void configure(void)
{
	GtkWidget *sep1, *sep2, *sep3;
	GtkWidget *cmd_hbox, *cmd_label;
	GtkWidget *cmd_after_hbox, *cmd_after_label;
	GtkWidget *cmd_end_hbox, *cmd_end_label;
	GtkWidget *cmd_desc, *cmd_after_desc, *cmd_end_desc, *f_desc;
	GtkWidget *configure_bbox, *configure_ok, *configure_cancel;
	GtkWidget *song_frame, *song_vbox;
	char *temp;
	
	if (configure_win)
		return;

	read_config();

	configure_win = gtk_window_new();
	/* gtk_widget_destroyed(): clear the static pointer when the
	 * window dies. */
	g_signal_connect(configure_win, "destroy",
			 G_CALLBACK(configure_destroyed), &configure_win);
	gtk_window_set_title(GTK_WINDOW(configure_win),
			     _("Song Change Configuration"));
	
	/* gtk_container_set_border_width() has no GTK4 equivalent: the
	 * margins live on the child. */

	configure_vbox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 10);
	gtk_widget_set_margin_start(configure_vbox, 10);
	gtk_widget_set_margin_end(configure_vbox, 10);
	gtk_widget_set_margin_top(configure_vbox, 10);
	gtk_widget_set_margin_bottom(configure_vbox, 10);
	gtk_window_set_child(GTK_WINDOW(configure_win), configure_vbox);

	song_frame = gtk_frame_new(_("Commands"));
	gtk_box_append(GTK_BOX(configure_vbox), song_frame);
	song_vbox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 10);
	gtk_widget_set_margin_start(song_vbox, 5);
	gtk_widget_set_margin_end(song_vbox, 5);
	gtk_widget_set_margin_top(song_vbox, 5);
	gtk_widget_set_margin_bottom(song_vbox, 5);
	gtk_frame_set_child(GTK_FRAME(song_frame), song_vbox);
	
	cmd_desc = gtk_label_new(_(
		   "Shell-command to run when xmms starts a new song."));
	gtk_label_set_justify(GTK_LABEL(cmd_desc), GTK_JUSTIFY_LEFT);
	/* gtk_misc_set_alignment() has no GTK4 equivalent on non-label
	 * widgets; GtkLabel uses xalign/yalign. */
	gtk_label_set_xalign(GTK_LABEL(cmd_desc), 0.0);
	gtk_box_append(GTK_BOX(song_vbox), cmd_desc);
	gtk_label_set_wrap(GTK_LABEL(cmd_desc), TRUE);

	cmd_hbox = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 5);
	gtk_box_append(GTK_BOX(song_vbox), cmd_hbox);

	cmd_label = gtk_label_new(_("Command:"));
	gtk_box_append(GTK_BOX(cmd_hbox), cmd_label);

	cmd_entry = gtk_entry_new();
	if (cmd_line)
		gtk_editable_set_text(GTK_EDITABLE(cmd_entry), cmd_line);
	gtk_widget_set_size_request(cmd_entry, 200, -1);
	gtk_box_append(GTK_BOX(cmd_hbox), cmd_entry);
	gtk_widget_set_hexpand(cmd_entry, TRUE);

	/* gtk_hseparator_new() is gtk_separator_new(). */
	sep1 = gtk_separator_new(GTK_ORIENTATION_HORIZONTAL);
	gtk_box_append(GTK_BOX(song_vbox), sep1);
	gtk_widget_set_vexpand(sep1, TRUE);


	cmd_after_desc = gtk_label_new(_(
		   "Shell-command to run toward the end of a song."));
	gtk_label_set_justify(GTK_LABEL(cmd_after_desc), GTK_JUSTIFY_LEFT);
	gtk_label_set_xalign(GTK_LABEL(cmd_after_desc), 0.0);
	gtk_box_append(GTK_BOX(song_vbox), cmd_after_desc);
	gtk_label_set_wrap(GTK_LABEL(cmd_after_desc), TRUE);

	cmd_after_hbox = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 5);
	gtk_box_append(GTK_BOX(song_vbox), cmd_after_hbox);

	cmd_after_label = gtk_label_new(_("Command:"));
	gtk_box_append(GTK_BOX(cmd_after_hbox), cmd_after_label);

	cmd_after_entry = gtk_entry_new();
	if (cmd_line_after)
		gtk_editable_set_text(GTK_EDITABLE(cmd_after_entry), cmd_line_after);
	gtk_widget_set_size_request(cmd_after_entry, 200, -1);
	gtk_box_append(GTK_BOX(cmd_after_hbox), cmd_after_entry);
	gtk_widget_set_hexpand(cmd_after_entry, TRUE);
	sep2 = gtk_separator_new(GTK_ORIENTATION_HORIZONTAL);
	gtk_box_append(GTK_BOX(song_vbox), sep2);
	gtk_widget_set_vexpand(sep2, TRUE);


	cmd_end_desc = gtk_label_new(_(
		"Shell-command to run when xmms reaches the end "
		"of the playlist."));
	gtk_label_set_justify(GTK_LABEL(cmd_end_desc), GTK_JUSTIFY_LEFT);
	gtk_label_set_xalign(GTK_LABEL(cmd_end_desc), 0.0);
	gtk_box_append(GTK_BOX(song_vbox), cmd_end_desc);
	gtk_label_set_wrap(GTK_LABEL(cmd_end_desc), TRUE);

	cmd_end_hbox = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 5);
	gtk_box_append(GTK_BOX(song_vbox), cmd_end_hbox);

	cmd_end_label = gtk_label_new(_("Command:"));
	gtk_box_append(GTK_BOX(cmd_end_hbox), cmd_end_label);

	cmd_end_entry = gtk_entry_new();
	if (cmd_line_end)
		gtk_editable_set_text(GTK_EDITABLE(cmd_end_entry), cmd_line_end);
	gtk_widget_set_size_request(cmd_end_entry, 200, -1);
	gtk_box_append(GTK_BOX(cmd_end_hbox), cmd_end_entry);
	gtk_widget_set_hexpand(cmd_end_entry, TRUE);
	sep3 = gtk_separator_new(GTK_ORIENTATION_HORIZONTAL);
	gtk_box_append(GTK_BOX(song_vbox), sep3);
	gtk_widget_set_vexpand(sep3, TRUE);


	temp = g_strdup_printf(
		_("You can use the following format strings which "
		  "will be substituted before calling the command "
		  "(not all are useful for the end-of-playlist command).\n\n"
		  "%%F: Frequency (in hertz)\n"
		  "%%c: Number of channels\n"
		  "%%f: filename (full path)\n"
		  "%%l: length (in milliseconds)\n"
		  "%%n or %%s: Song name\n"
		  "%%r: Rate (in bits per second)\n"
		  "%%t: Playlist position (%%02d)\n"
		  "%%p: Currently playing (1 or 0)"));
	f_desc = gtk_label_new(temp);
	g_free(temp);

	gtk_label_set_justify(GTK_LABEL(f_desc), GTK_JUSTIFY_LEFT);
	gtk_label_set_xalign(GTK_LABEL(f_desc), 0.0);
	gtk_box_append(GTK_BOX(song_vbox), f_desc);
	gtk_label_set_wrap(GTK_LABEL(f_desc), TRUE);




	/* gtk_hbutton_box_new() + GTK_BUTTONBOX_END becomes a
	 * homogeneous box aligned to the end of the window. */
	configure_bbox = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 5);
	gtk_box_set_homogeneous(GTK_BOX(configure_bbox), TRUE);
	gtk_widget_set_halign(configure_bbox, GTK_ALIGN_END);
	gtk_box_append(GTK_BOX(configure_vbox), configure_bbox);

	configure_ok = gtk_button_new_with_label(_("OK"));
	g_signal_connect(configure_ok, "clicked", G_CALLBACK(configure_ok_cb), NULL);
	gtk_box_append(GTK_BOX(configure_bbox), configure_ok);
	/* GTK2 flagged each button GTK_CAN_DEFAULT and grabbed OK;
	 * GTK4 has one default widget per window. */
	gtk_window_set_default_widget(GTK_WINDOW(configure_win), configure_ok);

	configure_cancel = gtk_button_new_with_label(_("Cancel"));
	g_signal_connect_swapped(configure_cancel, "clicked",
				 G_CALLBACK(gtk_window_destroy), configure_win);
	gtk_box_append(GTK_BOX(configure_bbox), configure_cancel);

	gtk_window_present(GTK_WINDOW(configure_win));
}

static void bury_child(int signal)
{
	waitpid(-1, NULL, WNOHANG);
}

static void execute_command(char *cmd)
{
	char *argv[4] = {"/bin/sh", "-c", NULL, NULL};
	int i;
	argv[2] = cmd;
	signal(SIGCHLD, bury_child);
	if (fork() == 0)
	{
		/* We don't want this process to hog the audio device etc */
		for (i = 3; i < 255; i++)
			close(i);
		execv("/bin/sh", argv);
	}
}

/*
 * escape_shell_chars()
 *
 * Escapes characters that are special to the shell inside double quotes.
 */

static char* escape_shell_chars(const char *string)
{
	const char *special = "$`\"\\"; /* Characters to escape */
	const char *in = string;
	char *out;
	char *escaped;
	int num = 0;

	while (*in != '\0')
		if (strchr(special, *in++))
			num++;

	escaped = g_malloc(strlen(string) + num + 1);

	in = string;
	out = escaped;

	while (*in != '\0')
	{
		if (strchr(special, *in))
			*out++ = '\\';
		*out++ = *in++;
	}
	*out = '\0';

	return escaped;
}



/* Format codes:
 *
 *   F - frequency (in hertz)
 *   c - number of channels
 *   f - filename (full path)
 *   l - length (in milliseconds)
 *   n - name
 *   r - rate (in bits per second)
 *   s - name (since everyone's used to it)
 *   t - playlist position (%02d)
 *   p - currently playing (1 or 0)
 */
/* do_command(): do @cmd after replacing the format codes
   @cmd: command to run
   @current_file: file name of current song
   @pos: playlist_pos */
void do_command(char *cmd, const char *current_file, int pos)
{
	int length, rate, freq, nch;
	char *str, *shstring = NULL, *temp, numbuf[16];
	gboolean playing;
	Formatter *formatter;

	if (cmd && strlen(cmd) > 0)
	{
		formatter = xmms_formatter_new();
		str = xmms_remote_get_playlist_title(sc_gp.xmms_session, pos);
		if (str)
		{
			temp = escape_shell_chars(str);
			xmms_formatter_associate(formatter, 's', temp);
			xmms_formatter_associate(formatter, 'n', temp);
			g_free(str);
			g_free(temp);
		}
		else
		{
			xmms_formatter_associate(formatter, 's', "");
			xmms_formatter_associate(formatter, 'n', "");
		}

		if (current_file)
		{
			temp = escape_shell_chars(current_file);
			xmms_formatter_associate(formatter, 'f', temp);
			g_free(temp);
		}
		else
			xmms_formatter_associate(formatter, 'f', "");
		sprintf(numbuf, "%02d", pos + 1);
		xmms_formatter_associate(formatter, 't', numbuf);
		length = xmms_remote_get_playlist_time(sc_gp.xmms_session, pos);
		if (length != -1)
		{
			sprintf(numbuf, "%d", length);
			xmms_formatter_associate(formatter, 'l', numbuf);
		}
		else
			xmms_formatter_associate(formatter, 'l', "0");
		xmms_remote_get_info(sc_gp.xmms_session, &rate, &freq, &nch);
		sprintf(numbuf, "%d", rate);
		xmms_formatter_associate(formatter, 'r', numbuf);
		sprintf(numbuf, "%d", freq);
		xmms_formatter_associate(formatter, 'F', numbuf);
		sprintf(numbuf, "%d", nch);
		xmms_formatter_associate(formatter, 'c', numbuf);
		playing = xmms_remote_is_playing(sc_gp.xmms_session);
		sprintf(numbuf, "%d", playing);
		xmms_formatter_associate(formatter, 'p', numbuf);
		shstring = xmms_formatter_format(formatter, cmd);
		xmms_formatter_destroy(formatter);

		if (shstring)
		{
			execute_command(shstring);
			/* FIXME: This can possibly be freed too early */
			g_free(shstring);
		}
	}
}


static int timeout_func(gpointer data)
{
	int pos;
	gboolean playing;
	static char *previous_file = NULL;
	static gboolean cmd_after_already_run = FALSE;
	char *current_file;

	/* GDK_THREADS_ENTER/LEAVE are gone: GTK4 has no GTK lock. This
	 * runs in the main loop (g_timeout_add), so it already holds
	 * the GTK thread. */

	playing = xmms_remote_is_playing(sc_gp.xmms_session);
	pos = xmms_remote_get_playlist_pos(sc_gp.xmms_session);
	current_file = xmms_remote_get_playlist_file(sc_gp.xmms_session, pos);
	
	if ((pos != previous_song ||
	     (!previous_file && current_file) ||
	     (previous_file && !current_file) ||
	     (previous_file && current_file &&
	      strcmp(previous_file, current_file))) &&
	    xmms_remote_get_output_time(sc_gp.xmms_session) > 0)
	{
		do_command(cmd_line, current_file, pos);
		g_free(previous_file);
		previous_file = g_strdup(current_file);
		previous_song = pos;
		cmd_after_already_run = FALSE;
	}
	if (!cmd_after_already_run &&
	    ((xmms_remote_get_playlist_time(sc_gp.xmms_session,pos) -
	      xmms_remote_get_output_time(sc_gp.xmms_session)) < 100))
	{
		do_command(cmd_line_after, current_file, pos);
		cmd_after_already_run = TRUE;
	}

	if (playing)
	{
		int playlist_length = xmms_remote_get_playlist_length(sc_gp.xmms_session);
		if (pos + 1 == playlist_length)
			possible_pl_end = TRUE;
		else
			possible_pl_end = FALSE;
	}
	else if (possible_pl_end)
	{
		if (pos == 0)
			do_command(cmd_line_end, current_file, pos);
		possible_pl_end = FALSE;
		g_free(previous_file);
		previous_file = NULL;
	}

	g_free(current_file);
	current_file = NULL;

	return TRUE;
}
