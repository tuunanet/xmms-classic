#include "Sun.h"
#include "config.h"
#include <pthread.h>
#include <stropts.h>
#include <unistd.h>
#include <errno.h>
#include <sys/file.h>
#include <strings.h>
#include <sys/modctl.h>
#include <glib.h>
#include <libxmms/util.h>
#include "cards.h"
#include "device.h"
#include "output_core.h"


#define SUN_AUDIO_CACHE 16384


static gboolean playing = FALSE;
static gboolean aopen = FALSE;
static gint prebuffer_size;

static audio_info_t adinfo;

static uint_t audio_scount = 0;

static AFormat input_format;

static output_core *core;
static pthread_t buffer_thread;
static pthread_mutex_t buflock = PTHREAD_MUTEX_INITIALIZER;


void abuffer_shutdown(void);


static void audio_yield(void)
{
	audio_info_t info;

	ioctl(solaris_audiofd, AUDIO_GETINFO, &info);

	while (playing && !output_core_flush_pending(core) &&
	       ((info.play.eof + 10) < audio_scount))
	{
		xmms_usleep(10000);
		ioctl(solaris_audiofd, AUDIO_GETINFO, &info);
	}
}

static void audio_play(char *bufferP, int length)
{
	int written;

	while (playing && !output_core_flush_pending(core) && (length > 0))
	{
		written = write(solaris_audiofd, bufferP, length);
		if (written > 0)
		{
			length -= written;
			bufferP += written;
			if (write(solaris_audiofd, NULL, 0) == 0)
			{
				audio_scount++;
				audio_yield();
			}
		}
		else
		{
			xmms_usleep(10000);
		}
	}
}

gint abuffer_get_written_time(void)
{
	if (!core)
		return 0;
	return output_core_written_time(core);
}

gint abuffer_get_output_time(void)
{
	if (!aopen || !playing)
		return 0;

	ioctl(solaris_audiofd, AUDIO_GETINFO, &adinfo);

	return output_core_output_time_offset(core) +
		((double)adinfo.play.samples * 1000) /
		adinfo.play.sample_rate;
}

gint abuffer_used(void)
{
	int used;

	if (!core)
		return 0;
	pthread_mutex_lock(&buflock);
	used = output_core_used(core);
	pthread_mutex_unlock(&buflock);
	return used;
}

gint abuffer_free(void)
{
	int free_space;

	if (!core)
		return 0;
	pthread_mutex_lock(&buflock);
	free_space = output_core_free(core);
	pthread_mutex_unlock(&buflock);
	return free_space;
}

static OutputSampleKind abuffer_sample_kind(void)
{
	if (solaris_attrs.precision == 16)
		return solaris_attrs.is_signed ?
			OUTPUT_SAMPLE_S16 : OUTPUT_SAMPLE_U16;
	return solaris_attrs.is_signed ? OUTPUT_SAMPLE_S8 : OUTPUT_SAMPLE_U8;
}

static gboolean abuffer_native_endian(void)
{
#if WORDS_BIGENDIAN
	return solaris_attrs.is_bigendian;
#else
	return !solaris_attrs.is_bigendian;
#endif
}

static void abuffer_sync_core_formats(void)
{
	OutputCoreFormat f;

	output_core_format_set(&f, input_format, 0, solaris_attrs.sample_rate,
			       solaris_attrs.channels, solaris_attrs.bps,
			       abuffer_sample_kind(),
			       abuffer_native_endian());

	output_core_set_formats(core, &f, &f, &f);
	output_core_set_written_bps(core, solaris_attrs.bps);
}
static void abuffer_copy_to_ring(void *dst, const void *src, int len,
				 void *ctx)
{
	(void)ctx;
	output_core_copy_convert(dst, src, len, abuffer_native_endian(),
				 solaris_attrs.is_signed,
				 solaris_attrs.precision);
}


void abuffer_write(void *ptr, gint length)
{
	char *iptr;
	gint amt;
	void *tmp_buf;
	gint tmp_buf_size;
	gboolean need_free = FALSE;

	AFormat new_format;
	gint new_frequency, new_channels;
	EffectPlugin *ep;

	new_format = input_format;
	new_frequency = solaris_attrs.sample_rate;
	new_channels = solaris_attrs.channels;

	ep = get_current_effect_plugin();
	if (effects_enabled() && ep && ep->query_format)
	{
		ep->query_format(&new_format, &new_frequency, &new_channels);
	}

	if (effects_enabled() && ep && ep->mod_samples)
		length = ep->mod_samples(&ptr, length, input_format,
					 solaris_attrs.sample_rate,
					 solaris_attrs.channels);

	if (new_format != input_format ||
	    new_frequency != solaris_attrs.sample_rate ||
	    new_channels != solaris_attrs.channels)
	{
		abuffer_open(new_format, new_frequency, new_channels);
	}

	if (solaris_attrs.precision != solaris_attrs.output_precision)
	{
		gint i;
		need_free = TRUE;
		if (solaris_attrs.output_precision == 16)
		{
			gint8 *src = (gint8*) ptr;
			gint16 *target;
			tmp_buf_size = 2 * length;
			tmp_buf = g_malloc(tmp_buf_size);
			target = (gint16*)tmp_buf;
			for (i = 0; i < length; i++)
			{
				target[i] = (gint16)(src[i] ^ 128) * 256;
			}
		}
		else
		{
			gint16 *src = (gint16*) ptr;
			gint8 *target;
			tmp_buf_size = length / 2;
			tmp_buf = g_malloc(tmp_buf_size);
			target = (gint8*) tmp_buf;
			for (i = 0; i < length; i++)
			{
				target[i] = ((gint8) (src[i] / 256)) ^ 128;
			}
		}
	}
	else
	{
		tmp_buf = ptr;
		tmp_buf_size = length;
	}
	iptr = tmp_buf;

	while (tmp_buf_size > 0)
	{
		pthread_mutex_lock(&buflock);
		amt = MIN(tmp_buf_size, output_core_free(core));
		pthread_mutex_unlock(&buflock);
		if (amt <= 0)
		{
			xmms_usleep(10000);
			continue;
		}
		pthread_mutex_lock(&buflock);
		output_core_write(core, iptr, amt);
		pthread_mutex_unlock(&buflock);
		iptr += amt;
		tmp_buf_size -= amt;
	}
	if (need_free)
		g_free(tmp_buf);
}

static void abuffer_close_device(void *ctx)
{
	(void)ctx;

	if (solaris_audiofd >= 0)
	{
		if (abuffer_used() > 0)
			ioctl(solaris_audiofd, I_FLUSH, FLUSHW);

		close(solaris_audiofd);
		solaris_audiofd = -2;
	}

	aopen = FALSE;
}

static void *abuffer_loop(void *arg)
{
	char *data;
	int length, span, flush_time;

	(void)arg;

	while (playing)
	{
		pthread_mutex_lock(&buflock);
		output_core_prebuffer_tick(core);
		pthread_mutex_unlock(&buflock);
		pthread_mutex_lock(&buflock);
		output_core_pause_tick(core);
		pthread_mutex_unlock(&buflock);

		if (abuffer_used() > 0 && !output_core_is_paused(core) &&
		    !output_core_is_prebuffering(core))
		{
			length = MIN(SUN_AUDIO_CACHE, abuffer_used());
			while (length > 0)
			{
				pthread_mutex_lock(&buflock);
				data = output_core_ring_span(core, length, &span);
				pthread_mutex_unlock(&buflock);
				if (span <= 0)
					break;
				audio_play(data, span);
				pthread_mutex_lock(&buflock);
				output_core_ring_consume(core, span);
				pthread_mutex_unlock(&buflock);
				length -= span;
			}
		}
		else if (output_core_flush_pending(core))
		{
			flush_time = output_core_flush_time(core);
			pthread_mutex_lock(&buflock);
			output_core_flush_apply(core, flush_time,
						(guint64)flush_time *
						solaris_attrs.bps / 1000,
						TRUE, FALSE);
			pthread_mutex_unlock(&buflock);
		}
		else
			xmms_usleep(10000);
	}

	return NULL;
}

void abuffer_close(void)
{
	playing = FALSE;
	if (!core)
		return;

	pthread_join(buffer_thread, NULL);
	output_core_stop(core);
	output_core_destroy(core);
	core = NULL;
}

static void abuffer_pause_device(void *ctx)
{
	audio_info_t info;

	(void)ctx;

	AUDIO_INITINFO(&info);
	info.play.pause = 1;
	ioctl(solaris_audiofd, AUDIO_SETINFO, &info);
	ioctl(solaris_audiofd, AUDIO_GETINFO, &adinfo);
}

static void abuffer_unpause_device(void *ctx)
{
	audio_info_t info;

	(void)ctx;

	AUDIO_INITINFO(&info);
	info.play.pause = 0;
	ioctl(solaris_audiofd, AUDIO_SETINFO, &info);
	ioctl(solaris_audiofd, AUDIO_GETINFO, &adinfo);
}

static void abuffer_flush_device(void *ctx)
{
	audio_info_t info;

	(void)ctx;

	AUDIO_INITINFO(&info);
	info.play.pause = 1;
	ioctl(solaris_audiofd, AUDIO_SETINFO, &info);

	xmms_usleep(10000);
	ioctl(solaris_audiofd, I_FLUSH, FLUSHW);
	xmms_usleep(10000);

	AUDIO_INITINFO(&info);
	info.play.samples = 0;
	info.play.pause = 0;
	info.play.eof = 0;
	info.play.error = 0;
	ioctl(solaris_audiofd, AUDIO_SETINFO, &info);
	ioctl(solaris_audiofd, AUDIO_GETINFO, &adinfo);

	audio_scount = 0;
}

void abuffer_flush(gint ftime)
{
	if (!core)
		return;

	output_core_flush(core, ftime, TRUE, TRUE, FALSE);

	while (output_core_flush_pending(core))
		xmms_usleep(10000);
}

void abuffer_pause(short p)
{
	if (core)
		output_core_pause(core, p);
}

gint abuffer_startup(void)
{
	if (solaris_audiofd < 0)
	{
		if ((solaris_audiofd = open(solaris_get_audiodev(), O_WRONLY)) == -1)
		{
			perror("xmms Solaris Output plugin");
			return 1;
		}
	}
	else
	{
		fprintf(stderr, "xmms: Warning: Attempted to reopen audio device.\n");
	}

	abuffer_set_audio_params();

	ioctl(solaris_audiofd, AUDIO_GETINFO, &adinfo);

	playing = TRUE;
	audio_scount = 0;
	aopen = TRUE;

	return 0;
}

void abuffer_shutdown(void)
{
	playing = FALSE;
	if (core)
	{
		pthread_join(buffer_thread, NULL);
		output_core_stop(core);
		output_core_destroy(core);
		core = NULL;
	}
	else
		abuffer_close_device(NULL);
}

static const OutputCoreOps abuffer_ops = {
	.pause_begin = abuffer_pause_device,
	.unpause = abuffer_unpause_device,
	.flush_begin = abuffer_flush_device,
	.close_device = abuffer_close_device,
	.copy_to_ring = abuffer_copy_to_ring,
};

gint abuffer_open(AFormat fmt, gint rate, gint nch)
{
	gint buffer_len;

	if (core)
		abuffer_close();

	input_format = fmt;
	solaris_stream_format(fmt, rate, nch, &solaris_attrs);

	buffer_len = (sun_cfg.buffer_size * solaris_attrs.bps) / 1000;
	prebuffer_size = (buffer_len * sun_cfg.prebuffer) / 100;
	if (buffer_len - prebuffer_size < 4096)
		prebuffer_size = buffer_len - 4096;

	if (abuffer_startup())
	{
		abuffer_shutdown();
		return 0;
	}

	if (!core)
		core = output_core_new(&abuffer_ops, NULL);
	abuffer_sync_core_formats();

	output_core_start(core, buffer_len, prebuffer_size, 0,
			  SUN_AUDIO_CACHE, FALSE, FALSE);
	pthread_create(&buffer_thread, NULL, abuffer_loop, NULL);

	return 1;
}
