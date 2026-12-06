/*  XMMS - Cross-platform multimedia player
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

/* Behaviour of the equalizer window's preset model: the eq.preset /
 * eq.auto_preset file format, the Winamp EQF import and export, and the
 * slider <-> dB mapping that feeds input_set_eq(). These are the parts of
 * xmms/equalizer.c and xmms/eq_slider.c that do not need a display.
 *
 * The preset functions are static, so the production file is compiled into
 * the test - the same slice pattern tests/test-mpg123-fileinfo.c uses. The
 * UI they call into (draw_widget(), input_set_eq(), the info-text lock) is
 * stubbed below; everything else comes from libxmms's config reader/writer.
 */

#include <string.h>

#include <glib/gstdio.h>

#include "../xmms/equalizer.c"

/* --- the UI the model calls into -------------------------------------- */

Config cfg;			/* main.c owns the real instance */

static gint input_set_eq_calls;
static gint input_set_eq_on;
static gfloat input_set_eq_preamp;
static gfloat input_set_eq_bands[10];

void draw_widget(void *w)
{
}

void input_set_eq(int on, float preamp, float *bands)
{
	gint i;

	input_set_eq_calls++;
	input_set_eq_on = on;
	input_set_eq_preamp = preamp;
	for (i = 0; i < 10; i++)
		input_set_eq_bands[i] = bands[i];
}

void mainwin_lock_info_text(gchar * text)
{
}

void mainwin_release_info_text(void)
{
}

/* --- fixtures ---------------------------------------------------------- */

static gchar *test_home;

static EqSlider *make_slider(gint position)
{
	EqSlider *es;

	es = (EqSlider *) g_malloc0(sizeof (EqSlider));
	es->es_position = position;
	return es;
}

static void free_slider(EqSlider * es)
{
	g_free(es);
}

static void free_presets(GList * list)
{
	GList *node;

	for (node = list; node; node = g_list_next(node))
	{
		EqualizerPreset *preset = (EqualizerPreset *) node->data;

		g_free(preset->name);
		g_free(preset);
	}
	g_list_free(list);
}

/* Puts the window's sliders at a known state: the preamp at the centre
 * (0 dB) and band i at i * 5 pixels, which maps to 20 - i * 4 dB. */
static void place_sliders(void)
{
	gint i;

	equalizerwin_preamp = make_slider(25);
	for (i = 0; i < 10; i++)
		equalizerwin_bands[i] = make_slider(i * 5);
}

static void forget_sliders(void)
{
	gint i;

	free_slider(equalizerwin_preamp);
	equalizerwin_preamp = NULL;
	for (i = 0; i < 10; i++)
	{
		free_slider(equalizerwin_bands[i]);
		equalizerwin_bands[i] = NULL;
	}
}

static gchar *preset_path(const gchar * name)
{
	return g_build_filename(test_home, ".xmms", name, NULL);
}

/* --- slider <-> dB mapping -------------------------------------------- */

static void test_slider_mapping(void)
{
	EqSlider *es;

	/* eqslider_scroll() reports through equalizerwin_eq_changed(), which
	 * reads the window's sliders, so they have to exist first. */
	place_sliders();
	es = make_slider(0);

	eqslider_set_position(es, 20.0f);
	g_assert_cmpint(es->es_position, ==, 0);
	g_assert_cmpfloat(eqslider_get_position(es), ==, 20.0f);

	eqslider_set_position(es, 0.0f);
	g_assert_cmpint(es->es_position, ==, 25);
	g_assert_cmpfloat(eqslider_get_position(es), ==, 0.0f);

	eqslider_set_position(es, -20.0f);
	g_assert_cmpint(es->es_position, ==, 50);
	g_assert_cmpfloat(eqslider_get_position(es), ==, -20.0f);

	/* outside the +/-20 dB range the position clamps, not the value */
	eqslider_set_position(es, 100.0f);
	g_assert_cmpint(es->es_position, ==, 0);
	eqslider_set_position(es, -100.0f);
	g_assert_cmpint(es->es_position, ==, 50);

	/* the dead band around the centre snaps onto the middle pixel, so
	 * small drags cannot park the knob one pixel off centre */
	eqslider_set_position(es, 0.8f);
	g_assert_cmpint(es->es_position, ==, 25);
	eqslider_set_position(es, -0.8f);
	g_assert_cmpint(es->es_position, ==, 25);

	/* one wheel notch is two pixels, clamped at both ends and snapped
	 * through the dead band on the way */
	eqslider_set_position(es, -20.0f);
	eqslider_scroll(es, 1);
	g_assert_cmpint(es->es_position, ==, 50);
	eqslider_set_position(es, 20.0f);
	eqslider_scroll(es, -1);
	g_assert_cmpint(es->es_position, ==, 0);
	eqslider_set_position(es, 0.0f);
	eqslider_scroll(es, -1);
	g_assert_cmpint(es->es_position, ==, 23);

	free_slider(es);
	forget_sliders();
}

/* The window pushes every change through input_set_eq(). */
static void test_eq_changed_calls_input_set_eq(void)
{
	gint i;

	place_sliders();
	cfg.equalizer_active = TRUE;
	input_set_eq_calls = 0;

	equalizerwin_eq_changed();

	g_assert_cmpint(input_set_eq_calls, ==, 1);
	g_assert_cmpint(input_set_eq_on, ==, TRUE);
	g_assert_cmpfloat(input_set_eq_preamp, ==, 0.0f);
	for (i = 0; i < 10; i++)
		g_assert_cmpfloat(input_set_eq_bands[i], ==, 20.0f - i * 4);
	g_assert_cmpfloat(cfg.equalizer_preamp, ==, 0.0f);
	g_assert_cmpfloat(cfg.equalizer_bands[0], ==, 20.0f);
	g_assert_cmpfloat(cfg.equalizer_bands[9], ==, -16.0f);

	/* turning the equalizer off keeps the same values but flags it */
	cfg.equalizer_active = FALSE;
	equalizerwin_eq_changed();
	g_assert_cmpint(input_set_eq_calls, ==, 2);
	g_assert_cmpint(input_set_eq_on, ==, FALSE);

	forget_sliders();
}

/* --- the eq.preset file ------------------------------------------------ */

static void test_preset_save_load_roundtrip(void)
{
	GList *list, *read;
	EqualizerPreset *preset;
	gchar *path, *content;
	gboolean ok;
	gint i;

	place_sliders();

	list = equalizerwin_save_preset(NULL, "Rock", "eq.preset");

	path = preset_path("eq.preset");
	ok = g_file_get_contents(path, &content, NULL, NULL);
	g_assert_true(ok);
	/* The legacy layout, byte for byte: sections in write order, one
	 * blank line after each, floats through "%g". */
	g_assert_cmpstr(content, ==,
			"[Presets]\n"
			"Preset0=Rock\n"
			"\n"
			"[Rock]\n"
			"Preamp=0\n"
			"Band0=20\n"
			"Band1=16\n"
			"Band2=12\n"
			"Band3=8\n"
			"Band4=4\n"
			"Band5=0\n"
			"Band6=-4\n"
			"Band7=-8\n"
			"Band8=-12\n"
			"Band9=-16\n"
			"\n");
	g_free(content);

	/* and the loader reads exactly what the writer produced */
	read = equalizerwin_read_presets("eq.preset");
	g_assert_cmpint(g_list_length(read), ==, 1);
	preset = (EqualizerPreset *) read->data;
	g_assert_cmpstr(preset->name, ==, "Rock");
	g_assert_cmpfloat(preset->preamp, ==, 0.0f);
	for (i = 0; i < 10; i++)
		g_assert_cmpfloat(preset->bands[i], ==, 20.0f - i * 4);

	free_presets(read);
	free_presets(list);
	g_free(path);
	forget_sliders();
}

static void test_preset_delete(void)
{
	GList *list, *read;
	gchar *path, *content;
	gsize length;
	gboolean ok;

	place_sliders();
	list = equalizerwin_save_preset(NULL, "Rock", "eq.preset");

	list = equalizerwin_delete_preset(list, "Rock", "eq.preset");
	g_assert_null(list);

	/* the file is rewritten from the remaining list, which is empty */
	path = preset_path("eq.preset");
	ok = g_file_get_contents(path, &content, &length, NULL);
	g_assert_true(ok);
	g_assert_cmpint(length, ==, 0);
	g_free(content);

	read = equalizerwin_read_presets("eq.preset");
	g_assert_null(read);

	g_free(path);
	forget_sliders();
}

/* "Save to file" writes the current slider positions, not a named preset. */
static void test_write_xmms_preset_file(void)
{
	gchar *path, *content;
	ConfigFile *cfgfile;
	gboolean ok;
	gint i;

	place_sliders();

	path = g_build_filename(test_home, "preset.out", NULL);
	equalizerwin_write_xmms_preset(path);

	ok = g_file_get_contents(path, &content, NULL, NULL);
	g_assert_true(ok);
	g_assert_cmpstr(content, ==,
			"[Equalizer preset]\n"
			"Preamp=0\n"
			"Band0=20\n"
			"Band1=16\n"
			"Band2=12\n"
			"Band3=8\n"
			"Band4=4\n"
			"Band5=0\n"
			"Band6=-4\n"
			"Band7=-8\n"
			"Band8=-12\n"
			"Band9=-16\n"
			"\n");
	g_free(content);

	/* reading it back drives the sliders through the same path the
	 * "Load from file" menu entry uses */
	cfgfile = xmms_cfg_open_file(path);
	g_assert_nonnull(cfgfile);
	equalizerwin_read_xmms_preset(cfgfile);
	xmms_cfg_free(cfgfile);
	for (i = 0; i < 10; i++)
		g_assert_cmpint(equalizerwin_bands[i]->es_position, ==, i * 5);
	g_assert_cmpint(equalizerwin_preamp->es_position, ==, 25);

	g_free(path);
	forget_sliders();
}

/* --- Winamp EQF -------------------------------------------------------- */

static const gchar eqf_header[] = "Winamp EQ library file v1.1\x1a!--";

static void test_winamp_eqf_import(void)
{
	gchar *path;
	gchar buffer[31 + 257 + 11];
	FILE *file;
	GList *list;
	EqualizerPreset *preset;
	gboolean ok;
	gint i;

	memset(buffer, 0, sizeof (buffer));
	memcpy(buffer, eqf_header, 31);
	memcpy(buffer + 31, "Imported", 8);
	/* 32 means 0 dB, 64 means -20 dB in the EQF's 6-bit bands */
	for (i = 0; i < 10; i++)
		buffer[31 + 257 + i] = 32;
	buffer[31 + 257 + 10] = 64;

	path = g_build_filename(test_home, "import.eqf", NULL);
	ok = g_file_set_contents(path, buffer, sizeof (buffer), NULL);
	g_assert_true(ok);

	file = fopen(path, "rb");
	g_assert_nonnull(file);
	list = equalizerwin_import_winamp_eqf(file);
	fclose(file);

	g_assert_cmpint(g_list_length(list), ==, 1);
	preset = (EqualizerPreset *) list->data;
	g_assert_cmpstr(preset->name, ==, "Imported");
	g_assert_cmpfloat(preset->preamp, ==, -20.0f);
	for (i = 0; i < 10; i++)
		g_assert_cmpfloat(preset->bands[i], ==, 0.0f);

	free_presets(list);
	g_remove(path);
	g_free(path);
}

static void test_winamp_eqf_export(void)
{
	static const guchar expect[11] = { 0, 6, 12, 18, 25, 31, 37, 44, 50, 56, 31 };
	gchar *path;
	gchar *content;
	gsize length;
	gboolean ok;
	gint i;

	place_sliders();

	path = g_build_filename(test_home, "export.eqf", NULL);
	equalizerwin_write_winamp_eqf(path);

	ok = g_file_get_contents(path, &content, &length, NULL);
	g_assert_true(ok);
	g_assert_cmpint(length, ==, 31 + 257 + 11);
	g_assert_cmpint(memcmp(content, eqf_header, 31), ==, 0);
	/* the single entry is called "Entry1" in a NUL-padded 257 byte block */
	g_assert_cmpint(memcmp(content + 31, "Entry1", 6), ==, 0);
	for (i = 6; i < 257; i++)
		g_assert_cmpint((guchar) content[31 + i], ==, 0);
	for (i = 0; i < 11; i++)
		g_assert_cmpint((guchar) content[31 + 257 + i], ==, expect[i]);

	g_free(content);
	g_remove(path);
	g_free(path);
	forget_sliders();
}

/* --- main -------------------------------------------------------------- */

static void cleanup_home(void)
{
	gchar *path;
	static const gchar *const files[] = { "eq.preset", "eq.auto_preset",
					      "preset.out", "import.eqf",
					      "export.eqf" };
	gint i;

	for (i = 0; i < (gint) G_N_ELEMENTS(files); i++)
	{
		path = preset_path(files[i]);
		g_remove(path);
		g_free(path);
	}
	path = g_build_filename(test_home, ".xmms", NULL);
	g_rmdir(path);
	g_free(path);
	g_rmdir(test_home);
	g_free(test_home);
	test_home = NULL;
}

int main(int argc, char **argv)
{
	GError *error = NULL;
	gchar *dir;
	int ret;

	/* equalizerwin_write_preset_file() writes into $HOME/.xmms, so the
	 * tests get their own home directory instead of the real one. */
	dir = g_dir_make_tmp("xmms-eq-presets-XXXXXX", &error);
	if (error)
	{
		g_printerr("cannot create temporary home: %s\n", error->message);
		g_error_free(error);
		g_free(dir);
		return 1;
	}
	g_setenv("HOME", dir, TRUE);
	if (g_strcmp0(g_get_home_dir(), dir))
	{
		g_printerr("SKIP: HOME=%s is not the temporary directory\n",
			   g_get_home_dir());
		g_rmdir(dir);
		g_free(dir);
		return 0;
	}
	{
		gchar *xmms_dir = g_build_filename(dir, ".xmms", NULL);

		g_mkdir_with_parents(xmms_dir, 0700);
		g_free(xmms_dir);
	}
	test_home = dir;

	g_test_init(&argc, &argv, NULL);

	g_test_add_func("/equalizer/slider-mapping", test_slider_mapping);
	g_test_add_func("/equalizer/eq-changed-input-set-eq",
			test_eq_changed_calls_input_set_eq);
	g_test_add_func("/equalizer/preset-save-load-roundtrip",
			test_preset_save_load_roundtrip);
	g_test_add_func("/equalizer/preset-delete", test_preset_delete);
	g_test_add_func("/equalizer/write-xmms-preset-file",
			test_write_xmms_preset_file);
	g_test_add_func("/equalizer/winamp-eqf-import", test_winamp_eqf_import);
	g_test_add_func("/equalizer/winamp-eqf-export", test_winamp_eqf_export);

	ret = g_test_run();

	cleanup_home();
	return ret;
}
