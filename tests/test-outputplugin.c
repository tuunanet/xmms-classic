#include <glib.h>
#include <glib/gstdio.h>

#include "../xmms/outputplugin.h"

static void test_finds_alsa_from_the_build_tree(void)
{
	gchar *expected;
	gchar *actual;

	expected = g_build_filename(BUILD_PLUGIN_DIR, "Output", "alsa",
				    ".libs", "libALSA.so", NULL);
	actual = output_plugin_find_alsa("Output");

	g_assert_cmpstr(actual, ==, expected);
	g_free(actual);
	g_free(expected);
}

static void test_resolve_default_keeps_an_existing_plugin(void)
{
	gchar *dir = g_dir_make_tmp("xmms-outputplugin-XXXXXX", NULL);
	gchar *path = g_build_filename(dir, "libcustom.so", NULL);
	gchar *actual;
	gchar *expected;

	g_assert_nonnull(dir);
	if (!g_file_set_contents(path, "", 0, NULL))
		g_error("could not create %s", path);

	actual = output_plugin_resolve_default(path, "Output");
	expected = g_strdup(path);

	g_assert_cmpstr(actual, ==, expected);
	g_remove(path);
	g_rmdir(dir);
	g_free(actual);
	g_free(expected);
	g_free(path);
	g_free(dir);
}

static void test_resolve_default_falls_back_to_alsa(void)
{
	gchar *actual = output_plugin_resolve_default("/nonexistent/libOSS.so",
						      "Output");
	gchar *expected = output_plugin_find_alsa("Output");

	g_assert_cmpstr(actual, ==, expected);
	g_free(actual);
	g_free(expected);
}

int main(int argc, char **argv)
{
	g_test_init(&argc, &argv, NULL);
	g_test_add_func("/outputplugin/finds-alsa-from-build-tree",
			test_finds_alsa_from_the_build_tree);
	g_test_add_func("/outputplugin/resolve-default-keeps-existing",
			test_resolve_default_keeps_an_existing_plugin);
	g_test_add_func("/outputplugin/resolve-default-falls-back-to-alsa",
			test_resolve_default_falls_back_to_alsa);

	return g_test_run();
}
