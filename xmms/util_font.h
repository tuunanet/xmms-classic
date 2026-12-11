/*  XMMS - Cross-platform multimedia player
 *  Copyright (C) 1998-2001  Peter Alm, Mikael Alm, Olle Hallnas,
 *                           Thomas Nilsson and 4Front Technologies
 *  Copyright (C) 1999-2006  Haavard Kvaalen <havardk@xmms.org>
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
#ifndef UTIL_FONT_H
#define UTIL_FONT_H

#include <glib.h>

#include "bitmapfont.h"

#define XMMS_LEGACY_PLAYLIST_FONT "-adobe-helvetica-bold-r-*-*-10-*"
#define XMMS_LEGACY_MAINWIN_FONT "-adobe-helvetica-medium-r-*-*-8-*"
#define XMMS_INTERIM_PLAYLIST_FONT \
	"-misc-fixed-bold-r-normal--10-*-*-*-*-*-iso10646-1"
#define XMMS_INTERIM_MAINWIN_FONT \
	"-misc-fixed-medium-r-normal--8-*-*-*-*-*-iso10646-1"
#define XMMS_INTERIM_FIXED_PLAYLIST_FONT \
	"-misc-fixed-bold-r-normal--10-*-*-*-*-*-iso8859-1"
#define XMMS_INTERIM_FIXED_MAINWIN_FONT \
	"-misc-fixed-medium-r-normal--8-*-*-*-*-*-iso8859-1"
#define XMMS_INTERIM_PROPORTIONAL_PLAYLIST_FONT \
	"-adobe-helvetica-bold-r-normal--10-*-*-*-p-*-iso8859-1"
#define XMMS_INTERIM_PROPORTIONAL_MAINWIN_FONT \
	"-adobe-helvetica-medium-r-normal--8-*-*-*-p-*-iso8859-1"
#define XMMS_INTERIM_CLASSIC_FONT "fixed"
#define XMMS_INTERIM_SEMICONDENSED_PLAYLIST_FONT \
	"-misc-fixed-bold-r-semicondensed--13-120-75-75-c-60-iso8859-1"
#define XMMS_INTERIM_LATIN1_PLAYLIST_FONT \
	"-misc-fixed-medium-r-semicondensed--12-110-75-75-c-60-iso8859-1"
#define XMMS_INTERIM_LATIN1_MAINWIN_FONT \
	"-misc-fixed-medium-r-semicondensed--13-120-75-75-c-60-iso8859-1"
#define XMMS_INTERIM_PLAYLIST_FONT_SCALE 90
#define XMMS_DEFAULT_PLAYLIST_FONT \
	"-misc-fixed-medium-r-semicondensed--12-110-75-75-c-60-iso10646-1," \
	"-misc-fixed-medium-r-semicondensed--12-110-75-75-c-60-iso8859-1"
#define XMMS_DEFAULT_MAINWIN_FONT \
	"-misc-fixed-medium-r-semicondensed--13-120-75-75-c-60-iso10646-1," \
	"-misc-fixed-medium-r-semicondensed--13-120-75-75-c-60-iso8859-1"
#define XMMS_HIDPI_PLAYLIST_FONT \
	"-misc-fixed-medium-r-normal--20-200-75-75-c-100-iso10646-1," \
	"-misc-fixed-medium-r-normal--20-200-75-75-c-100-iso8859-1"

#define XMMS_MIN_PLAYLIST_FONT_SCALE 25
#define XMMS_DEFAULT_PLAYLIST_FONT_SCALE 100
#define XMMS_MAX_PLAYLIST_FONT_SCALE 400

gint util_playlist_font_scale_for_skin_scale(gint skin_scale);
BitmapFont *util_font_load(gchar *name);
BitmapFont *util_font_try_load(const gchar *name);
const gchar *util_font_resolve_default(const gchar *name);
const gchar *util_font_snap_default(const gchar *canonical, gint scale_percent);
gchar *util_font_scale_name(const gchar *name, gint scale);

#endif
