/*
 * Copyright (C) 2001,  Espen Skoglund <esk@ira.uka.de>
 *
 * This program is free software; you can redistribute it and/or
 * modify it under the terms of the GNU General Public License
 * as published by the Free Software Foundation; either version 2
 * of the License, or (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program; if not, write to the Free Software
 * Foundation, Inc., 59 Temple Place - Suite 330, Boston, MA
 * 02111-1307, USA.
 *
 */
#ifndef XMMS_TITLESTRING_H
#define XMMS_TITLESTRING_H

#include <glib.h>
#include <gtk/gtk.h>


typedef struct
{
	gint	__size;
	gint	__version;

	gchar	*performer;
	gchar	*album_name;
	gchar	*track_name;
	gint	 track_number;
	gint	 year;
	gchar	*date;
	gchar	*genre;
	gchar	*comment;
	gchar	*file_name;
	gchar	*file_ext;
	gchar	*file_path;
}
TitleInput;


#define XMMS_TITLEINPUT_SIZE	sizeof(TitleInput)
#define XMMS_TITLEINPUT_VERSION	(1)

#define XMMS_NEW_TITLEINPUT(input) G_STMT_START {	\
	input = g_malloc0(sizeof(TitleInput));		\
	input->__size = XMMS_TITLEINPUT_SIZE;		\
	input->__version = XMMS_TITLEINPUT_VERSION;	\
} G_STMT_END


#ifdef __cplusplus
extern "C" {
#endif

gchar *xmms_get_titlestring(gchar *fmt, TitleInput *input);
GtkWidget* xmms_titlestring_descriptions(char* tags, int rows);

#ifdef __cplusplus
}
#endif

#endif
