/*
 * Tests for the in-process bitmap font module (xmms-gtk4-nki, ADR-0002).
 *
 * Expected values come from two independent sources of truth:
 *  - fixture BDF: worked examples computed from the BDF spec by hand;
 *  - installed PCF fonts: literals measured against the X server
 *    (XLoadQueryFont / XTextWidth / XDrawString on Xvfb), the same
 *    server the golden baselines were captured from.
 */
#include <glib.h>
#include <gtk/gtk.h>
#include <string.h>
#include <X11/Xlib.h>
#include <X11/Xutil.h>

#include "../xmms/bitmapfont.h"

/* Hand-worked BDF fixture: 6x12 cell, three glyphs with distinct ink. */
static const gchar fixture_bdf[] =
	"STARTFONT 2.1\n"
	"FONT -test-fixed-medium-r-normal--12-110-75-75-c-60-iso10646-1\n"
	"SIZE 12 75 75\n"
	"FONTBOUNDINGBOX 6 12 0 -2\n"
	"STARTPROPERTIES 3\n"
	"FONT_ASCENT 10\n"
	"FONT_DESCENT 2\n"
	"DEFAULT_CHAR 32\n"
	"ENDPROPERTIES\n"
	"CHARS 3\n"
	"STARTCHAR space\n"
	"ENCODING 32\n"
	"SWIDTH 480 0\n"
	"DWIDTH 6 0\n"
	"BBX 1 1 0 0\n"
	"BITMAP\n"
	"00\n"
	"ENDCHAR\n"
	"STARTCHAR A\n"
	"ENCODING 65\n"
	"SWIDTH 480 0\n"
	"DWIDTH 6 0\n"
	"BBX 4 7 1 0\n"
	"BITMAP\n"
	"18\n"
	"24\n"
	"42\n"
	"42\n"
	"7E\n"
	"42\n"
	"42\n"
	"ENDCHAR\n"
	"STARTCHAR B\n"
	"ENCODING 66\n"
	"SWIDTH 480 0\n"
	"DWIDTH 6 0\n"
	"BBX 5 8 0 -1\n"
	"BITMAP\n"
	"70\n"
	"48\n"
	"48\n"
	"70\n"
	"48\n"
	"48\n"
	"70\n"
	"08\n"
	"ENDCHAR\n"
	"ENDFONT\n";

static const gchar fixture_xlfd[] =
	"-test-fixed-medium-r-normal--12-110-75-75-c-60-iso10646-1";

static gchar *fixture_dir;

static void write_fixture(void)
{
	gchar *dir, *path;
	GError *err = NULL;
	gchar *contents;
	gboolean ok;

	dir = g_dir_make_tmp("xmms-bitmapfont-XXXXXX", &err);
	g_assert_no_error(err);
	fixture_dir = dir;

	contents = g_strconcat("1\nfixture.bdf ", fixture_xlfd, "\n", NULL);
	path = g_build_filename(dir, "fonts.dir", NULL);
	ok = g_file_set_contents(path, contents, -1, &err);
	g_free(path);
	g_free(contents);
	g_assert_no_error(err);
	g_assert_true(ok);

	path = g_build_filename(dir, "fixture.bdf", NULL);
	ok = g_file_set_contents(path, fixture_bdf, -1, &err);
	g_free(path);
	g_assert_no_error(err);
	g_assert_true(ok);

	/* The loader prepends XMMS_FONT_PATH to the X11 font
	 * directories, so the fixture is visible to every test. */
	g_setenv("XMMS_FONT_PATH", dir, TRUE);
}

/* ---- fixture BDF: worked examples ---- */

static void test_bdf_metrics(void)
{
	BitmapFont *font = bitmap_font_load(fixture_xlfd);

	g_assert_nonnull(font);
	/* FONT_ASCENT / FONT_DESCENT, also max over the cell metrics. */
	g_assert_cmpint(bitmap_font_ascent(font), ==, 10);
	g_assert_cmpint(bitmap_font_descent(font), ==, 2);
	bitmap_font_free(font);
}

static void test_bdf_widths(void)
{
	BitmapFont *font = bitmap_font_load(fixture_xlfd);

	g_assert_nonnull(font);
	/* Fixed 6px cell: every glyph advances 6. */
	g_assert_cmpint(bitmap_font_text_width(font, "A"), ==, 6);
	g_assert_cmpint(bitmap_font_text_width(font, "AB"), ==, 12);
	g_assert_cmpint(bitmap_font_text_width_bytes(font, "AB", 2), ==, 12);
	g_assert_cmpint(bitmap_font_char_width(font, 'A'), ==, 6);
	bitmap_font_free(font);
}

/* The A glyph, placed from the BDF by hand: cell rows 3..9 hold the
 * ink (cell ascent 10 minus ink ascent 7), columns are the high
 * nibble of each BDF row shifted by BBX xoff=1. */
static const gchar *fixture_a_rows[12] = {
	"......", "......", "......", "....#.",
	"...#..", "..#...", "..#...", "..###.",
	"..#...", "..#...", "......", "......",
};

static void test_bdf_draw_pixels(void)
{
	BitmapFont *font = bitmap_font_load(fixture_xlfd);
	cairo_surface_t *surface;
	cairo_t *cr;
	cairo_status_t st;
	guchar *data;
	int stride, row, col, ink = 0;
	GdkRGBA white = { 1.0, 1.0, 1.0, 1.0 };

	g_assert_nonnull(font);
	surface = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, 6, 12);
	cr = cairo_create(surface);
	cairo_set_source_rgba(cr, 0, 0, 0, 1);
	cairo_paint(cr);
	bitmap_font_draw(cr, font, 0, 10, "A", &white);
	cairo_destroy(cr);
	st = cairo_surface_status(surface);
	g_assert_cmpint(st, ==, CAIRO_STATUS_SUCCESS);
	cairo_surface_flush(surface);
	data = cairo_image_surface_get_data(surface);
	stride = cairo_image_surface_get_stride(surface);
	for (row = 0; row < 12; row++) {
		for (col = 0; col < 6; col++) {
			guint32 px;
			memcpy(&px, data + row * stride + col * 4, 4);
			/* opaque white ink on an opaque black ground:
			 * read the RGB bytes, not the (always set) alpha */
			if ((px & 0xffffff) != 0) {
				ink++;
				g_assert_cmpint(fixture_a_rows[row][col], ==, '#');
			} else {
				g_assert_cmpint(fixture_a_rows[row][col], ==, '.');
			}
		}
	}
	g_assert_cmpint(ink, >, 0);
	cairo_surface_destroy(surface);
	bitmap_font_free(font);
}

/* ---- installed PCF fonts: literals measured against the X server ---- */

#define XLFD_DEFAULT \
	"-misc-fixed-medium-r-semicondensed--12-110-75-75-c-60-iso10646-1"
#define XLFD_DEFAULT_LATIN1 \
	"-misc-fixed-medium-r-semicondensed--12-110-75-75-c-60-iso8859-1"
#define XLFD_HIDPI \
	"-misc-fixed-medium-r-normal--20-200-75-75-c-100-iso10646-1"
#define XLFD_SCALED_90 \
	"-misc-fixed-medium-r-semicondensed--11-99-75-75-c-60-iso8859-1"
#define XLFD_SCALED_25 \
	"-misc-fixed-medium-r-semicondensed--3-28-75-75-c-60-iso8859-1"
#define XLFD_SCALED_24_ISO10646 \
	"-misc-fixed-medium-r-semicondensed--24-220-75-75-c-60-iso10646-1"
#define XLFD_SCALED_24_LATIN1 \
	"-misc-fixed-medium-r-semicondensed--24-220-75-75-c-60-iso8859-1"
/* XMMS_DEFAULT_PLAYLIST_FONT from util.h, without pulling util.h in */
#define XLFD_DEFAULT_FONTSET XLFD_DEFAULT "," XLFD_DEFAULT_LATIN1

static void test_pcf_default_metrics(void)
{
	BitmapFont *font = bitmap_font_load(XLFD_DEFAULT);

	/* XLoadQueryFont/XTextWidth on Xvfb. */
	g_assert_nonnull(font);
	g_assert_cmpint(bitmap_font_ascent(font), ==, 10);
	g_assert_cmpint(bitmap_font_descent(font), ==, 2);
	g_assert_cmpint(bitmap_font_text_width(font, "XMMS GTK2"), ==, 54);
	g_assert_cmpint(bitmap_font_text_width(font, "Ag"), ==, 12);
	bitmap_font_free(font);
}

static void test_pcf_fixed_alias(void)
{
	/* fonts.alias resolves "fixed" to the 13px semicondensed. */
	BitmapFont *font = bitmap_font_load("fixed");

	g_assert_nonnull(font);
	g_assert_cmpint(bitmap_font_ascent(font), ==, 11);
	g_assert_cmpint(bitmap_font_descent(font), ==, 2);
	bitmap_font_free(font);
}

static void test_ladder_90_percent(void)
{
	/* The X server scaled 6x12 down by the point-size ratio:
	 * floor(10 * 99/110) = 9, floor(2 * 99/110) = 1. */
	BitmapFont *font = bitmap_font_load(XLFD_SCALED_90);

	g_assert_nonnull(font);
	g_assert_cmpint(bitmap_font_ascent(font), ==, 9);
	g_assert_cmpint(bitmap_font_descent(font), ==, 1);
	g_assert_cmpint(bitmap_font_text_width(font, "Ag"), ==, 12);
	bitmap_font_free(font);
}

static void test_ladder_25_percent(void)
{
	/* floor(10 * 28/110) = 2, floor(2 * 28/110) = 0. */
	BitmapFont *font = bitmap_font_load(XLFD_SCALED_25);

	g_assert_nonnull(font);
	g_assert_cmpint(bitmap_font_ascent(font), ==, 2);
	g_assert_cmpint(bitmap_font_descent(font), ==, 0);
	bitmap_font_free(font);
}

static void test_ladder_refuses_24px(void)
{
	/* The server refused to scale semicondensed requests past 21px,
	 * which is what routes the 200%/300% default ladder into the
	 * HiDPI snap instead of a 24px bitmap. */
	g_assert_null(bitmap_font_load(XLFD_SCALED_24_ISO10646));
	g_assert_null(bitmap_font_load(XLFD_SCALED_24_LATIN1));
}

static void test_hidpi_snap_font(void)
{
	BitmapFont *font = bitmap_font_load(XLFD_HIDPI);

	g_assert_nonnull(font);
	g_assert_cmpint(bitmap_font_ascent(font), ==, 16);
	g_assert_cmpint(bitmap_font_descent(font), ==, 4);
	g_assert_cmpint(bitmap_font_text_width(font, "Ag"), ==, 20);
	bitmap_font_free(font);
}

static void test_default_fontset_chain(void)
{
	BitmapFont *font = bitmap_font_load(XLFD_DEFAULT_FONTSET);

	/* Both entries resolve; metrics come from the primary, and the
	 * stream-title quote is reachable through the chain. */
	g_assert_nonnull(font);
	g_assert_cmpint(bitmap_font_ascent(font), ==, 10);
	g_assert_cmpint(bitmap_font_text_width(font, "XMMS GTK2"), ==, 54);
	g_assert_cmpint(bitmap_font_char_width(font, 0x2019), >, 0);
	bitmap_font_free(font);
}

static void test_list_contains_default(void)
{
	GList *list = bitmap_font_list();
	GList *l;
	gboolean found = FALSE;

	g_assert_cmpint(g_list_length(list), >, 100);
	for (l = list; l; l = l->next) {
		if (g_ascii_strcasecmp((gchar *) l->data, XLFD_DEFAULT) == 0)
			found = TRUE;
	}
	g_assert_true(found);
	g_list_free_full(list, g_free);
}

static void test_utf8_and_bytes_width_agree(void)
{
	BitmapFont *font = bitmap_font_load(XLFD_DEFAULT);
	const gchar *ascii = "XMMS GTK2";

	g_assert_nonnull(font);
	g_assert_cmpint(bitmap_font_text_width(font, ascii), ==,
			bitmap_font_text_width_bytes(font, ascii,
						      strlen(ascii)));
	bitmap_font_free(font);
}

/*
 * The parity oracle: the module must paint exactly the pixels X
 * painted with the same font - the reference build drew playlist rows
 * through XDrawString, so any placement or bit-order drift here would
 * break byte-identical golden captures.
 */
static void test_x_server_parity(void)
{
	static const gchar *texts[] = { "Ag", "XMMS GTK2", "playlist|1|3:45" };
	Display *dpy;
	BitmapFont *font;
	GdkRGBA white = { 1.0, 1.0, 1.0, 1.0 };
	guint t;

	dpy = XOpenDisplay(NULL);
	if (!dpy) {
		g_test_skip("no X display");
		return;
	}
	font = bitmap_font_load(XLFD_DEFAULT);
	g_assert_nonnull(font);

	for (t = 0; t < G_N_ELEMENTS(texts); t++) {
		const gchar *text = texts[t];
		gint len = strlen(text);
		gint w = bitmap_font_text_width(font, text) + 4;
		gint h = bitmap_font_ascent(font) +
			 bitmap_font_descent(font) + 4;
		XSetWindowAttributes at;
		Window win;
		GC gc;
		XFontStruct *xf;
		XImage *img;
		cairo_surface_t *surf;
		cairo_t *cr;
		guchar *data;
		int stride, x, y;

		xf = XLoadQueryFont(dpy, XLFD_DEFAULT);
		g_assert_nonnull(xf);
		g_assert_cmpint(xf->ascent, ==, bitmap_font_ascent(font));
		g_assert_cmpint(xf->descent, ==, bitmap_font_descent(font));

		at.background_pixel = 0;
		win = XCreateWindow(dpy, RootWindow(dpy, 0), 0, 0, w, h, 0,
				    CopyFromParent, InputOutput,
				    CopyFromParent, CWBackPixel, &at);
		gc = XCreateGC(dpy, win, 0, NULL);
		XMapWindow(dpy, win);
		XSync(dpy, FALSE);
		XSetForeground(dpy, gc, 0xffffff);
		XSetFont(dpy, gc, xf->fid);
		XDrawString(dpy, win, gc, 0, xf->ascent, text, len);
		img = XGetImage(dpy, win, 0, 0, w, h, AllPlanes, ZPixmap);
		g_assert_nonnull(img);

		surf = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, w, h);
		cr = cairo_create(surf);
		cairo_set_source_rgba(cr, 0, 0, 0, 1);
		cairo_paint(cr);
		bitmap_font_draw(cr, font, 0, bitmap_font_ascent(font), text,
				 &white);
		cairo_destroy(cr);
		cairo_surface_flush(surf);
		data = cairo_image_surface_get_data(surf);
		stride = cairo_image_surface_get_stride(surf);

		for (y = 0; y < h; y++) {
			for (x = 0; x < w; x++) {
				guint32 px;
				gboolean mod_ink, x_ink;

				memcpy(&px, data + y * stride + x * 4, 4);
				mod_ink = (px & 0xffffff) != 0;
				x_ink = (XGetPixel(img, x, y) & 0xffffff) != 0;
				if (mod_ink != x_ink) {
					g_error("X parity \"%s\" differs at "
						"(%d,%d): module=%d X=%d",
						text, x, y, mod_ink, x_ink);
				}
			}
		}
		XDestroyImage(img);
		XFreeGC(dpy, gc);
		XDestroyWindow(dpy, win);
		XFreeFont(dpy, xf);
		cairo_surface_destroy(surf);
	}
	XCloseDisplay(dpy);
	bitmap_font_free(font);
}

int main(int argc, char **argv)
{
	write_fixture();
	g_test_init(&argc, &argv, NULL);
	g_log_set_always_fatal(G_LOG_LEVEL_ERROR | G_LOG_LEVEL_CRITICAL |
			       G_LOG_LEVEL_WARNING);
	g_test_add_func("/bitmapfont/bdf-metrics", test_bdf_metrics);
	g_test_add_func("/bitmapfont/bdf-widths", test_bdf_widths);
	g_test_add_func("/bitmapfont/bdf-draw-pixels", test_bdf_draw_pixels);
	g_test_add_func("/bitmapfont/pcf-default-metrics",
			test_pcf_default_metrics);
	g_test_add_func("/bitmapfont/pcf-fixed-alias", test_pcf_fixed_alias);
	g_test_add_func("/bitmapfont/ladder-90-percent",
			test_ladder_90_percent);
	g_test_add_func("/bitmapfont/ladder-25-percent",
			test_ladder_25_percent);
	g_test_add_func("/bitmapfont/ladder-refuses-24px",
			test_ladder_refuses_24px);
	g_test_add_func("/bitmapfont/hidpi-snap-font", test_hidpi_snap_font);
	g_test_add_func("/bitmapfont/default-fontset-chain",
			test_default_fontset_chain);
	g_test_add_func("/bitmapfont/list-contains-default",
			test_list_contains_default);
	g_test_add_func("/bitmapfont/utf8-and-bytes-width-agree",
			test_utf8_and_bytes_width_agree);
	g_test_add_func("/bitmapfont/x-server-parity", test_x_server_parity);
	return g_test_run();
}
