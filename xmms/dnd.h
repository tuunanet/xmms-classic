/*  XMMS - Cross-platform multimedia player
 *  Copyright (C) 1998-2000  Peter Alm, Mikael Alm, Olle Hallnas, Thomas Nilsson and 4Front Technologies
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
#ifndef XMMS_DND_H
#define XMMS_DND_H

/*
 * Drag-and-drop destination, GTK4.
 *
 * GTK2 advertised three GtkTargetEntry rows - "text/plain", "text/uri-list"
 * and "STRING" - with gtk_drag_dest_set() and received the payload as
 * GtkSelectionData->data from a "drag-data-received" signal. GTK4 negotiates
 * GdkContentFormats instead and hands the payload to a GtkDropTarget::drop
 * callback as a GValue of one of the accepted GTypes.
 *
 * GDK registers exactly two deserializers for the old MIME list:
 *
 *	text/uri-list	-> GDK_TYPE_FILE_LIST (a GdkFileList of GFile)
 *	text/plain	-> G_TYPE_STRING
 *
 * "STRING" has no deserializer of its own, but every source that offers it
 * offers text/plain as well, so the two GTypes cover all three old rows.
 * Both windows share xmms_drop_dest_set() for the wiring and
 * xmms_drop_text() to flatten the payload back into the newline-separated
 * list of paths and URLs that playlist_ins_url_string() already parses.
 */

/* Number of GTypes in the destination's accepted set. */
#define XMMS_DROP_N_GTYPES 2

/*
 * Install a drop destination on widget. drop_cb is a GtkDropTarget::drop
 * handler: gboolean (*)(GtkDropTarget *, const GValue *, gdouble x,
 * gdouble y, gpointer), returning TRUE when the payload was consumed.
 */
void xmms_drop_dest_set(GtkWidget *widget, GCallback drop_cb);

/*
 * Flatten a drop payload into one string of newline-separated paths or
 * URLs - the bytes the old GtkSelectionData->data carried - or NULL when
 * the payload holds nothing to play. Free with g_free().
 */
gchar *xmms_drop_text(const GValue *value);

#endif /* XMMS_DND_H */
