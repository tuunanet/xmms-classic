/* GTK - The GIMP Toolkit
 * Copyright (C) 1995-1997 Peter Mattis, Spencer Kimball and Josh MacDonald
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Library General Public
 * License as published by the Free Software Foundation; either
 * version 2 of the License, or (at your option) any later version.
 *
 * This library is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
 * Library General Public License for more details.
 *
 * You should have received a copy of the GNU Library General Public
 * License along with this library; if not, write to the
 * Free Software Foundation, Inc., 59 Temple Place - Suite 330,
 * Boston, MA 02111-1307, USA.
 */

/*
 * Modified by the GTK+ Team and others 1997-1999.  See the AUTHORS
 * file for a list of people on the GTK+ Team.  See the ChangeLog
 * files for a list of changes.  These files are distributed with
 * GTK+ at ftp://ftp.gtk.org/pub/gtk/.
 */

/*
 * Small modification of the entry widget where keyboard navigation
 * works even when the entry is not editable.
 * Copyright 2003 Haavard Kvaalen <havardk@xmms.org>
 */

#include <ctype.h>
#include <string.h>
#include <gtk/gtk.h>
#include "xentry.h"

static gboolean gtk_entry_key_press       (GtkEventControllerKey *controller,
					   guint keyval,
					   guint keycode,
					   GdkModifierType state,
					   gpointer data);
static void gtk_entry_move_cursor         (GtkEditable *editable, int x);
static void xmms_entry_copy_clipboard     (GtkEditable *editable, guint32 time_);

static void gtk_move_forward_character    (GtkEntry *entry);
static void gtk_move_backward_character   (GtkEntry *entry);
static void gtk_move_forward_word         (GtkEntry *entry);
static void gtk_move_backward_word        (GtkEntry *entry);
static void gtk_move_beginning_of_line    (GtkEntry *entry);
static void gtk_move_end_of_line          (GtkEntry *entry);


static const XmmsGtkTextFunction control_keys[26] = {
	(XmmsGtkTextFunction)gtk_move_beginning_of_line,    /* a */
	(XmmsGtkTextFunction)gtk_move_backward_character,   /* b */
	(XmmsGtkTextFunction)xmms_entry_copy_clipboard,     /* c */
	NULL,                                           /* d */
	(XmmsGtkTextFunction)gtk_move_end_of_line,          /* e */
	(XmmsGtkTextFunction)gtk_move_forward_character,    /* f */
};

static const XmmsGtkTextFunction alt_keys[26] = {
	NULL,                                           /* a */
	(XmmsGtkTextFunction)gtk_move_backward_word,        /* b */
	NULL,                                           /* c */
	NULL,                                           /* d */
	NULL,                                           /* e */
	(XmmsGtkTextFunction)gtk_move_forward_word,         /* f */
};


G_DEFINE_TYPE(XmmsEntry, xmms_entry, GTK_TYPE_ENTRY)

static void xmms_entry_class_init(XmmsEntryClass *class)
{
}

static void xmms_entry_init(XmmsEntry *self)
{
	GtkEventController *controller;

	/* The key handler runs in the capture phase so that it sees the
	 * key before the entry's own handling: when the entry is not
	 * editable, GTK4's default handlers do nothing and the returned
	 * TRUE keeps the key from reaching anything else either. */
	controller = gtk_event_controller_key_new();
	gtk_event_controller_set_propagation_phase(controller,
						   GTK_PHASE_CAPTURE);
	g_signal_connect(controller, "key-pressed",
			 G_CALLBACK(gtk_entry_key_press), self);
	gtk_widget_add_controller(GTK_WIDGET(self), controller);
}

GtkWidget* xmms_entry_new(void)
{
	return (GtkWidget *) g_object_new(XMMS_TYPE_ENTRY, NULL);
}

/* GTK4 dropped gtk_editable_copy_clipboard(); copy the selection to the
 * display clipboard by hand.  Only reached for non-editable entries
 * (the editable case is handed back to GTK above). */
static void xmms_entry_copy_clipboard(GtkEditable *editable, guint32 time_)
{
	gint sel_start_pos, sel_end_pos;
	gchar *text;

	if (!gtk_editable_get_selection_bounds(editable, &sel_start_pos,
					       &sel_end_pos) ||
	    sel_start_pos == sel_end_pos)
		return;

	text = gtk_editable_get_chars(editable, sel_start_pos, sel_end_pos);
	gdk_clipboard_set_text(gdk_display_get_clipboard(
				       gtk_widget_get_display(GTK_WIDGET(editable))),
			       text);
	g_free(text);
}

static gboolean gtk_entry_key_press(GtkEventControllerKey *controller, guint keyval, guint keycode, GdkModifierType state, gpointer data)
{
	GtkWidget *widget = GTK_WIDGET(data);
	GtkEntry *entry;
	GtkEditable *editable;

	gboolean return_val;
	gint initial_pos, sel_start_pos, sel_end_pos;
	int extend_selection;
	gboolean extend_start = FALSE;

	g_return_val_if_fail(widget != NULL, FALSE);
	g_return_val_if_fail(XMMS_IS_ENTRY(widget), FALSE);

	entry = GTK_ENTRY(widget);
	editable = GTK_EDITABLE(widget);
	return_val = FALSE;

	if (gtk_editable_get_editable(editable))
		/* Let the regular entry handler do it */
		return GDK_EVENT_PROPAGATE;

	initial_pos = gtk_editable_get_position(editable);

	extend_selection = state & GDK_SHIFT_MASK;

	/* Fills sel_start_pos/sel_end_pos; like the GTK2 code, the result
	 * itself is not otherwise used. */
	gtk_editable_get_selection_bounds(editable, &sel_start_pos, &sel_end_pos);

	if (extend_selection)
	{
		if (sel_start_pos == sel_end_pos)
		{
			sel_start_pos = initial_pos;
			sel_end_pos = initial_pos;
		}

		extend_start = (initial_pos == sel_start_pos);
	}

	switch (keyval)
	{
		case GDK_KEY_Insert:
			return_val = TRUE;
			if (state & GDK_CONTROL_MASK)
				xmms_entry_copy_clipboard(editable, 0);
			break;
		case GDK_KEY_Home:
			return_val = TRUE;
			gtk_move_beginning_of_line(entry);
			break;
		case GDK_KEY_End:
			return_val = TRUE;
			gtk_move_end_of_line(entry);
			break;
		case GDK_KEY_Left:
			return_val = TRUE;
			if (!extend_selection && sel_start_pos != sel_end_pos)
			{
				gtk_editable_set_position(editable,
							  MIN(sel_start_pos,
							      sel_end_pos));
				/* Force redraw below */
				initial_pos = -1;
			}
			else
				gtk_move_backward_character(entry);
			break;
		case GDK_KEY_Right:
			return_val = TRUE;
			if (!extend_selection && sel_start_pos != sel_end_pos)
			{
				gtk_editable_set_position(editable,
							  MAX(sel_start_pos,
							      sel_end_pos));
				/* Force redraw below */
				initial_pos = -1;
			}
			else
				gtk_move_forward_character(entry);
			break;
		case GDK_KEY_Return:
			return_val = TRUE;
			gtk_widget_activate(widget);
			break;
		default:
			if ((keyval >= 0x20) && (keyval <= 0xFF))
			{
				int key = keyval;

				if (key >= 'A' && key <= 'Z')
					key -= 'A' - 'a';

				if (key >= 'a' && key <= 'z')
					key -= 'a';
				else
					break;

				if (state & GDK_CONTROL_MASK)
				{
					if (control_keys[key])
					{
						(*control_keys[key])(editable,
								     0);
						return_val = TRUE;
					}
					break;
				}
				else if (state & GDK_ALT_MASK)
				{
					if (alt_keys[key])
					{
						(*alt_keys[key])(editable,
								 0);
						return_val = TRUE;
					}
					break;
				}
			}
	}

	if (return_val && (gtk_editable_get_position(editable) != initial_pos))
	{
		if (extend_selection)
		{
			int cpos = gtk_editable_get_position(editable);
			if (cpos < sel_start_pos)
				sel_start_pos = cpos;
			else if (cpos > sel_end_pos)
				sel_end_pos = cpos;
			else
			{
				if (extend_start)
					sel_start_pos = cpos;
				else
					sel_end_pos = cpos;
			}
		}
		else
		{
			sel_start_pos = 0;
			sel_end_pos = 0;
		}

		gtk_editable_select_region(editable, sel_start_pos, sel_end_pos);
	}

	return return_val ? GDK_EVENT_STOP : GDK_EVENT_PROPAGATE;
}

static void gtk_entry_move_cursor (GtkEditable *editable, int x)
{
	int set, pos = gtk_editable_get_position(editable);
	if (pos + x < 0)
		set = 0;
	else
		set = pos + x;
	gtk_editable_set_position(editable, set);
}

static void gtk_move_forward_character(GtkEntry *entry)
{
	gtk_entry_move_cursor(GTK_EDITABLE(entry), 1);
}

static void gtk_move_backward_character (GtkEntry *entry)
{
	gtk_entry_move_cursor(GTK_EDITABLE(entry), -1);
}

static gboolean xmms_entry_is_word_character(const gchar *text, gint position)
{
	return g_unichar_isalnum(g_utf8_get_char(g_utf8_offset_to_pointer(text, position)));
}

gint xmms_entry_word_position(const gchar *text, gint position, gboolean forward)
{
	gint length = g_utf8_strlen(text, -1);

	position = CLAMP(position, 0, length);

	if (forward)
	{
		while (position < length && !xmms_entry_is_word_character(text, position))
			position++;
	}
	else
	{
		while (position >= 0 && !xmms_entry_is_word_character(text, position))
			position--;
		while (position >= 0 && xmms_entry_is_word_character(text, position))
			position--;
		position++;
	}

	return position;
}

static void gtk_move_forward_word (GtkEntry *entry)
{
	GtkEditable *editable = GTK_EDITABLE(entry);

	/* Prevent any leak of information */
	if (!gtk_entry_get_visibility(entry))
	{
		gtk_editable_set_position(editable, -1);
		return;
	}

	gtk_editable_set_position(editable,
				  xmms_entry_word_position(gtk_editable_get_text(editable),
							   gtk_editable_get_position(editable), TRUE));
}

static void gtk_move_backward_word(GtkEntry *entry)
{
	GtkEditable *editable = GTK_EDITABLE(entry);

	/* Prevent any leak of information */
	if (!gtk_entry_get_visibility(entry))
	{
		gtk_editable_set_position(editable, 0);
		return;
	}

	gtk_editable_set_position(editable,
				  xmms_entry_word_position(gtk_editable_get_text(editable),
							   gtk_editable_get_position(editable), FALSE));
}

static void gtk_move_beginning_of_line (GtkEntry *entry)
{
	gtk_editable_set_position(GTK_EDITABLE(entry), 0);
}

static void gtk_move_end_of_line (GtkEntry *entry)
{
	gtk_editable_set_position(GTK_EDITABLE(entry), -1);
}
