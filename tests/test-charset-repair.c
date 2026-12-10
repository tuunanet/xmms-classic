#include <glib.h>
#include <string.h>

#include "../libxmms/charset.h"

static void test_repairs_double_encoded_title(void)
{
	const gchar garbled[] = "The world\xc3\xa2\xc2\x80\xc2\x99s #1 for jazz";
	gchar *out;

	out = xmms_charset_repair_double_utf8(garbled);
	g_assert_nonnull(out);
	g_assert_cmpstr(out, ==, "The world\xe2\x80\x99s #1 for jazz");
	g_free(out);
}

static void test_repair_is_idempotent(void)
{
	const gchar garbled[] = "The world\xc3\xa2\xc2\x80\xc2\x99s #1";
	gchar *once, *twice;

	once = xmms_charset_repair_double_utf8(garbled);
	twice = xmms_charset_repair_double_utf8(once);
	g_assert_cmpstr(once, ==, twice);
	g_free(twice);
	g_free(once);
}

static void test_leaves_clean_unicode_untouched(void)
{
	static const gchar *const cases[] = {
		"The world\xe2\x80\x99s #1",
		"electronic \xe2\x80\x93 fridays",
		"caf\xc3\xa9",
		"\xe3\x81\x82\xe3\x81\x84\xe3\x81\x86",
		"plain ascii 1998",
	};
	gchar *out;
	gsize i;

	for (i = 0; i < G_N_ELEMENTS(cases); i++)
	{
		out = xmms_charset_repair_double_utf8(cases[i]);
		g_assert_nonnull(out);
		g_assert_cmpstr(out, ==, cases[i]);
		g_free(out);
	}
}

static void test_leaves_invalid_utf8_untouched(void)
{
	const gchar raw_latin1[] = "caf\xe9";
	gchar *out;

	out = xmms_charset_repair_double_utf8(raw_latin1);
	g_assert_nonnull(out);
	g_assert_cmpstr(out, ==, raw_latin1);
	g_free(out);
}

static void test_handles_null(void)
{
	g_assert_null(xmms_charset_repair_double_utf8(NULL));
}

int main(int argc, char **argv)
{
	g_test_init(&argc, &argv, NULL);
	g_test_add_func("/charset/repairs-double-encoded-title",
	                test_repairs_double_encoded_title);
	g_test_add_func("/charset/repair-is-idempotent",
	                test_repair_is_idempotent);
	g_test_add_func("/charset/leaves-clean-unicode-untouched",
	                test_leaves_clean_unicode_untouched);
	g_test_add_func("/charset/leaves-invalid-utf8-untouched",
	                test_leaves_invalid_utf8_untouched);
	g_test_add_func("/charset/handles-null", test_handles_null);
	return g_test_run();
}
