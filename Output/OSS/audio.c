/*  XMMS - Cross-platform multimedia player
 *  Copyright (C) 1998-2003  Peter Alm, Mikael Alm, Olle Hallnas,
 *                           Thomas Nilsson and 4Front Technologies
 *  Copyright (C) 1999-2005  Haavard Kvaalen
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
#include "OSS.h"
#include "libxmms/util.h"
#include "format.h"
#include "output_core.h"
#include <errno.h>

#define NFRAGS		32

static gint fd = -1;
static gboolean realtime, select_works;
static gint fragsize, device_buffer_size, blk_size;
static gchar *device_name;

static int (*oss_convert_func)(void **data, int length);
static int (*oss_stereo_convert_func)(void **data, int length, int fmt);

static output_core *core;

struct format_info {
	union {
		AFormat xmms;
		int oss;
	} format;
	int frequency;
	int channels;
	int bps;
};

static struct format_info input;
static struct format_info effect;
static struct format_info output;

static int oss_calc_device_buffer_used(output_core *core)
{
	audio_buf_info buf_info;

	if (output_core_is_paused(core))
		return 0;
	if (!ioctl(fd, SNDCTL_DSP_GETOSPACE, &buf_info))
		return (buf_info.fragstotal * buf_info.fragsize) - buf_info.bytes;
	return 0;
}

static OutputSampleKind oss_sample_kind(int oss_fmt)
{
	switch (oss_fmt)
	{
		case AFMT_U8:
			return OUTPUT_SAMPLE_U8;
		case AFMT_S8:
			return OUTPUT_SAMPLE_S8;
		case AFMT_U16_BE:
		case AFMT_U16_LE:
			return OUTPUT_SAMPLE_U16;
		default:
			return OUTPUT_SAMPLE_S16;
	}
}

static gboolean oss_native_endian(int oss_fmt)
{
	switch (oss_fmt)
	{
		case AFMT_U16_LE:
		case AFMT_S16_LE:
			return !IS_BIG_ENDIAN;
		case AFMT_U16_BE:
		case AFMT_S16_BE:
			return IS_BIG_ENDIAN;
		default:
			return TRUE;
	}
}


static void oss_update_core_formats(void)
{
	OutputCoreFormat in, eff, out;
	int in_tag = oss_format_from_xmms(input.format.xmms);
	int eff_tag = oss_format_from_xmms(effect.format.xmms);

	output_core_format_set(&in, input.format.xmms, in_tag,
			       input.frequency, input.channels, input.bps,
			       oss_sample_kind(in_tag), oss_native_endian(in_tag));
	output_core_format_set(&eff, effect.format.xmms, eff_tag,
			       effect.frequency, effect.channels, effect.bps,
			       oss_sample_kind(eff_tag), oss_native_endian(eff_tag));
	output_core_format_set(&out, effect.format.xmms, output.format.oss,
			       output.frequency, output.channels, output.bps,
			       oss_sample_kind(output.format.oss),
			       oss_native_endian(output.format.oss));

	output_core_set_formats(core, &in, &eff, &out);
}
void oss_set_audio_params(void)
{
	int frag, stereo, ret;
	struct timeval tv;
	fd_set set;

	ioctl(fd, SNDCTL_DSP_RESET, 0);
	frag = (NFRAGS << 16) | fragsize;
	ioctl(fd, SNDCTL_DSP_SETFRAGMENT, &frag);
	ioctl(fd, SNDCTL_DSP_SETFMT, &output.format.oss);
	if (ioctl(fd, SNDCTL_DSP_SETFMT, &output.format.oss) == -1)
		g_warning("SNDCTL_DSP_SETFMT ioctl failed: %s",
			  strerror(errno));

	stereo = output.channels - 1;
	ioctl(fd, SNDCTL_DSP_STEREO, &stereo);
	output.channels = stereo + 1;

	oss_stereo_convert_func = oss_get_stereo_convert_func(output.channels,
							      effect.channels);

	if (ioctl(fd, SNDCTL_DSP_SPEED, &output.frequency) == -1)
		g_warning("SNDCTL_DSP_SPEED ioctl failed: %s", strerror(errno));

	output.bps = oss_format_bps(output.format.oss, output.frequency,
				      output.channels);

	if (ioctl(fd, SNDCTL_DSP_GETBLKSIZE, &blk_size) == -1)
		blk_size = 1L << fragsize;

	oss_convert_func =
		oss_get_convert_func(output.format.oss,
				     oss_format_from_xmms(effect.format.xmms));

	tv.tv_sec = 0;
	tv.tv_usec = 50000;
	FD_ZERO(&set);
	FD_SET(fd, &set);
	ret = select(fd + 1, NULL, &set, NULL, &tv);
	select_works = ret > 0;

	if (core)
		oss_update_core_formats();
}

static void oss_setup_format(AFormat fmt, int rate, int nch)
{
	effect.format.xmms = fmt;
	effect.frequency = rate;
	effect.channels = nch;
	effect.bps = oss_format_bps(oss_format_from_xmms(fmt), rate, nch);

	output.format.oss = oss_format_from_xmms(fmt);
	output.frequency = rate;
	output.channels = nch;

	fragsize = 0;
	while ((1L << fragsize) < effect.bps / 25)
		fragsize++;
	fragsize--;

	device_buffer_size = ((1L << fragsize) * (NFRAGS + 1));

	oss_set_audio_params();
}

gint oss_get_written_time(void)
{
	if (!core)
		return 0;
	return output_core_written_time(core);
}

gint oss_get_output_time(void)
{
	if (!core)
		return 0;
	return output_core_output_time(core);
}

gint oss_playing(void)
{
	if (!core)
		return 0;
	return output_core_playing(core);
}

gint oss_free(void)
{
	if (!core)
		return 0;
	return output_core_free(core);
}

static int oss_write_device(void *ctx, const void *buf, int len)
{
	ssize_t done = 0;

	(void)ctx;
	do {
		ssize_t n = write(fd, (const char *)buf + done, len - done);
		if (n == -1)
		{
			if (errno == EINTR)
				continue;
			else
				break;
		}
		done += n;
	} while (len > done);

	return done;
}

static int oss_process(void *ctx, const void *data_in, int length)
{
	audio_buf_info abuf_info;
	AFormat new_format;
	int new_frequency, new_channels;
	gpointer data = (gpointer)data_in;
	EffectPlugin *ep;

	(void)ctx;

	new_format = input.format.xmms;
	new_frequency = input.frequency;
	new_channels = input.channels;

	ep = get_current_effect_plugin();
	if (effects_enabled() && ep && ep->query_format)
		ep->query_format(&new_format, &new_frequency, &new_channels);

	if (new_format != effect.format.xmms ||
	    new_frequency != effect.frequency ||
	    new_channels != effect.channels)
	{
		output_core_note_format_change(core);
#ifndef __FreeBSD__
		close(fd);
		fd = open(device_name, O_WRONLY);
#endif
		oss_setup_format(new_format, new_frequency, new_channels);
	}
	if (effects_enabled() && ep && ep->mod_samples)
		length = ep->mod_samples(&data, length,
					 input.format.xmms,
					 input.frequency,
					 input.channels);
	if (realtime && !ioctl(fd, SNDCTL_DSP_GETOSPACE, &abuf_info))
	{
		while (abuf_info.bytes < length)
		{
			xmms_usleep(10000);
			if (ioctl(fd, SNDCTL_DSP_GETOSPACE, &abuf_info))
				break;
		}
	}

	if (oss_convert_func != NULL)
		length = oss_convert_func(&data, length);

	if (oss_stereo_convert_func != NULL)
		length = oss_stereo_convert_func(&data, length,
						 output.format.oss);

	return output_core_play(core, data, length);
}

void oss_write(gpointer ptr, int length)
{
	if (core)
		output_core_write(core, ptr, length);
}

static void oss_close_device(void *ctx)
{
	(void)ctx;

	if (fd >= 0)
	{
		ioctl(fd, SNDCTL_DSP_RESET, 0);
		close(fd);
		fd = -1;
	}
	g_free(device_name);
	device_name = NULL;
	oss_free_convert_buffer();
}

static void oss_reset(void *ctx)
{
	(void)ctx;
	ioctl(fd, SNDCTL_DSP_RESET, 0);
}

static void oss_pause_begin(void *ctx)
{
	oss_reset(ctx);
}

static void oss_unpause(void *ctx)
{
	(void)ctx;
#ifndef __FreeBSD__
	close(fd);
	fd = open(device_name, O_WRONLY);
#endif
	oss_set_audio_params();
}

static void oss_flush_begin(void *ctx)
{
	oss_reset(ctx);
#ifndef __FreeBSD__
	close(fd);
	fd = open(device_name, O_WRONLY);
#endif
	oss_set_audio_params();
}

static gboolean oss_wait_writable(void *ctx, int timeout_us)
{
	fd_set set;
	struct timeval tv;

	(void)ctx;

	if (!select_works)
		return TRUE;

	tv.tv_sec = 0;
	tv.tv_usec = timeout_us;
	FD_ZERO(&set);
	FD_SET(fd, &set);
	return select(fd + 1, NULL, &set, NULL, &tv) > 0;
}

static void oss_after_drain(void *ctx)
{
	(void)ctx;
	ioctl(fd, SNDCTL_DSP_POST, 0);
}

static int oss_device_buffer_used(void *ctx)
{
	(void)ctx;
	return oss_calc_device_buffer_used(core);
}

static const OutputCoreOps oss_ops = {
	.write = oss_write_device,
	.process = oss_process,
	.device_buffer_used = oss_device_buffer_used,
	.wait_writable = oss_wait_writable,
	.after_drain = oss_after_drain,
	.reset = oss_reset,
	.pause_begin = oss_pause_begin,
	.unpause = oss_unpause,
	.flush_begin = oss_flush_begin,
	.close_device = oss_close_device,
};

void oss_close(void)
{
	if (!core)
		return;
	output_core_stop(core);
	output_core_destroy(core);
	core = NULL;
}

void oss_flush(gint time)
{
	if (!core)
		return;

	if (!realtime)
	{
		output_core_flush(core, time, TRUE, TRUE, TRUE);
		while (output_core_flush_pending(core))
			xmms_usleep(10000);
	}
	else
		output_core_flush(core, time, FALSE, TRUE, FALSE);
}

void oss_pause(short p)
{
	if (core)
		output_core_pause(core, p);
}

gint oss_open(AFormat fmt, gint rate, gint nch)
{
	gint buffer_size, prebuffer_size;

	if (oss_cfg.use_alt_audio_device && oss_cfg.alt_audio_device)
		device_name = g_strdup(oss_cfg.alt_audio_device);
	else
	{
		if (oss_cfg.audio_device > 0)
			device_name = g_strdup_printf("%s%d", DEV_DSP, oss_cfg.audio_device);
		else
			device_name = g_strdup(DEV_DSP);
	}
	fd = open(device_name, O_WRONLY);
	if (fd == -1)
	{
		g_warning("oss_open(): Failed to open audio device (%s): %s",
			  device_name, strerror(errno));
		g_free(device_name);
		device_name = NULL;
		return 0;
	}

	if (!core)
		core = output_core_new(&oss_ops, NULL);

	input.format.xmms = fmt;
	input.frequency = rate;
	input.channels = nch;
	input.bps = oss_format_bps(oss_format_from_xmms(fmt), rate, nch);

	oss_setup_format(fmt, rate, nch);

	realtime = xmms_check_realtime_priority();

	if (!realtime)
	{
		buffer_size = (oss_cfg.buffer_size * input.bps) / 1000;
		if (buffer_size < 8192)
			buffer_size = 8192;
		prebuffer_size = (buffer_size * oss_cfg.prebuffer) / 100;
		if (buffer_size - prebuffer_size < 4096)
			prebuffer_size = buffer_size - 4096;

		buffer_size += device_buffer_size;
	}
	else
	{
		buffer_size = 1;
		prebuffer_size = 0;
	}

	output_core_start(core, buffer_size, prebuffer_size,
			  realtime ? 0 : device_buffer_size, blk_size,
			  realtime, !realtime);
	return 1;
}

int oss_get_fd(void)
{
	return fd;
}
