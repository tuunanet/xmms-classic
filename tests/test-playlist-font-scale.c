#include "xmms.h"

#include <string.h>

Config cfg;

static gint current_fheight(void)
{
	BitmapFont *font = playlist_list_get_font();

	g_assert_nonnull(font);
	return bitmap_font_ascent(font) + bitmap_font_descent(font) + 1;
}

static void assert_row_pitch(gint doublesize, gint font_scale,
			     gint expect_fheight, gint expect_pitch)
{
	gint fheight;

	cfg.doublesize = doublesize;
	cfg.use_fontsets = FALSE;
	playlist_list_set_font(XMMS_DEFAULT_PLAYLIST_FONT, font_scale);
	fheight = current_fheight();
	g_assert_cmpint(fheight, ==, expect_fheight);
	g_assert_cmpint(fheight * (cfg.doublesize + 1), ==, expect_pitch);
}

static void assert_default_row_pitch(gint doublesize, gint expect_fheight,
				     gint expect_pitch)
{
	assert_row_pitch(doublesize,
			 util_playlist_font_scale_for_skin_scale(doublesize + 1),
			 expect_fheight, expect_pitch);
}

static void test_row_pitch_1x(void)
{
	assert_row_pitch(0, XMMS_DEFAULT_PLAYLIST_FONT_SCALE, 13, 13);
}

static void test_row_pitch_2x(void)
{
	assert_row_pitch(1, XMMS_DEFAULT_PLAYLIST_FONT_SCALE, 21, 42);
}

static void test_row_pitch_3x(void)
{
	assert_row_pitch(2, XMMS_DEFAULT_PLAYLIST_FONT_SCALE, 21, 63);
}

static void test_default_row_pitch_1x(void)
{
	assert_default_row_pitch(0, 13, 13);
}

static void test_default_row_pitch_2x(void)
{
	assert_default_row_pitch(1, 13, 26);
}

static void test_default_row_pitch_3x(void)
{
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
