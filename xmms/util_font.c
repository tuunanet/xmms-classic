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
#include "util_font.h"

#include <stdlib.h>
#include <string.h>

static gchar *util_font_scale_xlfd(const gchar *name, gint scale)
{
	gchar **fields;
	gchar *scaled = NULL;
	gchar *pixel_str, *point_str;
	gchar *end;
	glong pixel, point;
	guint n_fields;

	fields = g_strsplit(name, "-", 0);
	n_fields = g_strv_length(fields);
	if (n_fields < 14 || fields[0][0] != '\0')
		goto out;

	pixel = strtol(fields[7], &end, 10);
	if (end == fields[7] || *end != '\0' || pixel < 1)
		goto out;
	point = strtol(fields[8], &end, 10);
	if (end == fields[8] || *end != '\0' || point < 1)
		goto out;

	pixel = MAX((pixel * scale + 50) / 100, 1);
	point = MAX((point * scale + 50) / 100, 1);
	pixel_str = g_strdup_printf("%ld", pixel);
	point_str = g_strdup_printf("%ld", point);
	g_free(fields[7]);
	g_free(fields[8]);
	fields[7] = pixel_str;
	fields[8] = point_str;
	scaled = g_strjoinv("-", fields);

out:
	g_strfreev(fields);
	return scaled;
}

gint util_playlist_font_scale_for_skin_scale(gint skin_scale)
{
	gint scale = MAX(skin_scale, 1);

	return CLAMP((100 + scale - 1) / scale,
		     XMMS_MIN_PLAYLIST_FONT_SCALE,
		     XMMS_MAX_PLAYLIST_FONT_SCALE);
}

gchar *util_font_scale_name(const gchar *name, gint scale)
{
	gchar **entries;
	gchar *entry_scaled;
	gint i;

	g_return_val_if_fail(name != NULL, NULL);

	if (scale < XMMS_MIN_PLAYLIST_FONT_SCALE)
		scale = XMMS_MIN_PLAYLIST_FONT_SCALE;
	else if (scale > XMMS_MAX_PLAYLIST_FONT_SCALE)
		scale = XMMS_MAX_PLAYLIST_FONT_SCALE;
	if (scale == 100)
		return NULL;

	if (!strchr(name, ','))
		return util_font_scale_xlfd(name, scale);

	entries = g_strsplit(name, ",", 0);
	for (i = 0; entries[i] != NULL; i++)
	{
		entry_scaled = util_font_scale_xlfd(entries[i], scale);
		if (entry_scaled)
		{
			g_free(entries[i]);
			entries[i] = entry_scaled;
		}
	}
	return g_strjoinv(",", entries);
}

const gchar *util_font_resolve_default(const gchar *name)
{
	if (!name)
		return NULL;
	if (!strcmp(name, XMMS_LEGACY_PLAYLIST_FONT) ||
	    !strcmp(name, XMMS_INTERIM_PLAYLIST_FONT) ||
	    !strcmp(name, XMMS_INTERIM_FIXED_PLAYLIST_FONT) ||
	    !strcmp(name, XMMS_INTERIM_PROPORTIONAL_PLAYLIST_FONT) ||
	    !strcmp(name, XMMS_INTERIM_SEMICONDENSED_PLAYLIST_FONT) ||
	    !strcmp(name, XMMS_INTERIM_LATIN1_PLAYLIST_FONT) ||
	    !strcmp(name, XMMS_DEFAULT_PLAYLIST_FONT))
		return XMMS_DEFAULT_PLAYLIST_FONT;
	if (!strcmp(name, XMMS_LEGACY_MAINWIN_FONT) ||
	    !strcmp(name, XMMS_INTERIM_MAINWIN_FONT) ||
	    !strcmp(name, XMMS_INTERIM_FIXED_MAINWIN_FONT) ||
	    !strcmp(name, XMMS_INTERIM_PROPORTIONAL_MAINWIN_FONT) ||
	    !strcmp(name, XMMS_INTERIM_LATIN1_MAINWIN_FONT) ||
	    !strcmp(name, XMMS_DEFAULT_MAINWIN_FONT))
		return XMMS_DEFAULT_MAINWIN_FONT;
	return NULL;
}

const gchar *util_font_snap_default(const gchar *canonical, gint scale_percent)
{
	if (canonical && !strcmp(canonical, XMMS_DEFAULT_PLAYLIST_FONT) &&
	    scale_percent >= 200)
		return XMMS_HIDPI_PLAYLIST_FONT;
	return NULL;
}

BitmapFont *util_font_try_load(const gchar *name)
{
	if (!name || !*name)
		return NULL;
	return bitmap_font_load(name);
}

BitmapFont *util_font_load(char *name)
{
	BitmapFont *font;
	const gchar *default_name;

	default_name = util_font_resolve_default(name);
	font = util_font_try_load(default_name ? default_name : name);

	if (!font)
	{
		g_warning("Failed to open font: \"%s\".", name);
		font = bitmap_font_load("fixed");
	}

	return font;
}
