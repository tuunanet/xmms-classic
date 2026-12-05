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

/*
 * In-process bitmap font loader (ADR-0002, xmms-gtk4-nki).
 *
 * Loads BDF and PCF (optionally gzipped) glyph data by XLFD name and
 * blits glyph cells through cairo, replacing the GdkFont/gdk_draw_text
 * API that GTK4 removed. The loader reads the same font files the X
 * server reads (fonts.dir / fonts.alias over the X11 font directories),
 * so playlist rows stay pixel-identical to the reference.
 *
 * A comma-separated name loads as a fallback chain (the fontset shape
 * the defaults use): each entry that resolves joins the chain, text
 * drawing consults entries in order, and the first entry that carries a
 * glyph wins. Metrics (ascent/descent) come from the first entry, the
 * same way X reports the primary font of a fontset.
 *
 * Raw-byte drawing follows XDrawString semantics: bytes are mapped to
 * the U+00xx codepoints and drawn against the primary font only.
 * UTF-8 drawing follows fontset semantics with per-glyph fallback.
 *
 * When an exact XLFD is not on disk the loader scales the nearest font
 * of the same family, reproducing the on-demand bitmap scaling the X
 * server did for the 25-400% playlist_font_scale ladder (see the
 * scale ceiling comment in bitmapfont.c).
 */

typedef struct _BitmapFont BitmapFont;

/* Load an XLFD name, or a comma-separated chain of them. Returns NULL
 * when no entry resolves. */
BitmapFont *bitmap_font_load(const gchar *name);
void bitmap_font_free(BitmapFont *font);

gint bitmap_font_ascent(const BitmapFont *font);
gint bitmap_font_descent(const BitmapFont *font);

/* Pixel width. The utf8 variant decodes codepoints (fontset lookup);
 * the bytes variant treats each byte as U+00xx against the primary
 * font, matching XTextWidth on the primary of a fontset. */
gint bitmap_font_text_width(const BitmapFont *font, const gchar *utf8);
gint bitmap_font_text_width_bytes(const BitmapFont *font, const gchar *bytes,
				  gint len);
/* Advance of a single codepoint in the primary font (0 when missing). */
gint bitmap_font_char_width(const BitmapFont *font, guint32 codepoint);

/*
 * Draw text with its baseline at (x, baseline) in cr's current user
 * space, which must be the 1x identity transform of a window surface.
 * Blitting is an exact 1-bit mask paint: glyph cells land on whole
 * pixels with the given solid colour.
 */
void bitmap_font_draw(cairo_t *cr, const BitmapFont *font, gint x,
		      gint baseline, const gchar *utf8,
		      const GdkRGBA *color);
void bitmap_font_draw_bytes(cairo_t *cr, const BitmapFont *font, gint x,
			    gint baseline, const gchar *bytes, gint len,
			    const GdkRGBA *color);

/*
 * Every XLFD the loader can resolve from the installed font files and
 * aliases, sorted, for the preferences font list. The list and its
 * strings are newly allocated: g_list_free_full(list, g_free).
 */
GList *bitmap_font_list(void);

#endif
