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

#if defined(__GLIBC__)
#include <malloc.h>
#endif

#include <glib/gstdio.h>

#include "../xmms/eq_presets.h"

static gchar *test_home;

static gboolean allocations_are_perturbed(void)
{
	guchar *probe = g_malloc(sizeof (EqPreset));
	gboolean perturbed = FALSE;
	gsize i;

	for (i = 0; i < sizeof (EqPreset); i++)
		perturbed |= probe[i] != 0;

	g_free(probe);
	return perturbed;
}

static void assert_preset(const EqPreset * preset, const gchar * name,
			  gfloat preamp, const gfloat bands[EQP_BANDS])
{
	gint i;

	g_assert_cmpstr(preset->name, ==, name);
	g_assert_cmpfloat(preset->preamp, ==, preamp);
	for (i = 0; i < EQP_BANDS; i++)
		g_assert_cmpfloat(preset->bands[i], ==, bands[i]);
}

static void test_incomplete_preset_file_neutralizes_missing_fields(void)
{
	EqPresetStore *store;
	const GList *list;
	EqPreset *preset;
	gchar *path;
	gfloat half[EQP_BANDS] = { 6.0f };
	gfloat no_preamp[EQP_BANDS] = { 0.0f, -2.0f };
	gfloat auto_bands[EQP_BANDS] = { 0 };
	gboolean ok;

	auto_bands[9] = 1.0f;

	if (!allocations_are_perturbed())
	{
		g_test_skip("malloc does not honour M_PERTURB");
		return;
	}

	path = g_build_filename(test_home, ".xmms", "eq.preset", NULL);
	ok = g_file_set_contents(path, "[Presets]\nPreset0=Half\n"
				 "Preset1=NoPreamp\n\n[Half]\nPreamp=3\n"
				 "Band0=6\n\n[NoPreamp]\nBand1=-2\n", -1,
				 NULL);
	g_assert_true(ok);
	g_free(path);

	path = g_build_filename(test_home, ".xmms", "eq.auto_preset", NULL);
	ok = g_file_set_contents(path, "[Presets]\nPreset0=Auto\n"
				 "\n[Auto]\nBand9=1\n", -1, NULL);
	g_assert_true(ok);
	g_free(path);

	store = eqp_store_new();
	eqp_store_load(store);

	list = eqp_store_list(store, FALSE);
	g_assert_cmpint(g_list_length((GList *) list), ==, 2);
	preset = list->data;
	assert_preset(preset, "Half", 3.0f, half);
	preset = list->next->data;
	assert_preset(preset, "NoPreamp", 0.0f, no_preamp);

	list = eqp_store_list(store, TRUE);
	g_assert_cmpint(g_list_length((GList *) list), ==, 1);
	preset = list->data;
	assert_preset(preset, "Auto", 0.0f, auto_bands);

	eqp_store_free(store);
}

static void cleanup_home(void)
{
	static const gchar *const files[] = { "eq.preset", "eq.auto_preset" };
	gchar *path;
	gint i;

	for (i = 0; i < (gint) G_N_ELEMENTS(files); i++)
	{
		path = g_build_filename(test_home, ".xmms", files[i], NULL);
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
	gchar *dir, *xmms_dir;
	int ret;

#if defined(__GLIBC__) && defined(M_PERTURB)
	mallopt(M_PERTURB, 0x5a);
#endif

	dir = g_dir_make_tmp("xmms-eq-partial-XXXXXX", &error);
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
	xmms_dir = g_build_filename(dir, ".xmms", NULL);
	g_mkdir_with_parents(xmms_dir, 0700);
	g_free(xmms_dir);
	test_home = dir;

	g_test_init(&argc, &argv, NULL);
	g_test_add_func("/eq-presets/incomplete-file-neutralizes-missing-fields",
			test_incomplete_preset_file_neutralizes_missing_fields);

	ret = g_test_run();

	cleanup_home();
	return ret;
}
