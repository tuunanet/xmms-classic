/*  XMMS - ALSA output plugin
 *  Copyright (C) 2001-2003 Matthieu Sozeau <mattam@altern.org>
 *  Copyright (C) 1998-2003  Peter Alm, Mikael Alm, Olle Hallnas,
 *                           Thomas Nilsson and 4Front Technologies
 *  Copyright (C) 1999-2006  Haavard Kvaalen
 *  Copyright (C) 2005       Takashi Iwai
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


#include "alsa.h"
#include "mixer.h"
#include "pcm.h"
#include "pcm-state.h"
#include "output_core.h"
#include <pthread.h>
#include <libxmms/xconvert.h>

static gboolean going, paused;
static pthread_t audio_thread;
static gboolean pause_request;
static output_core *core;

static struct xmms_convert_buffers *convertb;

static void alsa_write_audio(char *data, int length);

int alsa_playing(void)
{
	if (!going || paused || alsa_pcm == NULL)
		return FALSE;

	return snd_pcm_state(alsa_pcm) == SND_PCM_STATE_RUNNING;
}

static OutputSampleKind alsa_sample_kind(snd_pcm_format_t format)
{
	if (format == SND_PCM_FORMAT_U8)
		return OUTPUT_SAMPLE_U8;
	if (format == SND_PCM_FORMAT_S8)
		return OUTPUT_SAMPLE_S8;
	if (format == SND_PCM_FORMAT_U16_LE || format == SND_PCM_FORMAT_U16_BE ||
	    format == SND_PCM_FORMAT_U16)
		return OUTPUT_SAMPLE_U16;
	return OUTPUT_SAMPLE_S16;
}

static gboolean alsa_native_endian(snd_pcm_format_t format)
{
	if (format == SND_PCM_FORMAT_S16_LE || format == SND_PCM_FORMAT_U16_LE)
		return !IS_BIG_ENDIAN;
	if (format == SND_PCM_FORMAT_S16_BE || format == SND_PCM_FORMAT_U16_BE)
		return IS_BIG_ENDIAN;
	return TRUE;
}

static void alsa_sync_core_formats(void)
{
	OutputCoreFormat in, eff, out;

	if (!core || !alsa_inputf || !alsa_effectf || !alsa_outputf)
		return;

	output_core_format_set(&in, alsa_inputf->xmms_format, alsa_inputf->format,
			       alsa_inputf->rate, alsa_inputf->channels, alsa_inputf->bps,
			       alsa_sample_kind(alsa_inputf->format),
			       alsa_native_endian(alsa_inputf->format));
	output_core_format_set(&eff, alsa_effectf->xmms_format, alsa_effectf->format,
			       alsa_effectf->rate, alsa_effectf->channels, alsa_effectf->bps,
			       alsa_sample_kind(alsa_effectf->format),
			       alsa_native_endian(alsa_effectf->format));
	output_core_format_set(&out, alsa_outputf->xmms_format, alsa_outputf->format,
			       alsa_outputf->rate, alsa_outputf->channels, alsa_outputf->bps,
			       alsa_sample_kind(alsa_outputf->format),
			       alsa_native_endian(alsa_outputf->format));

	output_core_set_formats(core, &in, &eff, &out);
	output_core_set_written_bps(core, alsa_inputf->bps);
}
int alsa_free(void)
{
	if (!core)
		return 0;
	return output_core_free(core);
}

static void alsa_do_pause(gboolean p)
{
	if (paused == p)
		return;

	if (alsa_pcm)
	{
		if (alsa_can_pause)
			snd_pcm_pause(alsa_pcm, p);
		else if (p)
		{
			snd_pcm_drop(alsa_pcm);
			snd_pcm_prepare(alsa_pcm);
		}
	}
	paused = p;
}

void alsa_pause(short p)
{
	alsa_debug("alsa_pause");
	pause_request = p;
}

void alsa_close(void)
{
	if (!going && !core)
		return;

	alsa_debug("Closing device");

	going = 0;
	if (core)
	{
		pthread_join(audio_thread, NULL);
		output_core_stop(core);
	}

	alsa_cleanup_mixer();

	xmms_convert_buffers_destroy(convertb);
	convertb = NULL;
	alsa_formats_free();

	alsa_save_config();

	if (core)
	{
		output_core_destroy(core);
		core = NULL;
	}

	if (alsa_cfg.debug)
		snd_output_close(alsa_logs);
	alsa_debug("Device closed");
}

static int alsa_reopen(struct snd_format *f)
{
	output_core_note_format_change(core);

	alsa_close_pcm();

	return alsa_setup(f);
}

void alsa_flush(int time)
{
	if (!core)
		return;

	output_core_flush(core, time, TRUE, TRUE, TRUE);
	while (output_core_flush_pending(core))
		xmms_usleep(10000);
}

static void alsa_flush_pcm(void *ctx)
{
	(void)ctx;
	if (alsa_pcm)
	{
		snd_pcm_drop(alsa_pcm);
		snd_pcm_prepare(alsa_pcm);
	}
}

static int alsa_device_buffer_used(void *ctx)
{
	snd_pcm_sframes_t delay;

	(void)ctx;

	if (!alsa_pcm || snd_pcm_delay(alsa_pcm, &delay))
		return 0;

	return snd_pcm_frames_to_bytes(alsa_pcm, delay);
}

int alsa_get_output_time(void)
{
	if (!going || alsa_pcm == NULL)
		return 0;

	return output_core_output_time(core);
}

int alsa_get_written_time(void)
{
	if (!going)
		return 0;
	return output_core_written_time(core);
}

static void alsa_do_write(gpointer data, int length)
{
	EffectPlugin *ep = NULL;
	int new_freq;
	int new_chn;
	AFormat f;

	if (paused)
		return;

	new_freq = alsa_inputf->rate;
	new_chn = alsa_inputf->channels;
	f = alsa_inputf->xmms_format;

	if (effects_enabled() && (ep = get_current_effect_plugin()) &&
	    ep->query_format)
		ep->query_format(&f, &new_freq, &new_chn);

	if (f != alsa_effectf->xmms_format || new_freq != alsa_effectf->rate ||
	    new_chn != alsa_effectf->channels)
	{
		alsa_debug("Changing audio format for effect plugin");
		g_free(alsa_effectf);
		alsa_effectf = snd_format_from_xmms(f, new_freq, new_chn);
		if (alsa_reopen(alsa_effectf) < 0)
		{
			going = FALSE;
			return;
		}
		alsa_sync_core_formats();
	}

	if (ep)
		length = ep->mod_samples(&data, length,
					 alsa_inputf->xmms_format,
					 alsa_inputf->rate,
					 alsa_inputf->channels);

	if (alsa_convert_func != NULL)
		length = alsa_convert_func(convertb, &data, length);
	if (alsa_stereo_convert_func != NULL)
		length = alsa_stereo_convert_func(convertb, &data, length);
	if (alsa_frequency_convert_func != NULL)
		length = alsa_frequency_convert_func(convertb, &data, length,
						     alsa_effectf->rate,
						     alsa_outputf->rate);

	if (alsa_cfg.soft_volume)
		alsa_volume_adjust(data, length, alsa_outputf->xmms_format,
				   alsa_outputf->channels);

	alsa_write_audio(data, length);
}

void alsa_write(gpointer data, int length)
{
	if (core)
		output_core_write(core, data, length);
}

static void alsa_write_audio(char *data, int length)
{
	snd_pcm_sframes_t written_frames;

	while (length > 0)
	{
		int frames = snd_pcm_bytes_to_frames(alsa_pcm, length);
		written_frames = snd_pcm_writei(alsa_pcm, data, frames);

		if (written_frames > 0)
		{
			int written = snd_pcm_frames_to_bytes(alsa_pcm,
							      written_frames);
			length -= written;
			data += written;
			output_core_add_output_bytes(core, written);
		}
		else
		{
			int err = alsa_handle_error((int)written_frames);
			if (err < 0)
			{
				g_warning("alsa_write_audio(): write error: %s",
					  snd_strerror(-err));
				break;
			}
		}
	}
}

static void alsa_write_out_thread_data(void)
{
	int length, avail, span;
	char *data;

	length = MIN(alsa_hw_period_size_in, output_core_ring_used(core));
	avail = snd_pcm_frames_to_bytes(alsa_pcm, alsa_get_avail());
	length = MIN(length, avail);
	while (length > 0)
	{
		data = output_core_ring_span(core, length, &span);
		if (span <= 0)
			break;
		alsa_do_write(data, span);
		output_core_ring_consume(core, span);
		length -= span;
	}
}

static void *alsa_loop(void *arg)
{
	int npfds = snd_pcm_poll_descriptors_count(alsa_pcm);
	struct pollfd *pfds = NULL;
	unsigned short *revents = NULL;
	int flush_time;

	(void)arg;

	if (npfds <= 0)
		goto _error;
	pfds = g_new0(struct pollfd, npfds);
	revents = g_new0(unsigned short, npfds);
	while (going && alsa_pcm)
	{
		int filled;

		output_core_prebuffer_tick(core);
		filled = output_core_ring_used(core);
		AlsaPcmAction action = alsa_pcm_action(
			paused, output_core_is_prebuffering(core),
			filled > alsa_hw_period_size_in,
			snd_pcm_state(alsa_pcm) == SND_PCM_STATE_PREPARED);

		if (action == ALSA_PCM_WRITE)
			alsa_write_out_thread_data();
		else if (action == ALSA_PCM_POLL)
		{
			snd_pcm_poll_descriptors(alsa_pcm, pfds, npfds);
			if (poll(pfds, npfds, 10) > 0)
			{
				int i;
				snd_pcm_poll_descriptors_revents(alsa_pcm, pfds,
								 npfds, revents);
				for (i = 0; i < npfds; i++)
					if (revents[i] & POLLOUT)
					{
						alsa_write_out_thread_data();
						break;
					}
			}
		}
		else
			xmms_usleep(10000);

		if (pause_request != paused)
			alsa_do_pause(pause_request);

		if (output_core_flush_pending(core))
		{
			flush_time = output_core_flush_time(core);
			output_core_flush_apply(core, flush_time,
						(guint64)flush_time *
						alsa_inputf->bps / 1000,
						TRUE, TRUE);
		}
	}

 _error:
	g_free(pfds);
	g_free(revents);
	alsa_close_pcm();
	pthread_exit(NULL);
}

static void alsa_close_device(void *ctx)
{
	(void)ctx;
	alsa_close_pcm();
}

static const OutputCoreOps alsa_ops = {
	.device_buffer_used = alsa_device_buffer_used,
	.flush_begin = alsa_flush_pcm,
	.close_device = alsa_close_device,
};

int alsa_open(AFormat fmt, int rate, int nch)
{
	gint thread_buffer_size, prebuffer_size;

	alsa_debug("Opening device");
	alsa_inputf = snd_format_from_xmms(fmt, rate, nch);
	alsa_effectf = snd_format_from_xmms(fmt, rate, nch);

	if (alsa_cfg.debug)
		snd_output_stdio_attach(&alsa_logs, stdout, 0);

	if (alsa_setup(alsa_inputf) < 0)
	{
		alsa_close();
		return 0;
	}

	if (!alsa_mixer_open())
		alsa_setup_mixer();

	convertb = xmms_convert_buffers_new();

	if (!core)
		core = output_core_new(&alsa_ops, NULL);
	alsa_sync_core_formats();

	going = TRUE;
	paused = FALSE;
	pause_request = FALSE;

	thread_buffer_size = (guint64)alsa_cfg.thread_buffer_time *
		alsa_inputf->bps / 1000;
	if (thread_buffer_size < alsa_hw_buffer_size)
		thread_buffer_size = alsa_hw_buffer_size * 2;
	if (thread_buffer_size < 8192)
		thread_buffer_size = 8192;
	prebuffer_size = thread_buffer_size / 2;
	if (prebuffer_size < 8192)
		prebuffer_size = 8192;
	thread_buffer_size += alsa_hw_buffer_size;
	thread_buffer_size -= thread_buffer_size % alsa_hw_period_size;

	output_core_start(core, thread_buffer_size, prebuffer_size, 0,
			  alsa_hw_period_size_in, FALSE, FALSE);

	pthread_create(&audio_thread, NULL, alsa_loop, NULL);
	return 1;
}
