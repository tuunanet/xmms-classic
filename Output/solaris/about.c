/*
 * about.c
 *
 * Dialog box for when user clicks on 'about' button
 *
 */

#include "Sun.h"
#include "xmms/i18n.h"
#include "libxmms/util.h"

/* gtk_widget_destroyed() is gone in GTK4: clear the static pointer
 * when the dialog dies so About can open again. */
static void about_sun_destroyed(GtkWidget * widget, gpointer data)
{
	*(GtkWidget **) data = NULL;
}

void aboutSunAudio(void)
{
	static GtkWidget *about_dialog;

	if (about_dialog != NULL)
		return;

	about_dialog = xmms_show_message(
		_("About Solaris Audio Driver"),
		_("XMMS Solaris Audio Driver\n\n"
		  "Written by John Riddoch (jr@scms.rgu.ac.uk)\n"
		  "with help from many contributors."),
		_("OK"), FALSE, NULL, NULL);

	g_signal_connect(about_dialog, "destroy",
			 G_CALLBACK(about_sun_destroyed),
			 &about_dialog);
}
