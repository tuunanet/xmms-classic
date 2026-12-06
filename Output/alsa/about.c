/*  XMMS - ALSA output plugin
 *    Copyright (C) 2001-2003 Matthieu Sozeau <mattam@altern.org>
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

#include "alsa.h"
/* <xmms/util.h> declares util_dialog_keypress_cb() with WidgetEvent,
 * so the header that defines it has to come first - the way xmms.h
 * orders widget.h before util.h (widget.h's Atom field needs Xlib). */
#include <X11/Xlib.h>
#include <xmms/widget.h>
#include <xmms/util.h>

/* gtk_widget_destroyed() is gone in GTK4: clear the static pointer
 * when the dialog dies so About can open again. */
static void alsa_about_destroyed(GtkWidget * widget, gpointer data)
{
	*(GtkWidget **) data = NULL;
}

void alsa_about(void)
{
	static GtkWidget *dialog;

	if (dialog != NULL)
		return;
	
	dialog = xmms_show_message(
		_("About ALSA Driver"),
		_("XMMS ALSA Driver\n\n "
		  "This program is free software; you can redistribute it and/or modify\n"
		  "it under the terms of the GNU General Public License as published by\n"
		  "the Free Software Foundation; either version 2 of the License, or\n"
		  "(at your option) any later version.\n"
		  "\n"
		  "This program is distributed in the hope that it will be useful,\n"
		  "but WITHOUT ANY WARRANTY; without even the implied warranty of\n"
		  "MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the\n"
		  "GNU General Public License for more details.\n"
		  "\n"
		  "You should have received a copy of the GNU General Public License\n"
		  "along with this program; if not, write to the Free Software\n"
		  "Foundation, Inc., 59 Temple Place - Suite 330, Boston, MA 02111-1307,\n"
		  "USA.\n"
		  "Author: Matthieu Sozeau (mattam@altern.org)"), _("OK"), FALSE, NULL, NULL);
	g_signal_connect(dialog, "destroy",
			 G_CALLBACK(alsa_about_destroyed),
			 &dialog);
}
