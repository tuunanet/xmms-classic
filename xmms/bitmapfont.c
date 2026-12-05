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
/*
 * In-process BDF/PCF loader behind bitmapfont.h (ADR-0002).
 *
 * Font discovery mirrors the X server: every directory on the search
 * path contributes its fonts.dir (file -> XLFD) and fonts.alias
 * (name -> XLFD). The path is $XMMS_FONT_PATH (colon separated) when
 * set, prepended to the stock X11 bitmap-font directories.
 *
 * PCF layout notes (validated byte for byte against 6x12/6x13/10x20
 * and a bdftopcf-built fixture):
 *  - the TOC and every section's own format word are little-endian;
 *  - payload word order inside a section follows format bit 2
 *    (1 = most significant byte first), glyph bit order follows bit 3,
 *    and the glyph pad is 1 << (format & 3) bytes per row;
 *  - compressed metrics are a 16-bit count followed by 5-byte records,
 *    each value stored as byte + 0x80;
 *  - the bitmap data fills the tail of the section, after the offset
 *    table and four per-pad size words.
 *
 * When an exact XLFD is absent, the nearest same-family file font is
 * scaled to the requested size: metrics multiply by the point-size
 * ratio, floored - the same integers the X server reported - glyph
 * bitmaps are resampled nearest-neighbour vertically, and advances
 * follow the average-width ratio (identity for every ladder rewrite,
 * which keeps the 6px cell of the default font at any scale, exactly
 * as the server did). The ceiling below reproduces the server's
 * measured refusal boundary - semicondensed requests scaled up to
 * 21px and refused at 22px - so the default ladder at 200% and above
 * still falls through to util_font_snap_default()'s 10x20 HiDPI font.
 * Glyph bitmaps keep their source cell width when the average width
 * changes; only the ladder's fixed-width rewrites are byte-exact, and
 * those are the parity-relevant ones (epic decision D5).
 */
#include "bitmapfont.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <zlib.h>

#define BM_MAX_SCALE_PX 21

typedef struct {
	gchar *xlfd;		/* original case; table key is lower case */
	gchar *path;
	gboolean sized;		/* px/pt/avg parsed once */
	gint px, pt, avg;	/* fields 7/8/12, -1 when not numeric */
	gchar *family_key;	/* fields 1-6,11,13,14 joined, lower case */
} BmFontFile;

typedef struct {
	gint advance;
	gint ascent;		/* cell ascent used for baseline placement */
	gint rowbytes;
	gint rows;
	guchar *bits;		/* canonical: col c = bit (7 - c % 8) */
	cairo_surface_t *surface;	/* lazy A8 mask */
} BmGlyph;

typedef struct {
	gchar *xlfd;
	gint ascent, descent;
	gint max_advance;
	GPtrArray *store;	/* owns every BmGlyph */
	GHashTable *glyphs;	/* codepoint -> BmGlyph (owned by store) */
} BmEntry;

struct _BitmapFont {
	GList *entries;		/* BmEntry *, primary first */
};

/* ---------------- font file index ---------------- */

typedef struct {
	GHashTable *files;	/* lower(XLFD) -> BmFontFile * */
	GHashTable *aliases;	/* lower(name) -> target name */
	GHashTable *family;	/* family_key -> GList of BmFontFile * */
	gboolean built;
} BmIndex;

static BmIndex bm_index;

static const gchar *bm_default_dirs[] = {
	"/usr/share/fonts/X11/misc",
	"/usr/share/fonts/X11/75dpi",
	"/usr/share/fonts/X11/100dpi",
	"/usr/local/share/fonts/X11/misc",
};

static void bm_index_add_dir(const gchar *dir)
{
	gchar *path, *contents = NULL;
	gchar **lines;
	guint i;

	path = g_build_filename(dir, "fonts.dir", NULL);
	if (g_file_get_contents(path, &contents, NULL, NULL)) {
		lines = g_strsplit(contents, "\n", 0);
		/* line 0 is the entry count; then "file XLFD" */
		for (i = 1; lines[i] && *lines[i]; i++) {
			gchar *sep = strchr(lines[i], ' ');
			BmFontFile *ff;
			gchar *file_part, *xlfd, *key;

			if (!sep)
				continue;
			file_part = g_strndup(lines[i], sep - lines[i]);
			xlfd = g_strdup(sep + 1);
			g_strstrip(xlfd);
			if (strlen(xlfd) > 1 && xlfd[0] == '"' &&
			    xlfd[strlen(xlfd) - 1] == '"') {
				gchar *unq = g_strndup(xlfd + 1,
						       strlen(xlfd) - 2);
				g_free(xlfd);
				xlfd = unq;
			}
			key = g_ascii_strdown(xlfd, -1);
			if (!g_hash_table_lookup(bm_index.files, key)) {
				gchar *full = g_build_filename(dir, file_part,
							       NULL);
				if (g_file_test(full, G_FILE_TEST_EXISTS)) {
					ff = g_new0(BmFontFile, 1);
					ff->xlfd = g_strdup(xlfd);
					ff->path = full;
					g_hash_table_insert(bm_index.files,
							    key, ff);
					key = NULL;
				} else {
					g_free(full);
				}
			}
			g_free(key);
			g_free(file_part);
			g_free(xlfd);
		}
		g_strfreev(lines);
		g_free(contents);
	}
	g_free(path);

	path = g_build_filename(dir, "fonts.alias", NULL);
	if (g_file_get_contents(path, &contents, NULL, NULL)) {
		lines = g_strsplit(contents, "\n", 0);
		for (i = 0; lines[i] && *lines[i]; i++) {
			gchar *sep;
			gchar *name, *target;

			if (lines[i][0] == '!' || lines[i][0] == '#')
				continue;
			sep = strchr(lines[i], ' ');
			if (!sep)
				continue;
			name = g_strndup(lines[i], sep - lines[i]);
			target = g_strdup(sep + 1);
			g_strstrip(target);
			if (strlen(target) > 1 && target[0] == '"' &&
			    target[strlen(target) - 1] == '"') {
				gchar *unq = g_strndup(target + 1,
						       strlen(target) - 2);
				g_free(target);
				target = unq;
			}
			g_hash_table_insert(bm_index.aliases,
					    g_ascii_strdown(name, -1), target);
			g_free(name);
		}
		g_strfreev(lines);
		g_free(contents);
	}
	g_free(path);
}

/* fields 1-6,11,13,14: everything size and resolution independent */
static gchar *bm_family_key(const gchar *xlfd)
{
	gchar **f = g_strsplit(xlfd, "-", 0);
	guint n = g_strv_length(f);
	GString *s;
	guint idx[] = { 1, 2, 3, 4, 5, 6, 11, 13, 14 };
	guint i;

	if (n < 15) {
		g_strfreev(f);
		return NULL;
	}
	s = g_string_new(NULL);
	for (i = 0; i < G_N_ELEMENTS(idx); i++) {
		gchar *low = g_ascii_strdown(f[idx[i]], -1);
		g_string_append(s, low);
		g_string_append_c(s, '|');
		g_free(low);
	}
	g_strfreev(f);
	return g_string_free(s, FALSE);
}

static void bm_file_free(gpointer data)
{
	BmFontFile *ff = data;

	g_free(ff->xlfd);
	g_free(ff->path);
	g_free(ff->family_key);
	g_free(ff);
}

static void bm_index_build(void)
{
	const gchar *env;
	GHashTableIter iter;
	gpointer key, value;
	guint i;

	if (bm_index.built)
		return;
	bm_index.built = TRUE;
	bm_index.files = g_hash_table_new_full(g_str_hash, g_str_equal,
					       g_free, bm_file_free);
	bm_index.aliases = g_hash_table_new_full(g_str_hash, g_str_equal,
						 g_free, g_free);
	bm_index.family = g_hash_table_new_full(g_str_hash, g_str_equal,
						g_free, NULL);

	env = g_getenv("XMMS_FONT_PATH");
	if (env && *env) {
		gchar **dirs = g_strsplit(env, ":", 0);

		for (i = 0; dirs[i]; i++)
			bm_index_add_dir(dirs[i]);
		g_strfreev(dirs);
	}
	for (i = 0; i < G_N_ELEMENTS(bm_default_dirs); i++)
		bm_index_add_dir(bm_default_dirs[i]);

	g_hash_table_iter_init(&iter, bm_index.files);
	while (g_hash_table_iter_next(&iter, &key, &value)) {
		BmFontFile *ff = value;
		GList *list;

		ff->family_key = bm_family_key(ff->xlfd);
		if (!ff->family_key)
			continue;
		list = g_hash_table_lookup(bm_index.family, ff->family_key);
		list = g_list_append(list, ff);
		g_hash_table_insert(bm_index.family, g_strdup(ff->family_key),
				    list);
	}
}

/* numeric XLFD field, -1 when wildcard or not a number */
static gint bm_field_int(const gchar *field)
{
	gchar *end;
	glong v;

	if (!field || !*field || *field == '*' || *field == '?')
		return -1;
	v = strtol(field, &end, 10);
	if (end == field || *end != '\0' || v < 0 || v > 100000)
		return -1;
	return (gint) v;
}

static void bm_file_sized(BmFontFile *ff)
{
	gchar **cf;

	if (ff->sized)
		return;
	ff->sized = TRUE;
	ff->px = ff->pt = ff->avg = -1;
	cf = g_strsplit(ff->xlfd, "-", 0);
	if (g_strv_length(cf) >= 15) {
		ff->px = bm_field_int(cf[7]);
		ff->pt = bm_field_int(cf[8]);
		ff->avg = bm_field_int(cf[12]);
	}
	g_strfreev(cf);
}

/* ---------------- file reading ---------------- */

typedef struct {
	guchar *data;
	gsize len;
} BmBuffer;

static void bm_buffer_free(BmBuffer *buf)
{
	g_free(buf->data);
	buf->data = NULL;
	buf->len = 0;
}

static gboolean bm_read_file(const gchar *path, BmBuffer *out)
{
	gchar *contents = NULL;
	gsize len = 0;
	GError *err = NULL;

	out->data = NULL;
	out->len = 0;
	if (!g_file_get_contents(path, &contents, &len, &err)) {
		g_error_free(err);
		return FALSE;
	}
	if (len >= 2 && (guchar) contents[0] == 0x1f &&
	    (guchar) contents[1] == 0x8b) {
		gzFile gz = gzopen(path, "rb");
		GByteArray *arr;
		guchar chunk[4096];
		int n;

		g_free(contents);
		if (!gz)
			return FALSE;
		arr = g_byte_array_new();
		while ((n = gzread(gz, chunk, sizeof(chunk))) > 0)
			g_byte_array_append(arr, chunk, n);
		gzclose(gz);
		if (n < 0) {
			g_byte_array_free(arr, TRUE);
			return FALSE;
		}
		out->len = arr->len;
		out->data = g_byte_array_free(arr, FALSE);
		return out->len > 0;
	}
	out->data = (guchar *) contents;
	out->len = len;
	return len > 0;
}

/* ---------------- entry / glyph lifetime ---------------- */

static void bm_glyph_free(gpointer data)
{
	BmGlyph *g = data;

	if (g->surface)
		cairo_surface_destroy(g->surface);
	g_free(g->bits);
	g_free(g);
}

static void bm_entry_clear(BmEntry *e)
{
	if (e->glyphs) {
		g_hash_table_destroy(e->glyphs);
		e->glyphs = NULL;
	}
	if (e->store) {
		g_ptr_array_free(e->store, TRUE);
		e->store = NULL;
	}
	g_free(e->xlfd);
	e->xlfd = NULL;
}

static void bm_entry_free_cb(gpointer data)
{
	BmEntry *e = data;

	bm_entry_clear(e);
	g_free(e);
}

static BmEntry *bm_entry_new(void)
{
	BmEntry *e = g_new0(BmEntry, 1);

	e->store = g_ptr_array_new_with_free_func(bm_glyph_free);
	e->glyphs = g_hash_table_new_full(g_direct_hash, g_direct_equal,
					  NULL, NULL);
	return e;
}

/* ---------------- PCF ---------------- */

typedef struct {
	const guchar *sec;
	gsize size;
	gboolean le;		/* payload byte order */
} BmPcfSec;

/* byte-order aware readers: le = least significant byte first */
static guint32 bm_rd32(const guchar *p, gboolean le)
{
	return le ? (guint32) p[0] | ((guint32) p[1] << 8) |
		    ((guint32) p[2] << 16) | ((guint32) p[3] << 24)
		  : (guint32) p[3] | ((guint32) p[2] << 8) |
		    ((guint32) p[1] << 16) | ((guint32) p[0] << 24);
}

static guint16 bm_rd16(const guchar *p, gboolean le)
{
	return le ? (guint16) p[0] | ((guint16) p[1] << 8)
		  : (guint16) p[1] | ((guint16) p[0] << 8);
}

typedef struct {
	gint lsb, rsb, width, ascent, descent;
} BmPcfMetric;

static gboolean bm_pcf_toc_order(const BmBuffer *buf, gboolean *le)
{
	if (buf->len < 8)
		return FALSE;
	/* magic bytes 01 66 63 70 are the little-endian spelling of
	 * PCF_FILE_VERSION (0x70636601) */
	if (buf->data[0] == 0x01 && buf->data[1] == 0x66 &&
	    buf->data[2] == 0x63 && buf->data[3] == 0x70) {
		*le = TRUE;
		return TRUE;
	}
	if (buf->data[0] == 0x70 && buf->data[1] == 0x66 &&
	    buf->data[2] == 0x63 && buf->data[3] == 0x01) {
		*le = FALSE;
		return TRUE;
	}
	return FALSE;
}

static gboolean bm_pcf_section(const BmBuffer *buf, gboolean le,
			       guint32 want, BmPcfSec *out)
{
	guint32 n, i;

	if (buf->len < 8)
		return FALSE;
	n = bm_rd32(buf->data + 4, le);
	if (n == 0 || n > 64 || 8 + (gsize) n * 16 > buf->len)
		return FALSE;
	for (i = 0; i < n; i++) {
		const guchar *e = buf->data + 8 + i * 16;
		guint32 type = bm_rd32(e, le);
		guint32 fmt = bm_rd32(e + 4, le);
		guint32 size = bm_rd32(e + 8, le);
		guint32 offset = bm_rd32(e + 12, le);

		if (type == want) {
			if ((gsize) offset + size > buf->len || size < 4)
				return FALSE;
			out->sec = buf->data + offset;
			out->size = size;
			out->le = !((fmt >> 2) & 1);
			return TRUE;
		}
	}
	return FALSE;
}

static gint bm_rowbytes(gint pad, gint width)
{
	gint bytes = (width + 7) / 8;

	if (bytes < 1)
		bytes = 1;
	return (bytes + pad - 1) & ~(pad - 1);
}

static gboolean bm_pcf_load(const BmBuffer *buf, const gchar *xlfd,
			    BmEntry **out)
{
	gboolean le, bitmsb;
	BmPcfSec sec;
	BmPcfMetric *m = NULL;
	guint32 *offsets = NULL;
	guint32 nm = 0, nenc = 0, i;
	const guchar *data = NULL;
	gsize total = 0;
	guint32 fmt;
	BmEntry *e;
	guint16 minc = 0, maxc = 0, minb = 0, maxb = 0;
	const guchar *enc = NULL;

	*out = NULL;
	if (!bm_pcf_toc_order(buf, &le))
		return FALSE;
	if (!bm_pcf_section(buf, le, 0x04, &sec))
		return FALSE;
	fmt = bm_rd32(sec.sec, le);
	if ((fmt >> 8) & 1) {
		nm = bm_rd16(sec.sec + 4, sec.le);
		if ((gsize) 6 + (gsize) nm * 5 > sec.size)
			return FALSE;
		m = g_new(BmPcfMetric, nm ? nm : 1);
		{
			const guchar *p = sec.sec + 6;

			for (i = 0; i < nm; i++) {
				m[i].lsb = p[0] - 0x80;
				m[i].rsb = p[1] - 0x80;
				m[i].width = p[2] - 0x80;
				m[i].ascent = p[3] - 0x80;
				m[i].descent = p[4] - 0x80;
				p += 5;
			}
		}
	} else {
		nm = bm_rd32(sec.sec + 4, sec.le);
		if (nm > (1u << 24) ||
		    (gsize) 8 + (gsize) nm * 10 > sec.size)
			return FALSE;
		m = g_new(BmPcfMetric, nm ? nm : 1);
		{
			const guchar *p = sec.sec + 8;

			for (i = 0; i < nm; i++) {
				m[i].lsb = (gint16) bm_rd16(p, sec.le);
				m[i].rsb = (gint16) bm_rd16(p + 2, sec.le);
				m[i].width = (gint16) bm_rd16(p + 4, sec.le);
				m[i].ascent = (gint16) bm_rd16(p + 6, sec.le);
				m[i].descent = (gint16) bm_rd16(p + 8, sec.le);
				p += 10;
			}
		}
	}
	if (nm == 0) {
		g_free(m);
		return FALSE;
	}

	if (!bm_pcf_section(buf, le, 0x08, &sec)) {
		g_free(m);
		return FALSE;
	}
	fmt = bm_rd32(sec.sec, le);
	bitmsb = (fmt >> 3) & 1;
	{
		gint pad = 1 << (fmt & 3);

		if (sec.size < 8 || (gsize) 8 + (gsize) nm * 4 > sec.size) {
			g_free(m);
			return FALSE;
		}
		offsets = g_new(guint32, nm);
		for (i = 0; i < nm; i++)
			offsets[i] = bm_rd32(sec.sec + 8 + i * 4, sec.le);
		for (i = 0; i < nm; i++) {
			gint cw = MAX(m[i].width, m[i].rsb);

			total += (gsize) MAX(m[i].ascent + m[i].descent, 0) *
				 bm_rowbytes(pad, cw);
		}
		if (total == 0 || total > sec.size - 8 - (gsize) nm * 4) {
			g_free(offsets);
			g_free(m);
			return FALSE;
		}
		data = sec.sec + sec.size - total;
		if (data < sec.sec + 8 + (gsize) nm * 4) {
			g_free(offsets);
			g_free(m);
			return FALSE;
		}

		e = bm_entry_new();
		e->xlfd = g_strdup(xlfd);
		for (i = 0; i < nm; i++) {
			gint cw = MAX(m[i].width, m[i].rsb);
			gint rb = bm_rowbytes(pad, cw);
			gint rows = m[i].ascent + m[i].descent;
			BmGlyph *g;
			gint r;

			if (rows <= 0 || offsets[i] + (gsize) rows * rb > total)
				continue;
			g = g_new0(BmGlyph, 1);
			g->advance = m[i].width;
			g->ascent = m[i].ascent;
			g->rowbytes = rb;
			g->rows = rows;
			g->bits = g_malloc0((gsize) rows * rb);
			for (r = 0; r < rows; r++) {
				const guchar *src =
					data + offsets[i] + (gsize) r * rb;
				guchar *dst = g->bits + (gsize) r * rb;
				gint c;

				for (c = 0; c < rb * 8; c++) {
					gboolean on;

					if (bitmsb)
						on = (src[c / 8] >>
						      (7 - (c % 8))) & 1;
					else
						on = (src[c / 8] >>
						      (c % 8)) & 1;
					if (on)
						dst[c / 8] |= (guchar)
							(1 << (7 - (c % 8)));
				}
			}
			g_ptr_array_add(e->store, g);
			if (m[i].ascent > e->ascent)
				e->ascent = m[i].ascent;
			if (m[i].descent > e->descent)
				e->descent = m[i].descent;
			if (m[i].width > e->max_advance)
				e->max_advance = m[i].width;
		}
	}
	g_free(offsets);
	offsets = NULL;
	g_free(m);
	m = NULL;

	/* codepoint -> glyph index -> glyph object */
	if (bm_pcf_section(buf, le, 0x20, &sec) && sec.size >= 14) {
		const guchar *p = sec.sec + 4;

		minc = bm_rd16(p, sec.le);
		maxc = bm_rd16(p + 2, sec.le);
		minb = bm_rd16(p + 4, sec.le);
		maxb = bm_rd16(p + 6, sec.le);
		if (maxc >= minc && maxb >= minb) {
			nenc = (guint32) (maxc - minc + 1) *
			       (maxb - minb + 1);
			if ((gsize) 14 + (gsize) nenc * 2 <= sec.size)
				enc = sec.sec + 14;
		}
	}
	if (enc) {
		guint32 ci;

		for (ci = 0; ci < nenc; ci++) {
			guint16 idx = bm_rd16(enc + ci * 2, sec.le);
			guint32 b1, b2, cp;

			if (idx == 0xffff || idx >= e->store->len)
				continue;
			b1 = ci / (maxc - minc + 1) + minb;
			b2 = ci % (maxc - minc + 1) + minc;
			cp = (b1 << 8) | b2;
			if (cp == 0 || cp > 0x10ffff)
				continue;
			g_hash_table_insert(e->glyphs, GUINT_TO_POINTER(cp),
					    g_ptr_array_index(e->store, idx));
		}
	}
	*out = e;
	return TRUE;
}

/* ---------------- BDF ---------------- */

/* BDF hex rows are left-justified in whole nibbles; fold the digit
 * stream into bytes so odd digit counts land on the right bits. */
static void bm_hex_row(const gchar *hex, guchar *dst, gint nbytes)
{
	guint acc = 0;
	gint nbits = 0, out = 0;

	memset(dst, 0, (size_t) nbytes);
	for (; *hex; hex++) {
		gint d;

		if (*hex >= '0' && *hex <= '9')
			d = *hex - '0';
		else if (*hex >= 'a' && *hex <= 'f')
			d = *hex - 'a' + 10;
		else if (*hex >= 'A' && *hex <= 'F')
			d = *hex - 'A' + 10;
		else
			continue;
		acc = (acc << 4) | (guint) d;
		nbits += 4;
		while (nbits >= 8 && out < nbytes) {
			dst[out++] = (guchar) (acc >> (nbits - 8));
			nbits -= 8;
			acc &= (1u << nbits) - 1;
		}
	}
	if (nbits > 0 && out < nbytes)
		dst[out] = (guchar) (acc << (8 - nbits));
}

static gboolean bm_bdf_load(const BmBuffer *buf, const gchar *xlfd,
			    BmEntry **out)
{
	gchar **lines;
	guint i;
	BmEntry *e;
	gint cell_asc = -1, cell_desc = -1, cell_w = -1;
	gint g_asc = 0, g_w = 0, g_x = 0, g_adv = -1, g_enc = -1;
	gint ink_rows = 0, ink_row = 0, ink_stride = 0;
	gboolean in_char = FALSE, in_bitmap = FALSE;
	guchar *ink = NULL;

	*out = NULL;
	if (buf->len < 9 || memcmp(buf->data, "STARTFONT", 9) != 0)
		return FALSE;
	lines = g_strsplit((const gchar *) buf->data, "\n", 0);
	e = bm_entry_new();
	e->xlfd = g_strdup(xlfd);

	for (i = 0; lines[i]; i++) {
		gchar *line = g_strstrip(lines[i]);

		if (in_bitmap) {
			if (g_ascii_strcasecmp(line, "ENDCHAR") == 0) {
				in_bitmap = FALSE;
				in_char = FALSE;
				if (ink && cell_asc >= 0 && g_adv >= 0 &&
				    g_enc > 0) {
					BmGlyph *g = g_new0(BmGlyph, 1);
					gint top = cell_asc - g_asc;
					gint r;

					g->advance = g_adv;
					g->ascent = cell_asc;
					g->rowbytes = ink_stride;
					g->rows = cell_asc + cell_desc;
					g->bits = g_malloc0((gsize) g->rows *
							    ink_stride);
					for (r = 0; r < ink_rows; r++) {
						gint dst_row = top + r;

						if (dst_row < 0 ||
						    dst_row >= g->rows)
							continue;
						memcpy(g->bits +
						       (gsize) dst_row *
						       ink_stride,
						       ink + (gsize) r *
						       ink_stride,
						       ink_stride);
					}
					g_ptr_array_add(e->store, g);
					g_hash_table_insert(e->glyphs,
							    GUINT_TO_POINTER
							    (g_enc), g);
					if (g_adv > e->max_advance)
						e->max_advance = g_adv;
				}
				g_free(ink);
				ink = NULL;
				continue;
			}
			if (line[0] && ink_row < ink_rows) {
				guchar row[512];
				gint nbytes = (g_w + 7) / 8;
				gint c;

				if (nbytes > (gint) sizeof(row))
					nbytes = sizeof(row);
				memset(row, 0, sizeof(row));
				bm_hex_row(line, row, nbytes);
				for (c = 0; c < g_w; c++) {
					gboolean on =
						(row[c / 8] >> (7 - (c % 8))) & 1;
					gint dc = g_x + c;

					if (on && dc >= 0 &&
					    dc < ink_stride * 8)
						ink[(gsize) ink_row *
						    ink_stride +
						    dc / 8] |= (guchar)
							(1 << (7 - (dc % 8)));
				}
			}
			if (line[0])
				ink_row++;
			continue;
		}
		if (g_ascii_strncasecmp(line, "FONTBOUNDINGBOX ", 16) == 0) {
			gchar **f = g_strsplit(g_strstrip(line + 16), " ", 0);

			if (g_strv_length(f) >= 4) {
				cell_w = atoi(f[0]);
				cell_asc = atoi(f[1]) + atoi(f[3]);
				cell_desc = -atoi(f[3]);
			}
			g_strfreev(f);
		} else if (g_ascii_strncasecmp(line, "FONT_ASCENT ", 12) == 0) {
			cell_asc = atoi(line + 12);
		} else if (g_ascii_strncasecmp(line, "FONT_DESCENT ", 13) == 0) {
			cell_desc = atoi(line + 13);
		} else if (g_ascii_strncasecmp(line, "STARTCHAR ", 10) == 0) {
			in_char = TRUE;
			g_asc = g_w = g_x = 0;
			g_adv = -1;
			g_enc = -1;
			ink_rows = ink_row = 0;
			g_free(ink);
			ink = NULL;
		} else if (in_char &&
			   g_ascii_strncasecmp(line, "ENCODING ", 9) == 0) {
			g_enc = atoi(line + 9);
			if (g_enc < 0)
				in_char = FALSE;
		} else if (in_char &&
			   g_ascii_strncasecmp(line, "DWIDTH ", 7) == 0) {
			g_adv = atoi(line + 7);
		} else if (in_char &&
			   g_ascii_strncasecmp(line, "BBX ", 4) == 0) {
			gchar **f = g_strsplit(g_strstrip(line + 4), " ", 0);

			if (g_strv_length(f) >= 4) {
				g_w = atoi(f[0]);
				g_asc = atoi(f[1]) + atoi(f[3]);
				g_x = atoi(f[2]);
				ink_rows = atoi(f[1]);
			}
			g_strfreev(f);
		} else if (in_char &&
			   g_ascii_strcasecmp(line, "BITMAP") == 0) {
			if (cell_asc < 0 || cell_desc < 0 || cell_w < 1 ||
			    g_w < 0 || ink_rows < 0) {
				in_char = FALSE;
				continue;
			}
			ink_stride = bm_rowbytes(4, MAX(cell_w, g_x + g_w));
			ink = g_malloc0((gsize) MAX(ink_rows, 1) * ink_stride);
			ink_row = 0;
			in_bitmap = TRUE;
		}
	}
	g_free(ink);

	if (e->store->len == 0) {
		bm_entry_free_cb(e);
		g_strfreev(lines);
		return FALSE;
	}
	if (cell_asc >= 0 && cell_desc >= 0) {
		e->ascent = cell_asc;
		e->descent = cell_desc;
	}
	g_strfreev(lines);
	*out = e;
	return TRUE;
}

/* ---------------- file dispatch ---------------- */

static BmEntry *bm_parse_file(const gchar *path, const gchar *xlfd)
{
	BmBuffer buf;
	BmEntry *e = NULL;

	if (!bm_read_file(path, &buf))
		return NULL;
	if (buf.len >= 4 &&
	    ((buf.data[0] == 0x01 && buf.data[1] == 0x66 &&
	      buf.data[2] == 0x63 && buf.data[3] == 0x70) ||
	     (buf.data[0] == 0x70 && buf.data[1] == 0x66 &&
	      buf.data[2] == 0x63 && buf.data[3] == 0x01)))
		bm_pcf_load(&buf, xlfd, &e);
	else
		bm_bdf_load(&buf, xlfd, &e);
	bm_buffer_free(&buf);
	return e;
}

/* ---------------- resolution ---------------- */

static BmEntry *bm_load_name(const gchar *name, gint depth);

static BmEntry *bm_pattern_load(const gchar *lower_name)
{
	GList *keys = NULL, *l;
	GHashTableIter iter;
	gpointer key, value;
	BmEntry *e = NULL;

	g_hash_table_iter_init(&iter, bm_index.files);
	while (g_hash_table_iter_next(&iter, &key, &value)) {
		if (g_pattern_match_simple(lower_name, (gchar *) key))
			keys = g_list_prepend(keys, g_strdup((gchar *) key));
	}
	keys = g_list_sort(keys, (GCompareFunc) strcmp);
	for (l = keys; l; l = l->next) {
		BmFontFile *ff = g_hash_table_lookup(bm_index.files,
						      l->data);

		if (!ff)
			continue;
		e = bm_parse_file(ff->path, ff->xlfd);
		if (e)
			break;
	}
	g_list_free_full(keys, g_free);
	return e;
}

/*
 * Scale the nearest same-family file font to the requested size.
 * Returns NULL past the measured X server ceiling (see file header).
 */
static BmEntry *bm_scale_load(const gchar *name, gchar **fields)
{
	gchar *fkey;
	GList *candidates, *l;
	BmFontFile *nearest = NULL;
	gint target_px, target_pt, target_avg;
	gdouble k, f;
	BmEntry *src, *scaled;
	GHashTable *map;

	target_px = bm_field_int(fields[7]);
	if (target_px < 1)
		return NULL;
	target_pt = bm_field_int(fields[8]);
	target_avg = bm_field_int(fields[12]);
	fkey = bm_family_key(name);
	if (!fkey)
		return NULL;
	candidates = g_hash_table_lookup(bm_index.family, fkey);
	g_free(fkey);
	for (l = candidates; l; l = l->next) {
		BmFontFile *ff = l->data;
		gint dist;

		bm_file_sized(ff);
		if (ff->px < 1)
			continue;
		dist = abs(ff->px - target_px);
		if (!nearest || dist < abs(nearest->px - target_px) ||
		    (dist == abs(nearest->px - target_px) &&
		     ff->px < nearest->px))
			nearest = ff;
	}
	if (!nearest)
		return NULL;
	if (target_px > MAX(nearest->px, BM_MAX_SCALE_PX))
		return NULL;
	if (target_pt >= 1 && nearest->pt >= 1)
		k = (gdouble) target_pt / nearest->pt;
	else
		k = (gdouble) target_px / nearest->px;
	if (k <= 0)
		return NULL;
	if (target_avg >= 1 && nearest->avg > 0)
		f = (gdouble) target_avg / nearest->avg;
	else
		f = 1.0;

	src = bm_parse_file(nearest->path, nearest->xlfd);
	if (!src)
		return NULL;

	scaled = bm_entry_new();
	scaled->xlfd = g_strdup(name);
	scaled->ascent = (gint) floor(src->ascent * k);
	scaled->descent = (gint) floor(src->descent * k);
	scaled->max_advance = (gint) floor(src->max_advance * f + 0.5);

	map = g_hash_table_new(g_direct_hash, g_direct_equal);
	{
		GHashTableIter iter;
		gpointer key, value;

		g_hash_table_iter_init(&iter, src->glyphs);
		while (g_hash_table_iter_next(&iter, &key, &value)) {
			BmGlyph *old = value;
			BmGlyph *ng;
			gint rows_s, rows_t, desc_s, r, c;

			if (g_hash_table_contains(map, old))
				continue;
			ng = g_new0(BmGlyph, 1);
			ng->advance = (gint) floor(old->advance * f + 0.5);
			ng->ascent = (gint) floor(old->ascent * k);
			rows_s = old->rows;
			desc_s = rows_s - old->ascent;
			rows_t = ng->ascent + (gint) floor(desc_s * k);
			if (rows_t < 1)
				rows_t = 1;
			ng->rowbytes = old->rowbytes;
			ng->rows = rows_t;
			ng->bits = g_malloc0((gsize) rows_t * ng->rowbytes);
			for (r = 0; r < rows_t; r++) {
				gint sr = (gint) ((gint64) r * rows_s / rows_t);

				if (sr >= rows_s)
					sr = rows_s - 1;
				for (c = 0; c < ng->rowbytes * 8; c++) {
					gint sc = (gint)
						((gint64) c *
						 (old->rowbytes * 8) /
						 (ng->rowbytes * 8));

					if (sc >= old->rowbytes * 8)
						sc = old->rowbytes * 8 - 1;
					if (sc < 0)
						sc = 0;
					if ((old->bits[(gsize) sr *
						       old->rowbytes +
						       sc / 8] >>
					     (7 - (sc % 8))) & 1)
						ng->bits[(gsize) r *
							 ng->rowbytes +
							 c / 8] |= (guchar)
								(1 << (7 - (c %
									    8)));
				}
			}
			g_ptr_array_add(scaled->store, ng);
			g_hash_table_insert(map, old, ng);
		}
	}
	{
		GHashTableIter iter;
		gpointer key, value;

		g_hash_table_iter_init(&iter, src->glyphs);
		while (g_hash_table_iter_next(&iter, &key, &value)) {
			g_hash_table_insert(scaled->glyphs, key,
					    g_hash_table_lookup(map, value));
		}
	}
	g_hash_table_destroy(map);
	bm_entry_free_cb(src);
	return scaled;
}

static BmEntry *bm_load_name(const gchar *name, gint depth)
{
	gchar *lower;
	BmFontFile *ff;
	BmEntry *e;
	const gchar *target;

	if (depth > 4)
		return NULL;
	bm_index_build();
	lower = g_ascii_strdown(name, -1);

	ff = g_hash_table_lookup(bm_index.files, lower);
	if (ff) {
		e = bm_parse_file(ff->path, ff->xlfd);
		g_free(lower);
		return e;
	}
	target = g_hash_table_lookup(bm_index.aliases, lower);
	if (target) {
		g_free(lower);
		return bm_load_name(target, depth + 1);
	}
	if (strchr(lower, '*') || strchr(lower, '?')) {
		e = bm_pattern_load(lower);
		g_free(lower);
		return e;
	}
	{
		gchar **fields = g_strsplit(name, "-", 0);

		e = NULL;
		if (g_strv_length(fields) >= 15 && fields[0][0] == '\0')
			e = bm_scale_load(name, fields);
		g_strfreev(fields);
	}
	g_free(lower);
	return e;
}

/* ---------------- glyph surfaces and drawing ---------------- */

static cairo_surface_t *bm_glyph_surface(BmGlyph *g)
{
	cairo_surface_t *surf;
	guchar *data;
	int stride, r;

	if (g->surface)
		return g->surface;
	surf = cairo_image_surface_create(CAIRO_FORMAT_A8,
					  g->rowbytes * 8, g->rows);
	if (cairo_surface_status(surf) != CAIRO_STATUS_SUCCESS) {
		cairo_surface_destroy(surf);
		return NULL;
	}
	stride = cairo_image_surface_get_stride(surf);
	data = cairo_image_surface_get_data(surf);
	memset(data, 0, (size_t) stride * g->rows);
	for (r = 0; r < g->rows; r++) {
		const guchar *src = g->bits + (gsize) r * g->rowbytes;
		guchar *dst = data + (size_t) r * stride;
		gint c;

		for (c = 0; c < g->rowbytes * 8; c++) {
			if ((src[c / 8] >> (7 - (c % 8))) & 1)
				dst[c] = 0xff;
		}
	}
	cairo_surface_mark_dirty(surf);
	g->surface = surf;
	return surf;
}

/* first entry carrying the glyph; primary only for byte drawing */
static BmGlyph *bm_lookup(const BitmapFont *font, guint32 cp,
			  gboolean primary_only, BmEntry **entry_out)
{
	GList *l;

	if (entry_out)
		*entry_out = font->entries->data;
	if (cp == 0 || cp > 0x10ffff)
		return NULL;
	for (l = font->entries; l; l = l->next) {
		BmEntry *e = l->data;
		BmGlyph *g = g_hash_table_lookup(e->glyphs,
						  GUINT_TO_POINTER(cp));

		if (g) {
			if (entry_out)
				*entry_out = e;
			return g;
		}
		if (primary_only)
			break;
	}
	return NULL;
}

static void bm_blit(cairo_t *cr, BmGlyph *g, gint pen, gint baseline,
		    const GdkRGBA *color)
{
	cairo_surface_t *surf = bm_glyph_surface(g);

	if (!surf)
		return;
	cairo_save(cr);
	cairo_set_source_rgba(cr, color->red, color->green, color->blue,
			      color->alpha);
	cairo_translate(cr, pen, baseline - g->ascent);
	cairo_mask_surface(cr, surf, 0, 0);
	cairo_restore(cr);
}

/* ---------------- public API ---------------- */

BitmapFont *bitmap_font_load(const gchar *name)
{
	BitmapFont *font;
	gchar **parts;
	guint i;

	g_return_val_if_fail(name != NULL, NULL);
	parts = g_strsplit(name, ",", 0);
	font = g_new0(BitmapFont, 1);
	for (i = 0; parts[i]; i++) {
		gchar *one = g_strstrip(g_strdup(parts[i]));
		BmEntry *e;

		if (!*one) {
			g_free(one);
			continue;
		}
		e = bm_load_name(one, 0);
		g_free(one);
		if (e)
			font->entries = g_list_append(font->entries, e);
	}
	g_strfreev(parts);
	if (!font->entries) {
		g_free(font);
		return NULL;
	}
	return font;
}

void bitmap_font_free(BitmapFont *font)
{
	if (!font)
		return;
	g_list_free_full(font->entries, bm_entry_free_cb);
	g_free(font);
}

gint bitmap_font_ascent(const BitmapFont *font)
{
	g_return_val_if_fail(font != NULL, 0);
	return ((BmEntry *) font->entries->data)->ascent;
}

gint bitmap_font_descent(const BitmapFont *font)
{
	g_return_val_if_fail(font != NULL, 0);
	return ((BmEntry *) font->entries->data)->descent;
}

gint bitmap_font_char_width(const BitmapFont *font, guint32 codepoint)
{
	BmEntry *primary;
	BmGlyph *g;

	g_return_val_if_fail(font != NULL, 0);
	primary = font->entries->data;
	g = bm_lookup(font, codepoint, FALSE, NULL);
	return g ? g->advance : primary->max_advance;
}

gint bitmap_font_text_width_bytes(const BitmapFont *font, const gchar *bytes,
				  gint len)
{
	BmEntry *primary;
	gint total = 0;
	gint i;

	g_return_val_if_fail(font != NULL, 0);
	g_return_val_if_fail(bytes != NULL || len == 0, 0);
	primary = font->entries->data;
	for (i = 0; i < len; i++) {
		BmGlyph *g = bm_lookup(font, (guchar) bytes[i], TRUE, NULL);

		total += g ? g->advance : primary->max_advance;
	}
	return total;
}

gint bitmap_font_text_width(const BitmapFont *font, const gchar *utf8)
{
	BmEntry *primary;
	const gchar *p;
	gint total = 0;

	g_return_val_if_fail(font != NULL, 0);
	if (!utf8)
		return 0;
	primary = font->entries->data;
	for (p = utf8; *p; p = g_utf8_next_char(p)) {
		guint32 cp = g_utf8_get_char(p);
		BmGlyph *g = bm_lookup(font, cp, FALSE, NULL);

		total += g ? g->advance : primary->max_advance;
	}
	return total;
}

void bitmap_font_draw_bytes(cairo_t *cr, const BitmapFont *font, gint x,
			    gint baseline, const gchar *bytes, gint len,
			    const GdkRGBA *color)
{
	BmEntry *primary;
	gint pen = x;
	gint i;

	g_return_if_fail(cr != NULL);
	g_return_if_fail(font != NULL);
	g_return_if_fail(color != NULL);
	primary = font->entries->data;
	for (i = 0; i < len; i++) {
		BmGlyph *g = bm_lookup(font, (guchar) bytes[i], TRUE, NULL);

		if (g)
			bm_blit(cr, g, pen, baseline, color);
		pen += g ? g->advance : primary->max_advance;
	}
}

void bitmap_font_draw(cairo_t *cr, const BitmapFont *font, gint x,
		      gint baseline, const gchar *utf8,
		      const GdkRGBA *color)
{
	BmEntry *primary;
	const gchar *p;
	gint pen = x;

	g_return_if_fail(cr != NULL);
	g_return_if_fail(font != NULL);
	g_return_if_fail(color != NULL);
	if (!utf8)
		return;
	primary = font->entries->data;
	for (p = utf8; *p; p = g_utf8_next_char(p)) {
		guint32 cp = g_utf8_get_char(p);
		BmEntry *entry = primary;
		BmGlyph *g = bm_lookup(font, cp, FALSE, &entry);

		if (g)
			bm_blit(cr, g, pen, baseline, color);
		pen += g ? g->advance : primary->max_advance;
	}
}

static gint bm_cmp_xlfd(gconstpointer a, gconstpointer b)
{
	const BmFontFile *fa = a, *fb = b;

	return g_ascii_strcasecmp(fa->xlfd, fb->xlfd);
}

GList *bitmap_font_list(void)
{
	GList *files = NULL, *names = NULL, *l;

	bm_index_build();
	{
		GHashTableIter iter;
		gpointer key, value;

		g_hash_table_iter_init(&iter, bm_index.files);
		while (g_hash_table_iter_next(&iter, &key, &value))
			files = g_list_prepend(files, value);
	}
	files = g_list_sort(files, bm_cmp_xlfd);
	for (l = files; l; l = l->next) {
		const BmFontFile *ff = l->data;

		names = g_list_prepend(names, g_strdup(ff->xlfd));
	}
	g_list_free(files);
	return g_list_reverse(names);
}
