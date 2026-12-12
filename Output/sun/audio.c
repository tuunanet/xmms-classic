/*
 *  Copyright (C) 2001  CubeSoft Communications, Inc.
 *  <http://www.csoft.org>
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


#include <errno.h>
#include "libxmms/util.h"
#include "sun.h"
#include "output_core.h"

static int sun_bps(int, int, int);
static int sun_format(AFormat);

static void sun_setformat(AFormat, int, int);
static void sun_setparams(void);

static int (*sun_convert)(void **, int);
static int realtime;
static int blocksize;

struct sun_format input;

struct sun_format effect;

struct sun_format output;

static output_core *core;

static int sun_bps(int sunfmt, int rate, int nch)
{
	int bitrate;

	bitrate = rate * nch;

	switch (sunfmt)
	{
		case AUDIO_ENCODING_ULINEAR_BE:
		case AUDIO_ENCODING_ULINEAR_LE:
		case AUDIO_ENCODING_SLINEAR_BE:
		case AUDIO_ENCODING_SLINEAR_LE:
			bitrate *= 2;
			break;
	}

	return (bitrate);
}

static int sun_format(AFormat fmt)
{
	switch (fmt)
	{
		case FMT_U8:
			return (AUDIO_ENCODING_PCM8);
		case FMT_S8:
			return (AUDIO_ENCODING_SLINEAR);
		case FMT_U16_LE:
			return (AUDIO_ENCODING_ULINEAR_LE);
		case FMT_U16_BE:
			return (AUDIO_ENCODING_ULINEAR_BE);
		case FMT_U16_NE:
#ifdef WORDS_BIGENDIAN
			return (AUDIO_ENCODING_ULINEAR_BE);
#else
			return (AUDIO_ENCODING_ULINEAR_LE);
#endif
		case FMT_S16_LE:
			return (AUDIO_ENCODING_SLINEAR_LE);
		case FMT_S16_BE:
			return (AUDIO_ENCODING_SLINEAR_BE);
		case FMT_S16_NE:
#ifdef WORDS_BIGENDIAN
			return (AUDIO_ENCODING_SLINEAR_BE);
#else
			return (AUDIO_ENCODING_SLINEAR_LE);
#endif
	}
	return -1;
}

static OutputSampleKind sun_sample_kind(int sunfmt)
{
	switch (sunfmt)
	{
		case AUDIO_ENCODING_ULINEAR:
			return OUTPUT_SAMPLE_U8;
		case AUDIO_ENCODING_SLINEAR:
			return OUTPUT_SAMPLE_S8;
		case AUDIO_ENCODING_ULINEAR_BE:
		case AUDIO_ENCODING_ULINEAR_LE:
			return OUTPUT_SAMPLE_U16;
		default:
			return OUTPUT_SAMPLE_S16;
	}
}

static gboolean sun_native_endian(int sunfmt)
{
	switch (sunfmt)
	{
		case AUDIO_ENCODING_ULINEAR_LE:
		case AUDIO_ENCODING_SLINEAR_LE:
			return !IS_BIG_ENDIAN;
		case AUDIO_ENCODING_ULINEAR_BE:
		case AUDIO_ENCODING_SLINEAR_BE:
			return IS_BIG_ENDIAN;
		default:
			return TRUE;
	}
}

static void sun_update_core_formats(void)
{
	OutputCoreFormat in, eff, out;

	output.bps = sun_bps(output.format.sun, output.frequency,
			     output.channels);

	output_core_format_set(&in, input.format.xmms,
			       sun_format(input.format.xmms), input.frequency,
			       input.channels, input.bps,
			       sun_sample_kind(sun_format(input.format.xmms)),
			       sun_native_endian(sun_format(input.format.xmms)));
	output_core_format_set(&eff, effect.format.xmms,
			       effect.format.sun, effect.frequency,
			       effect.channels, effect.bps,
			       sun_sample_kind(effect.format.sun),
			       sun_native_endian(effect.format.sun));
	output_core_format_set(&out, output.format.xmms,
			       output.format.sun, output.frequency,
			       output.channels, output.bps,
			       sun_sample_kind(output.format.sun),
			       sun_native_endian(output.format.sun));

	if (core)
		output_core_set_formats(core, &in, &eff, &out);
}
static void sun_setformat(AFormat fmt, int rate, int nch)
{
	int sun;

	sun = sun_format(fmt);

	effect.format.sun = sun;
	effect.format.xmms = fmt;
	effect.frequency = rate;
	effect.channels = nch;
	effect.bps = sun_bps(sun, rate, nch);

	output.format.sun = sun;
	output.format.xmms = fmt;
	output.frequency = rate;
	output.channels = nch;
	sun_setparams();

	output.bps = sun_bps(output.format.sun, output.frequency,
			     output.channels);

	audio.input = &input;
	audio.output = &output;
	audio.effect = &effect;

	sun_update_core_formats();
}

void sun_setparams(void)
{
	audio_info_t info;
	audio_encoding_t enc;

	AUDIO_INITINFO(&info);

	info.mode = AUMODE_PLAY;
	if (ioctl(audio.fd, AUDIO_SETINFO, &info) != 0)
	{
		g_error("%s: cannot play (%s)", audio.devaudio,
			strerror(errno));
		return;
	}

	enc.index = 0;
	while (ioctl(audio.fd, AUDIO_GETENC, &enc) == 0 &&
	       enc.encoding != output.format.sun)
		enc.index++;

	info.play.encoding = enc.encoding;
	info.play.precision = enc.precision;
	strcpy(output.name, enc.name);
	if (ioctl(audio.fd, AUDIO_SETINFO, &info) != 0)
	{
		g_error("%s: unsupported encoding: %s (%s)", audio.devaudio,
			output.name, strerror(errno));
		return;
	}

	info.play.channels = output.channels;
	ioctl(audio.fd, AUDIO_SETINFO, &info);

	info.play.sample_rate = output.frequency;
	if (ioctl(audio.fd, AUDIO_SETINFO, &info) < 0)
	{
		g_error("%s: cannot handle %i Hz (%s)", audio.devaudio,
			output.frequency, strerror(errno));
		return;
	}

	if (ioctl(audio.fd, AUDIO_GETINFO, &info) != 0)
	{
		blocksize = SUN_DEFAULT_BLOCKSIZE;
		output.channels = info.play.channels;
	}
	else
	{
		blocksize = blocksize;
	}

	sun_convert = sun_get_convert_func(output.format.sun,
					   sun_format(effect.format.xmms));
}

static int sun_bufused(void)
{
	audio_offset_t ooffs;

	if (output_core_is_paused(core))
		return 0;
	if (ioctl(audio.fd, AUDIO_GETOOFFS, &ooffs) == 0)
		return ooffs.offset;
	return 0;
}

int sun_written_time(void)
{
	if (!core)
		return 0;
	return output_core_written_time(core);
}

int sun_output_time(void)
{
	if (!core)
		return 0;
	return output_core_output_time(core);
}

int sun_playing(void)
{
	if (!core)
		return 0;
	return output_core_playing(core);
}

int sun_free(void)
{
	if (!core)
		return 0;
	return output_core_free(core);
}

static int sun_write_device(void *ctx, const void *buf, int count)
{
	int done;

	(void)ctx;
	for (done = 0; count > done; )
	{
		int n = write(audio.fd, (const char *)buf + done, count - done);
		if (n == -1)
		{
			if (errno == EINTR)
				continue;
			else
				break;
		}
		done += n;
	}

	return done;
}

static int sun_process(void *ctx, const void *data_in, int length)
{
	AFormat new_format;
	EffectPlugin *ep;
	int new_frequency, new_channels;
	gpointer data = (gpointer)data_in;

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
		close(audio.fd);
		audio.fd = open(audio.devaudio, O_RDWR);
		sun_setformat(new_format, new_frequency, new_channels);
	}
	if (effects_enabled() && ep && ep->mod_samples)
	{
		length = ep->mod_samples(&data, length, input.format.xmms,
					 input.frequency, input.channels);
	}

	if (sun_convert != NULL)
		length = sun_convert(&data, length);

	return output_core_play(core, data, length);
}

void sun_write(void *ptr, int length)
{
	if (core)
		output_core_write(core, ptr, length);
}

static void sun_close_device(void *ctx)
{
	(void)ctx;

	if (realtime)
		ioctl(audio.fd, AUDIO_FLUSH, NULL);
	close(audio.fd);
	sun_get_convert_buffer(0);
}

static void sun_reset(void *ctx)
{
	(void)ctx;
	ioctl(audio.fd, AUDIO_FLUSH, NULL);
}

static void sun_pause_begin(void *ctx)
{
	int used;

	(void)ctx;

	used = output_core_device_buffer_used(core);
	output_core_rewind(core, used);
	ioctl(audio.fd, AUDIO_FLUSH, NULL);
}

static void sun_unpause(void *ctx)
{
	(void)ctx;

	close(audio.fd);
	audio.fd = open(audio.devaudio, O_RDWR);
	sun_setparams();
	sun_update_core_formats();
}

static gboolean sun_wait_writable(void *ctx, int timeout_us)
{
	struct timeval tv;
	fd_set set;

	(void)ctx;

	tv.tv_sec = 0;
	tv.tv_usec = timeout_us;
	FD_ZERO(&set);
	FD_SET(audio.fd, &set);

	return select(audio.fd + 1, NULL, &set, NULL, &tv) > 0;
}

static int sun_device_buffer_used(void *ctx)
{
	(void)ctx;
	return sun_bufused();
}

static const OutputCoreOps sun_ops = {
	.write = sun_write_device,
	.process = sun_process,
	.device_buffer_used = sun_device_buffer_used,
	.wait_writable = sun_wait_writable,
	.reset = sun_reset,
	.pause_begin = sun_pause_begin,
	.unpause = sun_unpause,
	.flush_begin = sun_reset,
	.close_device = sun_close_device,
};

void sun_close(void)
{
	if (core)
	{
		output_core_stop(core);
		output_core_destroy(core);
		core = NULL;
	}
	audio.going = FALSE;
}

void sun_flush(int time)
{
	guint64 written;

	if (!core)
		return;

	written = (guint16)(time / 10) * (guint64)(input.bps / 100);
	output_core_flush_apply(core, time, written, FALSE, FALSE);
}

void sun_pause(short p)
{
	if (core)
		output_core_pause(core, p);
}

int sun_open(AFormat fmt, int rate, int nch)
{
	audio_info_t info;
	gint buffer_size, prebuffer_size;

	AUDIO_INITINFO(&info);

	if ((audio.fd = open(audio.devaudio, O_RDWR)) < 0)
	{
		g_error("%s: %s", audio.devaudio, strerror(errno));
		return 0;
	}

	if (!core)
		core = output_core_new(&sun_ops, NULL);

	input.format.xmms = fmt;
	input.frequency = rate;
	input.channels = nch;
	input.bps = sun_bps(sun_format(fmt), rate, nch);
	sun_setformat(fmt, rate, nch);

	realtime = xmms_check_realtime_priority();

	if (ioctl(audio.fd, AUDIO_GETINFO, &info) != 0)
		blocksize = SUN_DEFAULT_BLOCKSIZE;
	else
		blocksize = info.blocksize;

	if (!realtime)
	{
		buffer_size = audio.req_buffer_size;

		if (buffer_size < SUN_MIN_BUFFER_SIZE)
			buffer_size = SUN_MIN_BUFFER_SIZE;

		prebuffer_size = (buffer_size * audio.req_prebuffer_size) / 100;
		buffer_size += blocksize;
	}
	else
	{
		buffer_size = 1;
		prebuffer_size = 0;
	}

	audio.going = TRUE;
	output_core_start(core, buffer_size, prebuffer_size,
			  realtime ? 0 : blocksize, blocksize,
			  realtime, !realtime);

	return 1;
}
