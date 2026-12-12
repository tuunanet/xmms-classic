/*  XMMS - Cross-platform multimedia player
 *  Copyright (C) 1998-2003  Peter Alm, Mikael Alm, Olle Hallnas,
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
#include <string.h>

#include "output_core_internal.h"

static void ring_copy(output_core *core, void *dst, const void *src, int len)
{
	if (core->ops->copy_to_ring)
		core->ops->copy_to_ring(dst, src, len, core->ctx);
	else
		memcpy(dst, src, len);
}

static int ring_used(output_core *core)
{
	if (core->wr_index >= core->rd_index)
		return core->wr_index - core->rd_index;
	return core->buffer_size - (core->rd_index - core->wr_index);
}

static void *output_core_loop(void *arg)
{
	output_core *core = arg;
	int length, cnt;

	while (core->going)
	{
		if (ring_used(core) > core->prebuffer_size)
			core->prebuffer = FALSE;

		if (ring_used(core) > 0 && !core->paused && !core->prebuffer)
		{
			if (!core->ops->wait_writable ||
			    core->ops->wait_writable(core->ctx, 10000))
			{
				length = MIN(core->chunk_size, ring_used(core));
				while (length > 0)
				{
					cnt = MIN(length,
						  core->buffer_size - core->rd_index);
					core->ops->process(core->ctx,
							   core->buffer + core->rd_index,
							   cnt);
					core->rd_index = (core->rd_index + cnt) %
							 core->buffer_size;
					length -= cnt;
				}
				if (!ring_used(core) && core->ops->after_drain)
					core->ops->after_drain(core->ctx);
			}
		}
		else
			g_usleep(10000);

		if (core->ops->device_buffer_used)
			core->device_buffer_used =
				core->ops->device_buffer_used(core->ctx);

		output_core_pause_tick(core);

		if (core->flush != -1)
		{
			output_core_flush_apply(core, core->flush,
						(guint64)core->flush *
						core->input.bps / 1000,
						core->flush_reset_ring,
						core->flush_reset_prebuffer);
		}
	}

	return NULL;
}

output_core *output_core_new(const OutputCoreOps *ops, void *ctx)
{
	output_core *core;

	core = g_malloc0(sizeof(*core));
	core->ops = ops;
	core->ctx = ctx;
	core->flush = -1;

	return core;
}

void output_core_destroy(output_core *core)
{
	if (!core)
		return;

	g_free(core->buffer);
	g_free(core->resample_buffer);
	g_free(core);
}

void output_core_set_formats(output_core *core,
			     const OutputCoreFormat *input,
			     const OutputCoreFormat *effect,
			     const OutputCoreFormat *output)
{
	core->input = *input;
	core->effect = *effect;
	core->output = *output;
	core->written_bps = effect->bps;
}

void output_core_set_written_bps(output_core *core, int bps)
{
	core->written_bps = bps;
}

void output_core_format_set(OutputCoreFormat *fmt, AFormat xmms,
			    int platform_tag, int frequency, int channels,
			    int bps, OutputSampleKind kind,
			    gboolean native_endian)
{
	fmt->xmms = xmms;
	fmt->platform_tag = platform_tag;
	fmt->frequency = frequency;
	fmt->channels = channels;
	fmt->bps = bps;
	fmt->kind = kind;
	fmt->native_endian = native_endian;
}

void output_core_start(output_core *core, int buffer_size, int prebuffer_size,
		       int reserve, int chunk_size, gboolean realtime,
		       gboolean start_thread)
{
	g_free(core->buffer);

	core->buffer_size = buffer_size;
	core->prebuffer_size = prebuffer_size;
	core->reserve = reserve;
	core->chunk_size = chunk_size;
	core->realtime = realtime;
	core->buffer = g_malloc0(buffer_size);

	core->rd_index = 0;
	core->wr_index = 0;
	core->device_buffer_used = 0;
	core->output_time_offset = 0;
	core->written = 0;
	core->output_bytes = 0;
	core->going = TRUE;
	core->prebuffer = TRUE;
	core->paused = FALSE;
	core->do_pause = FALSE;
	core->unpause = FALSE;
	core->remove_prebuffer = FALSE;
	core->flush = -1;
	core->thread_started = FALSE;

	if (start_thread)
	{
		core->thread_started = TRUE;
		pthread_create(&core->thread, NULL, output_core_loop, core);
	}
}

void output_core_stop(output_core *core)
{
	if (!core->going)
		return;

	core->going = FALSE;
	if (core->thread_started)
	{
		pthread_join(core->thread, NULL);
		core->thread_started = FALSE;
	}
	if (core->ops->close_device)
		core->ops->close_device(core->ctx);
	core->rd_index = 0;
	core->wr_index = 0;
}

int output_core_is_going(output_core *core)
{
	return core->going;
}

int output_core_bytes_per_second(OutputSampleKind kind, int rate, int channels)
{
	int bytes = 1;

	if (kind == OUTPUT_SAMPLE_S16 || kind == OUTPUT_SAMPLE_U16)
		bytes = 2;

	return rate * channels * bytes;
}

void output_core_ring_write(output_core *core, const void *data, int len)
{
	const char *src = data;
	int cnt, off = 0;

	while (len > 0)
	{
		cnt = MIN(len, core->buffer_size - core->wr_index);
		ring_copy(core, core->buffer + core->wr_index, src + off, cnt);
		core->wr_index = (core->wr_index + cnt) % core->buffer_size;
		len -= cnt;
		off += cnt;
	}
}

void output_core_add_output_bytes(output_core *core, guint64 bytes)
{
	core->output_bytes += bytes;
}

void output_core_write(output_core *core, const void *data, int len)
{
	if (core->realtime)
	{
		if (core->paused)
			return;
		core->ops->process(core->ctx, data, len);
		core->written += len;
		return;
	}

	core->remove_prebuffer = FALSE;
	core->written += len;
	output_core_ring_write(core, data, len);
}

int output_core_device_write(output_core *core, const void *data, int len)
{
	if (!core->ops->write)
		return 0;

	return core->ops->write(core->ctx, data, len);
}

int output_core_play(output_core *core, const void *data, int len)
{
	int written;

	if (core->effect.frequency == core->output.frequency)
		written = output_core_device_write(core, data, len);
	else
		written = output_core_downsample(core, (gpointer)data, len,
						 core->effect.frequency,
						 core->output.frequency);

	core->output_bytes += written;
	return written;
}

void output_core_note_format_change(output_core *core)
{
	if (core->output.bps)
		core->output_time_offset +=
			(core->output_bytes * 1000) / core->output.bps;
	core->output_bytes = 0;
}

int output_core_used(output_core *core)
{
	if (core->realtime)
		return 0;
	return ring_used(core);
}

int output_core_ring_used(output_core *core)
{
	return ring_used(core);
}

int output_core_free(output_core *core)
{
	if (core->realtime)
		return core->paused ? 0 : 1000000;

	if (core->remove_prebuffer && core->prebuffer)
	{
		core->prebuffer = FALSE;
		core->remove_prebuffer = FALSE;
	}
	if (core->prebuffer)
		core->remove_prebuffer = TRUE;

	if (core->rd_index > core->wr_index)
		return (core->rd_index - core->wr_index) -
			core->reserve - 1;
	return (core->buffer_size - (core->wr_index - core->rd_index)) -
		core->reserve - 1;
}

int output_core_playing(output_core *core)
{
	if (!core->going)
		return 0;
	if (core->ops->device_buffer_used)
		core->device_buffer_used =
			core->ops->device_buffer_used(core->ctx);
	if (!ring_used(core) &&
	    (core->device_buffer_used - (3 * core->chunk_size)) <= 0)
		return FALSE;

	return TRUE;
}

int output_core_output_time(output_core *core)
{
	guint64 bytes;

	if (!core->going)
		return 0;

	if (core->ops->device_buffer_used)
		core->device_buffer_used =
			core->ops->device_buffer_used(core->ctx);
	bytes = core->output_bytes < (guint64)core->device_buffer_used ?
		0 : core->output_bytes - core->device_buffer_used;

	return core->output_time_offset +
		((bytes * 1000) / core->output.bps);
}

int output_core_written_time(output_core *core)
{
	if (!core->going)
		return 0;
	return (core->written * 1000) / core->written_bps;
}

int output_core_output_time_offset(output_core *core)
{
	return core->output_time_offset;
}

guint64 output_core_output_bytes(output_core *core)
{
	return core->output_bytes;
}

void output_core_pause(output_core *core, short p)
{
	if (!core->realtime)
	{
		if (p == TRUE)
			core->do_pause = TRUE;
		else
			core->unpause = TRUE;
	}
	else
		core->paused = p;
}

void output_core_pause_tick(output_core *core)
{
	if (core->do_pause && !core->paused)
	{
		core->do_pause = FALSE;
		core->paused = TRUE;
		if (core->ops->pause_begin)
			core->ops->pause_begin(core->ctx);
	}
	else if (core->unpause && core->paused)
	{
		core->unpause = FALSE;
		if (core->ops->unpause)
			core->ops->unpause(core->ctx);
		core->paused = FALSE;
	}
}

void output_core_flush_apply(output_core *core, int time, guint64 written,
			     gboolean reset_ring, gboolean reset_prebuffer)
{
	if (core->ops->flush_begin)
		core->ops->flush_begin(core->ctx);

	core->output_time_offset = time;
	core->written = written;
	core->output_bytes = 0;
	if (reset_ring)
		core->rd_index = core->wr_index = 0;
	if (reset_prebuffer)
		core->prebuffer = TRUE;
	core->flush = -1;
}

void output_core_flush(output_core *core, int time, gboolean defer,
		       gboolean reset_ring, gboolean reset_prebuffer)
{
	if (!defer)
	{
		output_core_flush_apply(core, time,
					(guint64)time * core->input.bps / 1000,
					reset_ring, reset_prebuffer);
		return;
	}

	core->flush = time;
	core->flush_reset_ring = reset_ring;
	core->flush_reset_prebuffer = reset_prebuffer;
}

gboolean output_core_flush_pending(output_core *core)
{
	return core->flush != -1;
}

int output_core_flush_time(output_core *core)
{
	return core->flush;
}

char *output_core_ring_span(output_core *core, int max, int *span)
{
	int used = ring_used(core);

	if (used <= 0)
	{
		*span = 0;
		return core->buffer + core->rd_index;
	}

	*span = MIN(max, MIN(used, core->buffer_size - core->rd_index));
	return core->buffer + core->rd_index;
}

void output_core_ring_consume(output_core *core, int len)
{
	core->rd_index = (core->rd_index + len) % core->buffer_size;
}

void output_core_prebuffer_tick(output_core *core)
{
	if (ring_used(core) > core->prebuffer_size)
		core->prebuffer = FALSE;
}

void output_core_set_prebuffer(output_core *core, gboolean prebuffer)
{
	core->prebuffer = prebuffer;
}

gboolean output_core_is_prebuffering(output_core *core)
{
	return core->prebuffer;
}

gboolean output_core_is_paused(output_core *core)
{
	return core->paused;
}

int output_core_device_buffer_used(output_core *core)
{
	return core->device_buffer_used;
}

void output_core_rewind(output_core *core, int bytes)
{
	core->rd_index -= bytes;
	while (core->rd_index < 0)
		core->rd_index += core->buffer_size;
	core->output_bytes -= bytes;
}
