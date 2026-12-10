/*  XMMS - Cross-platform multimedia player
 *  Copyright (C) 1998-2001  Peter Alm, Mikael Alm, Olle Hallnas,
 *                           Thomas Nilsson and 4Front Technologies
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
#ifndef BITMAPFONT_H
#define BITMAPFONT_H

#include <glib.h>
#include <cairo.h>
#include <gdk/gdk.h>


typedef struct _BitmapFont BitmapFont;

BitmapFont *bitmap_font_load(const gchar *name);
void bitmap_font_free(BitmapFont *font);

gint bitmap_font_ascent(const BitmapFont *font);
gint bitmap_font_descent(const BitmapFont *font);

gint bitmap_font_text_width(const BitmapFont *font, const gchar *utf8);
gint bitmap_font_text_width_bytes(const BitmapFont *font, const gchar *bytes,
				  gint len);
gint bitmap_font_char_width(const BitmapFont *font, guint32 codepoint);

void bitmap_font_draw(cairo_t *cr, const BitmapFont *font, gint x,
		      gint baseline, const gchar *utf8,
		      const GdkRGBA *color);
void bitmap_font_draw_bytes(cairo_t *cr, const BitmapFont *font, gint x,
			    gint baseline, const gchar *bytes, gint len,
			    const GdkRGBA *color);

GList *bitmap_font_list(void);

#endif
