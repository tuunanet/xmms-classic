/* Pins the playlist row scale behaviour at playlist_list.c:553
 * (xmms-gtk4-trq).
 *
 * playlist_list_set_font() computes the font-ladder percentage as
 *   percent = playlist_font_scale * PLAYLIST_SCALE
 * and the window paints its 1x composition surface at PLAYLIST_SCALE
 * (widget_surface_paint(cr, playlistwin_bg, cfg.doublesize + 1)), so
 * the skin scale is applied to row text twice: once to the font and
 * once to the composed rectangle.  The frozen gtk2-reference does the
 * same (its playlist_list.c:553 is the same multiplication and its
 * draw_playlist_window() pixel-replicates every widget rect), so this
 * port preserves the double-scaling rather than fixing it - fixing it
 * would break pixel parity at 2x/3x with a non-empty playlist.
 *
 * Expected values are measured from the reference itself, not derived
 * from the implementation: xmms-gtk2-reference/xmms/xmms was run on
 * Xvfb with a 14-entry playlist at skin_scale 1.0/2.0/3.0, the
 * "XMMS Playlist" window was read with XGetImage, and the vertical
 * pitch between text rows in the list rect (12,20 244x174 at 1x) was
 * measured from the non-background scanlines:
 *
 *   scale 1x: row pitch  13 px  (6x12 font, fheight 13, no replication)
 *   scale 2x: row pitch  42 px  (10x20 snap, fheight 21, x2 replication)
 *   scale 3x: row pitch  63 px  (10x20 snap, fheight 21, x3 replication)
 *
 * The font half of that double-scaling is what this test pins: the
 * loaded font's fheight must be 13/21/21 so that fheight * scale
 * reproduces the measured pitches.  The rectangle half (the paint
 * scale) is pinned by tests/test-golden-parity, whose 2x/3x baselines
 * are the reference's pixel-replicated chrome.
 *
 * At an explicit playlist_font_scale of 100 the ladder receives 200
 * and 300 percent at 2x/3x; bitmap XLFDs cannot upscale, so
 * util_font_snap_default() falls through to the 10x20 HiDPI font
 * (ascent 17, descent 3 -> fheight 21) exactly as the X server path
 * in the reference did. That is the ladder a user who writes 100 gets,
 * and the 1x/2x/3x cases pin it.
 *
 * A first launch no longer writes 100. read_config() finds no
 * playlist_font_scale, so main() seeds
 * util_playlist_font_scale_for_skin_scale(), which holds the ladder
 * percent in [100,104] where the 6x12 default renders its own bitmaps
 * and lets the paint scale do the enlarging: 100/50/34 for 1x/2x/3x,
 * fheight 13 at every scale, row pitch 13/26/39 against the reference's
 * 13/42/63. The default-* cases pin that. The divergence from the
 * reference at 2x and 3x is deliberate and recorded in CHANGELOG.md;
 * test-golden-parity is unaffected because it seeds an empty playlist.
 */
#include "xmms.h"

#include <string.h>

/* The global playlist_list_set_font() reads cfg.doublesize through
 * PLAYLIST_SCALE; util.c and bitmapfont.c reference cfg too (gc-sections
 * drops the rest). */
Config cfg;

/* Row height in the 1x composition: font ascent + descent + 1. */
static gint current_fheight(void)
{
	BitmapFont *font = playlist_list_get_font();

	g_assert_nonnull(font);
	return bitmap_font_ascent(font) + bitmap_font_descent(font) + 1;
}

/* One skin scale with one playlist_font_scale: cfg.doublesize is
 * 0/1/2 for 1x/2x/3x. */
static void assert_row_pitch(gint doublesize, gint font_scale,
			     gint expect_fheight, gint expect_pitch)
{
	gint fheight;

	cfg.doublesize = doublesize;
	cfg.use_fontsets = FALSE;
	playlist_list_set_font(XMMS_DEFAULT_PLAYLIST_FONT, font_scale);
	fheight = current_fheight();
	g_assert_cmpint(fheight, ==, expect_fheight);
	/* On-screen pitch = fheight in the 1x surface * paint scale. */
	g_assert_cmpint(fheight * (cfg.doublesize + 1), ==, expect_pitch);
}

/* The first launch's value for this skin scale. */
static void assert_default_row_pitch(gint doublesize, gint expect_fheight,
				     gint expect_pitch)
{
	assert_row_pitch(doublesize,
			 util_playlist_font_scale_for_skin_scale(doublesize + 1),
			 expect_fheight, expect_pitch);
}

static void test_row_pitch_1x(void)
{
	/* Reference: 13 px pitch, default 6x12 (10+2+1). */
	assert_row_pitch(0, XMMS_DEFAULT_PLAYLIST_FONT_SCALE, 13, 13);
}

static void test_row_pitch_2x(void)
{
	/* Reference: 42 px pitch = 10x20 snap (17+3+1=21) x 2. */
	assert_row_pitch(1, XMMS_DEFAULT_PLAYLIST_FONT_SCALE, 21, 42);
}

static void test_row_pitch_3x(void)
{
	/* Reference: 63 px pitch = 10x20 snap x 3. */
	assert_row_pitch(2, XMMS_DEFAULT_PLAYLIST_FONT_SCALE, 21, 63);
}

static void test_default_row_pitch_1x(void)
{
	/* scale 1 -> playlist_font_scale 100, native 6x12. */
	assert_default_row_pitch(0, 13, 13);
}

static void test_default_row_pitch_2x(void)
{
	/* scale 2 -> playlist_font_scale 50, percent 100, native 6x12. */
	assert_default_row_pitch(1, 13, 26);
}

static void test_default_row_pitch_3x(void)
{
	/* scale 3 -> playlist_font_scale 34, percent 102, native 6x12. */
	assert_default_row_pitch(2, 13, 39);
}

int main(int argc, char **argv)
{
	g_test_init(&argc, &argv, NULL);

	g_test_add_func("/playlist-font-scale/1x", test_row_pitch_1x);
	g_test_add_func("/playlist-font-scale/2x", test_row_pitch_2x);
	g_test_add_func("/playlist-font-scale/3x", test_row_pitch_3x);
	g_test_add_func("/playlist-font-scale/default-1x",
			test_default_row_pitch_1x);
	g_test_add_func("/playlist-font-scale/default-2x",
			test_default_row_pitch_2x);
	g_test_add_func("/playlist-font-scale/default-3x",
			test_default_row_pitch_3x);

	return g_test_run();
}
