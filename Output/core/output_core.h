#ifndef OUTPUT_CORE_H
#define OUTPUT_CORE_H

#include <glib.h>

#include "xmms/plugin.h"

typedef enum
{
	OUTPUT_SAMPLE_S8,
	OUTPUT_SAMPLE_U8,
	OUTPUT_SAMPLE_S16,
	OUTPUT_SAMPLE_U16
} OutputSampleKind;

typedef struct
{
	AFormat xmms;
	int platform_tag;	/* adapter-private; the core never reads it */
	int frequency;
	int channels;
	int bps;
	OutputSampleKind kind;
	gboolean native_endian;
} OutputCoreFormat;

typedef struct output_core output_core;

typedef struct
{
	int (*write)(void *ctx, const void *buf, int len);
	int (*process)(void *ctx, const void *buf, int len);
	int (*set_params)(void *ctx);
	void (*reopen)(void *ctx);
	int (*device_buffer_used)(void *ctx);
	gboolean (*wait_writable)(void *ctx, int timeout_us);
	void (*after_drain)(void *ctx);
	void (*reset)(void *ctx);
	void (*pause_begin)(void *ctx);
	void (*unpause)(void *ctx);
	void (*flush_begin)(void *ctx);
	void (*close_device)(void *ctx);
	void (*copy_to_ring)(void *dst, const void *src, int len, void *ctx);
} OutputCoreOps;

output_core *output_core_new(const OutputCoreOps *ops, void *ctx);
void output_core_destroy(output_core *core);

void output_core_set_formats(output_core *core,
			     const OutputCoreFormat *input,
			     const OutputCoreFormat *effect,
			     const OutputCoreFormat *output);
void output_core_format_set(OutputCoreFormat *fmt, AFormat xmms,
			    int platform_tag, int frequency, int channels,
			    int bps, OutputSampleKind kind,
			    gboolean native_endian);
void output_core_set_written_bps(output_core *core, int bps);

void output_core_start(output_core *core, int buffer_size, int prebuffer_size,
		       int reserve, int chunk_size, gboolean realtime,
		       gboolean start_thread);
void output_core_stop(output_core *core);

int output_core_is_going(output_core *core);
int output_core_bytes_per_second(OutputSampleKind kind, int rate, int channels);

void output_core_write(output_core *core, const void *data, int len);
int output_core_play(output_core *core, const void *data, int len);
void output_core_add_output_bytes(output_core *core, guint64 bytes);

void output_core_pause(output_core *core, short p);
void output_core_flush(output_core *core, int time, gboolean defer,
		       gboolean reset_ring, gboolean reset_prebuffer);
void output_core_flush_apply(output_core *core, int time, guint64 written,
			     gboolean reset_ring, gboolean reset_prebuffer);
gboolean output_core_flush_pending(output_core *core);
int output_core_flush_time(output_core *core);

int output_core_used(output_core *core);
int output_core_free(output_core *core);
int output_core_playing(output_core *core);
int output_core_output_time(output_core *core);
int output_core_written_time(output_core *core);
int output_core_output_time_offset(output_core *core);
guint64 output_core_output_bytes(output_core *core);

void output_core_note_format_change(output_core *core);

int output_core_ring_used(output_core *core);
char *output_core_ring_span(output_core *core, int max, int *span);
void output_core_ring_write(output_core *core, const void *data, int len);
void output_core_ring_consume(output_core *core, int len);
void output_core_prebuffer_tick(output_core *core);
void output_core_set_prebuffer(output_core *core, gboolean prebuffer);
gboolean output_core_is_prebuffering(output_core *core);
gboolean output_core_is_paused(output_core *core);
void output_core_pause_tick(output_core *core);
int output_core_device_buffer_used(output_core *core);
void output_core_rewind(output_core *core, int bytes);

void output_core_bswap16(void *data, int len);
void output_core_swap_sign(void *data, int len, int bits);
void output_core_copy_convert(void *dst, const void *src, int len,
			      gboolean native_endian, gboolean is_signed,
			      int precision);

#endif
