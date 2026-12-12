#include <glib.h>
#include <string.h>

#include "output_core.h"

typedef struct
{
	output_core *core;
	GByteArray *written;
	int process_calls;
	int device_buffer;
	gboolean paused;
} Fixture;

static int fake_write(void *ctx, const void *buf, int len)
{
	Fixture *f = ctx;

	g_byte_array_append(f->written, buf, len);
	return len;
}

static int fake_process(void *ctx, const void *buf, int len)
{
	Fixture *f = ctx;

	f->process_calls++;
	return output_core_play(f->core, buf, len);
}

static int fake_device_buffer_used(void *ctx)
{
	Fixture *f = ctx;

	return f->paused ? 0 : f->device_buffer;
}

static void fake_copy(void *dst, const void *src, int len, void *ctx)
{
	(void)ctx;
	output_core_copy_convert(dst, src, len, FALSE, TRUE, 16);
}

static const OutputCoreOps ops = {
	.write = fake_write,
	.process = fake_process,
	.device_buffer_used = fake_device_buffer_used,
};

static OutputCoreFormat fmt16(int rate, int channels)
{
	OutputCoreFormat f;

	memset(&f, 0, sizeof(f));
	f.xmms = FMT_S16_NE;
	f.frequency = rate;
	f.channels = channels;
	f.bps = rate * channels * 2;
	f.kind = OUTPUT_SAMPLE_S16;
	f.native_endian = TRUE;

	return f;
}

static Fixture *fixture_new(const OutputCoreOps *o)
{
	Fixture *f = g_new0(Fixture, 1);

	f->written = g_byte_array_new();
	f->core = output_core_new(o, f);
	return f;
}

static void fixture_free(Fixture *f)
{
	output_core_stop(f->core);
	output_core_destroy(f->core);
	g_byte_array_free(f->written, TRUE);
	g_free(f);
}

static void test_bytes_per_second(void)
{
	g_assert_cmpint(output_core_bytes_per_second(OUTPUT_SAMPLE_S16,
						     44100, 2), ==, 176400);
	g_assert_cmpint(output_core_bytes_per_second(OUTPUT_SAMPLE_U8,
						     8000, 1), ==, 8000);
}

static void test_written_time(void)
{
	Fixture *f = fixture_new(&ops);
	OutputCoreFormat in = fmt16(44100, 2);
	OutputCoreFormat out = fmt16(44100, 2);
	char data[176400];

	memset(data, 0, sizeof(data));
	output_core_set_formats(f->core, &in, &in, &out);
	output_core_start(f->core, 200000, 1000, 0, 8192, FALSE, FALSE);

	g_assert_cmpint(output_core_written_time(f->core), ==, 0);
	output_core_write(f->core, data, sizeof(data));
	g_assert_cmpint(output_core_written_time(f->core), ==, 1000);

	fixture_free(f);
}

static void test_output_time(void)
{
	Fixture *f = fixture_new(&ops);
	OutputCoreFormat in = fmt16(44100, 2);
	OutputCoreFormat out = fmt16(44100, 2);

	output_core_set_formats(f->core, &in, &in, &out);
	output_core_start(f->core, 4096, 1024, 0, 512, FALSE, FALSE);
	output_core_flush_apply(f->core, 500, 0, FALSE, FALSE);
	output_core_add_output_bytes(f->core, 2 * 176400);
	f->device_buffer = 176400;

	g_assert_cmpint(output_core_output_time(f->core), ==, 1500);

	f->device_buffer = 176400 * 2;
	g_assert_cmpint(output_core_output_time(f->core), ==, 500);

	fixture_free(f);
}

static void test_format_change_accounting(void)
{
	Fixture *f = fixture_new(&ops);
	OutputCoreFormat in = fmt16(44100, 2);
	OutputCoreFormat out = fmt16(44100, 2);

	output_core_set_formats(f->core, &in, &in, &out);
	output_core_start(f->core, 4096, 1024, 0, 512, FALSE, FALSE);
	output_core_add_output_bytes(f->core, 176400);
	output_core_note_format_change(f->core);

	g_assert_cmpint(output_core_output_time_offset(f->core), ==, 1000);
	g_assert_cmpuint(output_core_output_bytes(f->core), ==, 0);

	fixture_free(f);
}

static void test_ring_used_free_and_wrap(void)
{
	Fixture *f = fixture_new(&ops);
	OutputCoreFormat in = fmt16(44100, 2);
	OutputCoreFormat out = fmt16(44100, 2);
	char data[100];
	char *span;
	int len;

	memset(data, 0, sizeof(data));
	output_core_set_formats(f->core, &in, &in, &out);
	output_core_start(f->core, 100, 50, 0, 10, FALSE, FALSE);

	g_assert_cmpint(output_core_used(f->core), ==, 0);
	g_assert_cmpint(output_core_free(f->core), ==, 99);

	output_core_set_prebuffer(f->core, FALSE);
	output_core_write(f->core, data, 60);
	g_assert_cmpint(output_core_used(f->core), ==, 60);
	g_assert_cmpint(output_core_free(f->core), ==, 39);
	g_assert_cmpint(output_core_playing(f->core), ==, TRUE);

	output_core_ring_consume(f->core, 70);
	output_core_ring_write(f->core, data, 60);
	g_assert_cmpint(output_core_used(f->core), ==, 50);

	span = output_core_ring_span(f->core, 50, &len);
	g_assert(span != NULL);
	g_assert_cmpint(len, ==, MIN(50, 100 - 70));

	fixture_free(f);
}

static void test_ring_reserve(void)
{
	Fixture *f = fixture_new(&ops);
	OutputCoreFormat in = fmt16(44100, 2);
	OutputCoreFormat out = fmt16(44100, 2);

	output_core_set_formats(f->core, &in, &in, &out);
	output_core_start(f->core, 100, 50, 10, 10, FALSE, FALSE);
	output_core_set_prebuffer(f->core, FALSE);

	g_assert_cmpint(output_core_free(f->core), ==, 89);

	fixture_free(f);
}

static void test_remove_prebuffer(void)
{
	Fixture *f = fixture_new(&ops);
	OutputCoreFormat in = fmt16(44100, 2);
	OutputCoreFormat out = fmt16(44100, 2);

	output_core_set_formats(f->core, &in, &in, &out);
	output_core_start(f->core, 100, 50, 0, 10, FALSE, FALSE);

	g_assert_true(output_core_is_prebuffering(f->core));
	output_core_free(f->core);
	g_assert_true(output_core_is_prebuffering(f->core));
	output_core_free(f->core);
	g_assert_false(output_core_is_prebuffering(f->core));

	fixture_free(f);
}

static void test_flush(void)
{
	Fixture *f = fixture_new(&ops);
	OutputCoreFormat in = fmt16(44100, 2);
	OutputCoreFormat out = fmt16(44100, 2);
	char data[1000];

	memset(data, 0, sizeof(data));
	output_core_set_formats(f->core, &in, &in, &out);
	output_core_start(f->core, 4096, 1024, 0, 512, FALSE, FALSE);
	output_core_write(f->core, data, sizeof(data));
	output_core_flush_apply(f->core, 500, 500 * 176400 / 1000,
				FALSE, FALSE);

	g_assert_cmpint(output_core_written_time(f->core), ==, 500);
	g_assert_cmpint(output_core_output_time_offset(f->core), ==, 500);
	g_assert_cmpint(output_core_used(f->core), ==, sizeof(data));

	output_core_flush_apply(f->core, 500, 500 * 176400 / 1000,
				TRUE, FALSE);
	g_assert_cmpint(output_core_used(f->core), ==, 0);

	fixture_free(f);
}

static void test_downsample(void)
{
	Fixture *f = fixture_new(&ops);
	OutputCoreFormat in = fmt16(44100, 2);
	OutputCoreFormat effect = fmt16(44100, 2);
	OutputCoreFormat out = fmt16(22050, 2);
	char data[176400 + 8];
	int written;

	memset(data, 0, sizeof(data));
	output_core_set_formats(f->core, &in, &effect, &out);
	output_core_start(f->core, 200000, 0, 0, 8192, FALSE, FALSE);

	written = output_core_play(f->core, data, 176400);
	g_assert_cmpint(written, ==, 88200);
	g_assert_cmpuint(f->written->len, ==, 88200);
	g_assert_cmpuint(output_core_output_bytes(f->core), ==, 88200);

	fixture_free(f);
}

static void test_byte_conversion(void)
{
	guint16 data16[2] = {0x0102, 0x0304};
	guint8 data8[2] = {0x00, 0x80};
	guint8 swapped[4];

	output_core_bswap16(data16, sizeof(data16));
	g_assert_cmphex(data16[0], ==, 0x0201);
	g_assert_cmphex(data16[1], ==, 0x0403);

	output_core_swap_sign(data8, sizeof(data8), 8);
	g_assert_cmphex(data8[0], ==, 0x80);
	g_assert_cmphex(data8[1], ==, 0x00);

	output_core_copy_convert(swapped, data16, 2, TRUE, TRUE, 16);
	g_assert_cmphex(swapped[0], ==, 0x01);
	g_assert_cmphex(swapped[1], ==, 0x02);
}

static void test_realtime_write(void)
{
	Fixture *f = fixture_new(&ops);
	OutputCoreFormat in = fmt16(44100, 2);
	OutputCoreFormat out = fmt16(44100, 2);
	char data[100];

	memset(data, 0, sizeof(data));
	output_core_set_formats(f->core, &in, &in, &out);
	output_core_start(f->core, 4096, 1024, 0, 512, TRUE, FALSE);

	output_core_write(f->core, data, sizeof(data));
	g_assert_cmpint(f->process_calls, ==, 1);
	g_assert_cmpuint(f->written->len, ==, sizeof(data));
	g_assert_cmpint(output_core_used(f->core), ==, 0);

	fixture_free(f);
}

static void test_ring_copy_transform(void)
{
	OutputCoreOps copy_ops = ops;
	Fixture *f;
	OutputCoreFormat in = fmt16(44100, 2);
	OutputCoreFormat out = fmt16(44100, 2);
	char src[4] = {0x01, 0x02, 0x03, 0x04};
	char *span;
	int len;

	copy_ops.copy_to_ring = fake_copy;
	f = fixture_new(&copy_ops);
	output_core_set_formats(f->core, &in, &in, &out);
	output_core_start(f->core, 64, 0, 0, 16, FALSE, FALSE);
	output_core_ring_write(f->core, src, sizeof(src));

	span = output_core_ring_span(f->core, 4, &len);
	g_assert_cmpint(len, ==, 4);
	g_assert_cmphex((guint8)span[0], ==, 0x02);
	g_assert_cmphex((guint8)span[1], ==, 0x01);
	g_assert_cmphex((guint8)span[2], ==, 0x04);
	g_assert_cmphex((guint8)span[3], ==, 0x03);

	fixture_free(f);
}

static void test_ring_copy_wrap(void)
{
	OutputCoreOps copy_ops = ops;
	Fixture *f;
	OutputCoreFormat in = fmt16(44100, 2);
	OutputCoreFormat out = fmt16(44100, 2);
	char zeros[12] = {0};
	char src[6] = {0x10, 0x11, 0x12, 0x13, 0x14, 0x15};
	char *span;
	int len;

	copy_ops.copy_to_ring = fake_copy;
	f = fixture_new(&copy_ops);
	output_core_set_formats(f->core, &in, &in, &out);
	output_core_start(f->core, 16, 0, 0, 16, FALSE, FALSE);
	output_core_ring_write(f->core, zeros, sizeof(zeros));
	output_core_ring_consume(f->core, 10);
	output_core_ring_write(f->core, src, sizeof(src));

	span = output_core_ring_span(f->core, 6, &len);
	g_assert_cmpint(len, ==, 6);
	g_assert_cmphex((guint8)span[2], ==, 0x11);
	g_assert_cmphex((guint8)span[3], ==, 0x10);
	g_assert_cmphex((guint8)span[4], ==, 0x13);
	g_assert_cmphex((guint8)span[5], ==, 0x12);

	output_core_ring_consume(f->core, 6);
	span = output_core_ring_span(f->core, 2, &len);
	g_assert_cmpint(len, ==, 2);
	g_assert_cmphex((guint8)span[0], ==, 0x15);
	g_assert_cmphex((guint8)span[1], ==, 0x14);

	fixture_free(f);
}

int main(int argc, char **argv)
{
	g_test_init(&argc, &argv, NULL);
	g_test_add_func("/output-core/bytes-per-second", test_bytes_per_second);
	g_test_add_func("/output-core/written-time", test_written_time);
	g_test_add_func("/output-core/output-time", test_output_time);
	g_test_add_func("/output-core/format-change-accounting",
			test_format_change_accounting);
	g_test_add_func("/output-core/ring-used-free-and-wrap",
			test_ring_used_free_and_wrap);
	g_test_add_func("/output-core/ring-reserve", test_ring_reserve);
	g_test_add_func("/output-core/remove-pre-buffer", test_remove_prebuffer);
	g_test_add_func("/output-core/flush", test_flush);
	g_test_add_func("/output-core/downsample", test_downsample);
	g_test_add_func("/output-core/byte-conversion", test_byte_conversion);
	g_test_add_func("/output-core/realtime-write", test_realtime_write);
	g_test_add_func("/output-core/ring-copy-transform",
			test_ring_copy_transform);
	g_test_add_func("/output-core/ring-copy-wrap", test_ring_copy_wrap);

	return g_test_run();
}
