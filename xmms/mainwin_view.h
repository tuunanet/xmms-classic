/*  XMMS - Cross-platform multimedia player
 *  Copyright (C) 1998-2003  Peter Alm, Mikael Alm, Olle Hallnas,
 *                           Thomas Nilsson and 4Front Technologies
 *  Copyright (C) 1999-2004  Haavard Kvaalen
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

#ifndef XMMS_MAINWIN_VIEW_H
#define XMMS_MAINWIN_VIEW_H

#include "xmms.h"

void mainwin_view_create_titlebar(void);
void mainwin_view_create_display(void);
void mainwin_view_create_body(void);
void mainwin_view_create_shaded_timer(void);
void mainwin_view_init_shade(void);
void mainwin_update_song_info(void);

void mainwin_view_apply_shade(gboolean shaded);
gboolean mainwin_view_inside(gint x, gint y);
gboolean mainwin_view_shaded_time_inside(gint x, gint y);

void mainwin_view_set_time_numbers(gint minus, gint ten_min, gint min,
				   gint ten_sec, gint sec);
void mainwin_view_set_countdown_numbers(gint ten_min, gint min,
					gint ten_sec, gint sec);
void mainwin_view_set_shaded_time_text(gchar * min, gchar * sec);

#endif /* XMMS_MAINWIN_VIEW_H */
