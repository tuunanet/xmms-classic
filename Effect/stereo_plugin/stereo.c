#include "config.h"

#include "xmms/i18n.h"
#include <xmms/plugin.h>
#include <gtk/gtk.h>
#include "libxmms/util.h"
#include "libxmms/configfile.h"

static void init(void);
static void about(void);
static void configure(void);
static int mod_samples(gpointer *d, gint length, AFormat afmt, gint srate, gint nch);

EffectPlugin stereo_ep =
{
	NULL,
	NULL,
	NULL, /* Description */
	init,
	NULL,
	about,
	configure,
	mod_samples
};

static const char *about_text = N_("Extra Stereo Plugin\n\n"
				   "By Johan Levin 1999.");

static GtkWidget *conf_dialog = NULL;
static gfloat value;

/* gtk_widget_destroyed() is gone in GTK4: clear the static pointer
 * when the dialog dies so the entry point can open it again. */
static void stereo_dialog_destroyed(GtkWidget * widget, gpointer data)
{
	*(GtkWidget **) data = NULL;
}

EffectPlugin *get_eplugin_info(void)
{
	stereo_ep.description =
		g_strdup_printf(_("Extra Stereo Plugin %s"), VERSION);
	return &stereo_ep;
}

static void init(void)
{
	ConfigFile *cfg;
	cfg = xmms_cfg_open_default_file();
	if (!xmms_cfg_read_float(cfg, "extra_stereo", "intensity", &value))
		value = 2.5;
	xmms_cfg_free(cfg);
}

static void about(void)
{
	static GtkWidget *about_dialog = NULL;
	
	if (about_dialog != NULL)
		return;

	about_dialog = xmms_show_message(_("About Extra Stereo Plugin"),
					 _(about_text), _("OK"), FALSE,
					 NULL, NULL);
	g_signal_connect(about_dialog, "destroy",
			 G_CALLBACK(stereo_dialog_destroyed),
			 &about_dialog);
}

/* The OK/Cancel/Apply slots receive the intensity adjustment; GTK2
 * passed &adjustment->value (a gfloat back then), GTK4 reads it
 * through gtk_adjustment_get_value(). */
static void conf_ok_cb(GtkButton * button, gpointer data)
{
	ConfigFile *cfg;

	value = gtk_adjustment_get_value(GTK_ADJUSTMENT(data));

	cfg = xmms_cfg_open_default_file();
	xmms_cfg_write_float(cfg, "extra_stereo", "intensity", value);
	xmms_cfg_write_default_file(cfg);
	xmms_cfg_free(cfg);
	gtk_window_destroy(GTK_WINDOW(conf_dialog));
}

static void conf_cancel_cb(GtkButton * button, gpointer data)
{
	gtk_window_destroy(GTK_WINDOW(conf_dialog));
}

static void conf_apply_cb(GtkButton *button, gpointer data)
{
	value = gtk_adjustment_get_value(GTK_ADJUSTMENT(data));
}

static void configure(void)
{
	GtkWidget *hbox, *label, *scale, *button;
	GtkAdjustment *adjustment;

	if (conf_dialog != NULL)
		return;

	conf_dialog = gtk_dialog_new();
	g_signal_connect(conf_dialog, "destroy",
			 G_CALLBACK(stereo_dialog_destroyed), &conf_dialog);
	gtk_window_set_title(GTK_WINDOW(conf_dialog), _("Configure Extra Stereo"));

	label = gtk_label_new(_("Effect intensity:"));
	gtk_box_append(GTK_BOX(gtk_dialog_get_content_area(GTK_DIALOG(conf_dialog))),
		       label);

	/* gtk_hbox_new(FALSE, 10) + pack padding 10 becomes a box with
	 * the spacing inside and margins on the child. */
	hbox = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
	gtk_widget_set_margin_start(hbox, 10);
	gtk_widget_set_margin_end(hbox, 10);
	gtk_widget_set_margin_top(hbox, 10);
	gtk_widget_set_margin_bottom(hbox, 10);
	gtk_box_append(GTK_BOX(gtk_dialog_get_content_area(GTK_DIALOG(conf_dialog))),
		       hbox);

	adjustment = gtk_adjustment_new(value, 0.0, 15.0 + 1.0, 0.1, 1.0, 1.0);
	/* gtk_hscale_new(adj) becomes gtk_scale_new(); children are
	 * visible by default in GTK4, so gtk_widget_show() is gone. */
	scale = gtk_scale_new(GTK_ORIENTATION_HORIZONTAL, adjustment);
	gtk_box_append(GTK_BOX(hbox), scale);

	/* gtk_hbutton_box_new() + GTK_BUTTONBOX_END becomes the dialog's
	 * own action area through gtk_dialog_add_button(); the callbacks
	 * now receive the adjustment itself instead of &value. */
	button = gtk_dialog_add_button(GTK_DIALOG(conf_dialog), _("OK"),
				       GTK_RESPONSE_OK);
	g_signal_connect(button, "clicked", G_CALLBACK(conf_ok_cb), adjustment);
	/* GTK2 flagged the buttons GTK_CAN_DEFAULT and grabbed one;
	 * GTK4 has one default widget per window. */
	gtk_window_set_default_widget(GTK_WINDOW(conf_dialog), button);

	button = gtk_dialog_add_button(GTK_DIALOG(conf_dialog), _("Cancel"),
				       GTK_RESPONSE_CANCEL);
	g_signal_connect(button, "clicked", G_CALLBACK(conf_cancel_cb), NULL);

	button = gtk_dialog_add_button(GTK_DIALOG(conf_dialog), _("Apply"),
				       GTK_RESPONSE_APPLY);
	g_signal_connect(button, "clicked", G_CALLBACK(conf_apply_cb), adjustment);

	gtk_window_present(GTK_WINDOW(conf_dialog));
}

static int mod_samples(gpointer *d, gint length, AFormat afmt, gint srate, gint nch)
{
	gint i;
	gdouble avg, ldiff, rdiff, tmp, mul;
	gint16  *data = (gint16 *)*d;

	if (!(afmt == FMT_S16_NE ||
	      (afmt == FMT_S16_LE && G_BYTE_ORDER == G_LITTLE_ENDIAN) ||
	      (afmt == FMT_S16_BE && G_BYTE_ORDER == G_BIG_ENDIAN)) ||
	    nch != 2)
		return length;

	mul = value;
	
	for (i = 0; i < length / 2; i += 2)
	{
		avg = (data[i] + data[i + 1]) / 2;
		ldiff = data[i] - avg;
		rdiff = data[i + 1] - avg;

		tmp = avg + ldiff * mul;
		if (tmp < -32768)
			tmp = -32768;
		if (tmp > 32767)
			tmp = 32767;
		data[i] = tmp;

		tmp = avg + rdiff * mul;
		if (tmp < -32768)
			tmp = -32768;
		if (tmp > 32767)
			tmp = 32767;
		data[i + 1] = tmp;
	}
	return length;
}
