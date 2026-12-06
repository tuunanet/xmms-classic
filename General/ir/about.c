 /*  IRman plugin for xmms by Charles Sielski (stray@teklabs.net) ..
 *  XMMS is Copyright (C) 1998-2000  Peter Alm, Mikael Alm, Olle Hallnas, Thomas Nilsson and 4Front Technologies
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
 */
#include "xmms/i18n.h"
#include "ir.h"

static GtkWidget *ir_about_win;

/* gtk_widget_destroyed(): clear the static pointer when the window
 * dies. */
static void ir_about_destroyed(GtkWidget * widget, gpointer data)
{
	*(GtkWidget **) data = NULL;
}

void ir_about(void)
{
	GtkWidget *vbox, *frame, *label, *box, *button, *textbox;

	if (ir_about_win)
		return;
	ir_about_win = gtk_window_new();
	g_signal_connect(ir_about_win, "destroy",
			 G_CALLBACK(ir_about_destroyed), &ir_about_win);
	gtk_window_set_title(GTK_WINDOW(ir_about_win), _("About"));
	/* gtk_window_set_policy(FALSE, FALSE, FALSE) becomes
	 * gtk_window_set_resizable(FALSE). */
	gtk_window_set_resizable(GTK_WINDOW(ir_about_win), FALSE);
	/* GTK_WIN_POS_MOUSE has no GTK4 equivalent: GTK4 removed window
	 * positioning, so the window manager places this dialog. */
	/* gtk_container_border_width() has no GTK4 equivalent: the
	 * margins live on the child. */

	vbox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 10);
	gtk_widget_set_margin_start(vbox, 10);
	gtk_widget_set_margin_end(vbox, 10);
	gtk_widget_set_margin_top(vbox, 10);
	gtk_widget_set_margin_bottom(vbox, 10);
	gtk_window_set_child(GTK_WINDOW(ir_about_win), vbox);

	frame = gtk_frame_new(_("XMMS IRman Plugin:"));
	gtk_box_append(GTK_BOX(vbox), frame);
	textbox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 10);
	gtk_widget_set_margin_start(textbox, 10);
	gtk_widget_set_margin_end(textbox, 10);
	gtk_widget_set_margin_top(textbox, 10);
	gtk_widget_set_margin_bottom(textbox, 10);
	gtk_frame_set_child(GTK_FRAME(frame), textbox);

	label = gtk_label_new(_("Created by Charles Sielski <stray@teklabs.net>\n"
				"Control XMMS with your TV / VCR / Stereo remote \n"
				"IRman page - http://www.evation.com/irman/"));

	/* gtk_box_pack_start_defaults() becomes an append plus expand. */
	gtk_box_append(GTK_BOX(textbox), label);
	gtk_widget_set_vexpand(label, TRUE);
	gtk_widget_set_hexpand(label, TRUE);

	/* gtk_hbutton_box_new() + spacing becomes a homogeneous box
	 * aligned to the end of the window. */
	box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 5);
	gtk_box_set_homogeneous(GTK_BOX(box), TRUE);
	gtk_widget_set_halign(box, GTK_ALIGN_END);
	gtk_box_append(GTK_BOX(vbox), box);

	button = gtk_button_new_with_label(_("OK"));
	g_signal_connect_swapped(button, "clicked",
				 G_CALLBACK(gtk_window_destroy), ir_about_win);
	gtk_box_append(GTK_BOX(box), button);
	/* GTK2 flagged the button GTK_CAN_DEFAULT and grabbed it;
	 * GTK4 has one default widget per window. */
	gtk_window_set_default_widget(GTK_WINDOW(ir_about_win), button);

	gtk_window_present(GTK_WINDOW(ir_about_win));
}
