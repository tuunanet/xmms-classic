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
#include <pthread.h>


#define SUN_AUDIO_CACHE 16384


static char *buffer_ptr = NULL;
static char *buffer_end = NULL;
static char *buffer_read = NULL;
static char *buffer_write = NULL;
static int buffer_len = 0;
static pthread_mutex_t buflock = PTHREAD_MUTEX_INITIALIZER;

static gint time_offset = 0;
static gint byte_offset = 0;

static gboolean paused = FALSE;
static gboolean playing = FALSE;
static gboolean aopen = FALSE;
static gboolean prebuffer, remove_prebuffer;
static int prebuffer_size;
static volatile gint flush = -1;

static gint audiofd = -2;
static audio_info_t adinfo;
static pthread_t buffer_thread;

static uint_t audio_scount = 0;

static struct {
    gboolean is_signed;
    gboolean is_bigendian;
    uint_t sample_rate;
    uint_t channels;
    uint_t precision;
    gint bps;
    gint output_precision;
} stream_attrs;


static AFormat input_format;


void abuffer_shutdown(void);


static char *get_audiodev(void)
{
	if (sun_cfg.always_audiodev)
	{
		char * audiodev;
		audiodev = getenv("AUDIODEV");
		if (audiodev != NULL)
			return audiodev;
	}
	return (sun_cfg.audio_device);
}


int ctlfd = -1;

int init_ctlfd(void)
{

	char *ctlname;
	int port, monitor;
	audio_info_t info;
	audio_device_t device;

	ctlname = g_strconcat(get_audiodev(), "ctl", NULL);

    	if ((ctlfd = open(ctlname, O_RDONLY, 0)) < 0)
	{
		g_free(ctlname);
		return -1;
	}

	g_free(ctlname);

	if (ioctl(ctlfd, AUDIO_GETDEV, &device) < 0)
	{
		close(ctlfd);
		ctlfd = -1;
		return -1;
	}

	if (strcmp(device.name, "SUNW,CS4231") &&
	    strcmp(device.name, "SUNW,sb16") &&
	    strcmp(device.name, "SUNW,sbpro"))
		return 0;

	if (ioctl(ctlfd, AUDIO_GETINFO, &info) < 0)
	{
        	close(ctlfd);
        	ctlfd = -1;
        	return -1;
	}
	if (info.record.avail_ports & AUDIO_INTERNAL_CD_IN)
		port = AUDIO_INTERNAL_CD_IN;
	else
		port = AUDIO_LINE_IN;
	monitor = info.monitor_gain;

	AUDIO_INITINFO(&info);

	info.record.port = port;

	if (monitor < 3)
		info.monitor_gain = AUDIO_MAX_GAIN / 2;

	if (ioctl(ctlfd, AUDIO_SETINFO, &info) < 0)
		perror(get_audiodev());

	return 0;
}

static void audio_yield(void)
{
	audio_info_t info;

	ioctl(audiofd, AUDIO_GETINFO, &info);

	while (playing && (flush == -1) && ((info.play.eof + 10) < audio_scount))
	{
	        xmms_usleep(10000);
	        ioctl(audiofd, AUDIO_GETINFO, &info);
	}
}

static void audio_play(char *bufferP, int length)
{
	int written;

	while (playing && (flush == -1) && (length > 0))
	{
		written = write(audiofd, bufferP, length);
		if (written > 0)
		{
			length -= written;
			bufferP += written;
			if (write(audiofd, NULL, 0) == 0)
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
	if (!playing)
		return 0;

	return ((double)byte_offset * 1000.0) / stream_attrs.bps;
}

gint abuffer_get_output_time(void)
{
	if (!aopen || !playing)
		return 0;

	ioctl(audiofd, AUDIO_GETINFO, &adinfo);

	return time_offset + ((double)adinfo.play.samples * 1000) / adinfo.play.sample_rate;
}

gint abuffer_used(void)
{
	int retval;
	pthread_mutex_lock(&buflock);
	if(buffer_write >= buffer_read)
		retval = buffer_write - buffer_read;
	else
		retval = buffer_len - (buffer_read - buffer_write);
	pthread_mutex_unlock(&buflock);
	return retval;
}

gint abuffer_free(void)
{
	int retval;

	if (remove_prebuffer && prebuffer)
	{
		prebuffer = FALSE;
		remove_prebuffer = FALSE;
	}
	if (prebuffer)
		remove_prebuffer = TRUE;
	pthread_mutex_lock(&buflock);
	if(buffer_write >= buffer_read)
		retval = buffer_len - (buffer_write - buffer_read) - 1;
	else
		retval = buffer_read - buffer_write - 1;
	pthread_mutex_unlock(&buflock);
	return retval;
}

void dsp_memcpy(void *dst, void *src, int len)
{

#if WORDS_BIGENDIAN
	if (stream_attrs.is_bigendian && stream_attrs.is_signed)
#else
	if (!stream_attrs.is_bigendian && stream_attrs.is_signed)
#endif
	{
		memcpy(dst, src, len);
		return;
	}


#if WORDS_BIGENDIAN
	if (!stream_attrs.is_bigendian)
#else
	if (stream_attrs.is_bigendian)
#endif
	{
		guint16 *csrc = src, *csend = (guint16 *) ((char *) src + len);
		guint16 *cdst = dst;
		while (csrc < csend)
		{
			*cdst = GUINT16_SWAP_LE_BE(*csrc);
			if (!stream_attrs.is_signed)
				*cdst = (*cdst) ^ (1 << 15);
			csrc++;
			cdst++;
		}
		return;
	}
	if (stream_attrs.precision == 16)
	{
		guint16 *csrc = src, *csend = (guint16 *) ((char *) src + len);
		gint16 *cdst = dst;

		while (csrc < csend)
		{
			*cdst++ = (*csrc) ^ (1 << 15);
			csrc++;
		}
	}
	else
	{
		guint8 *csrc = src, *csend = (guint8 *) ((char *) src + len);
		gint8 *cdst = dst;

		while (csrc < csend)
		{
			*cdst++ = (*csrc) ^  (1 << 7);
			csrc++;
		}
	}
}

gint abuffer_write_sub(void *ptr, gint length)
{
	int bdiff = buffer_end - buffer_write;

	int amt = MIN(length, abuffer_free());

	byte_offset += amt;

	if (bdiff < amt)
	{
		dsp_memcpy(buffer_write, ptr, bdiff);
		dsp_memcpy(buffer_ptr, (char *) ptr + bdiff, amt - bdiff);
		pthread_mutex_lock(&buflock);
		buffer_write = buffer_ptr + amt - bdiff;
		pthread_mutex_unlock(&buflock);
	}
	else
	{
		dsp_memcpy(buffer_write, ptr, amt);
		pthread_mutex_lock(&buflock);
		buffer_write += amt;
		pthread_mutex_unlock(&buflock);
	}

	return amt;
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

	remove_prebuffer = FALSE;

	new_format = input_format;
	new_frequency = stream_attrs.sample_rate;
	new_channels = stream_attrs.channels;

	ep = get_current_effect_plugin();
	if (effects_enabled() && ep && ep->query_format)
	{
		ep->query_format(&new_format,&new_frequency,&new_channels);
	}

	if (effects_enabled() && ep && ep->mod_samples)
		length = ep->mod_samples(&ptr,length, input_format, stream_attrs.sample_rate , stream_attrs.channels);

	if (new_format != input_format || new_frequency !=stream_attrs.sample_rate  || new_channels != stream_attrs.channels)
	{
		abuffer_open(new_format, new_frequency, new_channels);

	}


	if (stream_attrs.precision != stream_attrs.output_precision)
	{
		gint i;
		need_free = TRUE;
		if (stream_attrs.output_precision == 16)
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
		amt = abuffer_write_sub(iptr, tmp_buf_size);
		iptr += amt;
		tmp_buf_size -= amt;
	}
	if (need_free)
		g_free(tmp_buf);
}

void abuffer_close(void)
{
	playing = FALSE;

	pthread_join(buffer_thread, NULL);
}

void abuffer_flush(gint ftime)
{
	flush = ftime;

	while (flush != -1)
		xmms_usleep(10000);
}

void abuffer_pause(short p)
{
	if (p)
		paused = TRUE;
	else
		paused = FALSE;
}

gint abuffer_startup(void)
{
	if (audiofd < 0)
	{
		if ((audiofd = open(get_audiodev(), O_WRONLY )) == -1)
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

	ioctl(audiofd, AUDIO_GETINFO, &adinfo);

	playing = TRUE;

	flush = -1;

	paused = FALSE;

	aopen = TRUE;

	prebuffer = TRUE;
	remove_prebuffer = FALSE;

	time_offset = 0;
	byte_offset = 0;

	audio_scount = 0;
	return 0;
}

void abuffer_shutdown(void)
{
	if (audiofd >= 0)
	{
		if (abuffer_used() > 0)
			ioctl(audiofd, I_FLUSH, FLUSHW);

		close(audiofd);
		audiofd = -2;
	}

	aopen = FALSE;

	g_free(buffer_ptr);
	buffer_ptr = buffer_end = buffer_read = buffer_write = NULL;
}

void * abuffer_loop(void *arg)
{
	gint length, bdiff = paused;

	while (playing)
	{
		if (abuffer_used() > prebuffer_size)
			prebuffer = FALSE;

		if (adinfo.play.pause ^ paused)
		{
			audio_info_t info;

			AUDIO_INITINFO(&info);

			info.play.pause = paused;

			ioctl(audiofd, AUDIO_SETINFO, &info);

			ioctl(audiofd, AUDIO_GETINFO, &adinfo);
		}

		if (abuffer_used() > 0 && !paused && !prebuffer)
		{
			length = MIN(SUN_AUDIO_CACHE, abuffer_used());
			bdiff = buffer_end - buffer_read;

			if (bdiff < length)
			{
				audio_play(buffer_read, bdiff);
				audio_play(buffer_ptr, length - bdiff);
				pthread_mutex_lock(&buflock);
				buffer_read = buffer_ptr + length - bdiff;
				pthread_mutex_unlock(&buflock);
			}
			else
			{
				audio_play(buffer_read, length);
				pthread_mutex_lock(&buflock);
				buffer_read += length;
				pthread_mutex_unlock(&buflock);
			}
		}
		else if (flush != -1)
		{
			audio_info_t info;

			AUDIO_INITINFO(&info);
			info.play.pause = 1;
			ioctl(audiofd, AUDIO_SETINFO, &info);

			xmms_usleep(10000);
			ioctl(audiofd, I_FLUSH, FLUSHW);
			xmms_usleep(10000);

			AUDIO_INITINFO(&info);

			info.play.samples = 0;
			info.play.pause = 0;
			info.play.eof = 0;
			info.play.error = 0;
			ioctl(audiofd, AUDIO_SETINFO, &info);
			ioctl(audiofd, AUDIO_GETINFO, &adinfo);

			audio_scount = 0;

			time_offset = flush;
			byte_offset = ((double)flush * stream_attrs.bps / 1000);

			buffer_write = buffer_read = buffer_ptr;

			flush = -1;
		}
		else
		{
			xmms_usleep(10000);
		}
	}

	abuffer_shutdown();

	return(NULL);
}

void abuffer_set_audio_params(void)
{
	audio_info_t info;

	if (audiofd >= 0)
	{
		AUDIO_INITINFO(&info);

		info.play.sample_rate = stream_attrs.sample_rate;
		info.play.channels = stream_attrs.channels;
		info.play.precision = stream_attrs.output_precision;
		info.play.encoding = AUDIO_ENCODING_LINEAR;
		if (sun_cfg.channel_flags)
			info.play.port = sun_cfg.channel_flags;

		info.output_muted = 0;

		info.record.sample_rate = 44100;
		info.record.channels = 2;
		info.record.precision = 16;
		info.record.encoding = AUDIO_ENCODING_LINEAR;

		if (ioctl(audiofd, AUDIO_SETINFO, &info) == -1)
		{
			perror ("xmms: could not set audio params");
		}
		else
		{
			ioctl(audiofd, AUDIO_GETINFO, &adinfo);
		}
	}
}

gint abuffer_open(AFormat fmt, gint rate, gint nch)
{
	int audiofd;
	struct audio_device aud_dev;
	char *ctl_dev;
	input_format = fmt;

	switch (fmt)
	{
		case FMT_U8:
		case FMT_S8:
			stream_attrs.precision = 8;
			break;
		case FMT_U16_LE:
		case FMT_U16_BE:
		case FMT_U16_NE:
		case FMT_S16_LE:
		case FMT_S16_BE:
		case FMT_S16_NE:
			stream_attrs.precision = 16;
			break;
	}

	switch (fmt)
	{
		case FMT_S8:
		case FMT_S16_LE:
		case FMT_S16_BE:
		case FMT_S16_NE:
			stream_attrs.is_signed = TRUE;
			break;
		case FMT_U8:
		case FMT_U16_LE:
		case FMT_U16_BE:
		case FMT_U16_NE:
			stream_attrs.is_signed = FALSE;
			break;
	}

	switch (fmt)
	{
		case FMT_S8:
		case FMT_U8:
		case FMT_S16_NE:
		case FMT_U16_NE:
#if WORDS_BIGENDIAN
			stream_attrs.is_bigendian = TRUE;
#else
			stream_attrs.is_bigendian = FALSE;
#endif
			break;
		case FMT_S16_LE:
		case FMT_U16_LE:
			stream_attrs.is_bigendian = FALSE;
			break;
		case FMT_U16_BE:
		case FMT_S16_BE:
			stream_attrs.is_bigendian = TRUE;
			break;
	}

	ctl_dev = g_strconcat(get_audiodev(), "ctl", NULL);
	audiofd = open(ctl_dev, O_WRONLY);
	g_free(ctl_dev);
	ioctl(audiofd, AUDIO_GETDEV, &aud_dev);
	close(audiofd);

	if (!strcmp(aud_dev.name, "SUNW,CS4231"))
	{
		stream_attrs.output_precision=16;
		stream_attrs.is_signed = TRUE;
	}
	else if (!strcmp(aud_dev.name, "SUNW,dbri"))
	{
		stream_attrs.output_precision=16;
		stream_attrs.is_signed = TRUE;
	}
	else if (!strcmp(aud_dev.name, "SUNW,audioens"))
	{
		stream_attrs.output_precision=stream_attrs.precision;
		stream_attrs.is_signed = TRUE;
		sun_cfg.channel_flags = 0;
	}
	else if (!strcmp(aud_dev.name, "SUNW,sb16") || !strcmp(aud_dev.name, "TOOLS,sbpci"))
	{
		stream_attrs.output_precision = stream_attrs.precision;
	}
	else if (!strcmp(aud_dev.name, "SUNW,sbpro"))
	{
		stream_attrs.output_precision = 8;
	}
	else if (!strcmp(aud_dev.name, "SUNW,audiots"))
	{
		stream_attrs.output_precision=16;
		stream_attrs.is_signed = TRUE;
	}
	else if (!strcmp(aud_dev.name, "USB Audio"))
	{
		stream_attrs.output_precision = stream_attrs.precision;
	}
	else if (!strcmp(aud_dev.name, "SUNW,audio810"))
	{
		stream_attrs.output_precision = stream_attrs.precision;
		stream_attrs.is_signed = TRUE;
		sun_cfg.channel_flags = 0;
	}
	else if (!strcmp(aud_dev.name, "SUNW,oss"))
	{
		stream_attrs.output_precision=16;
		stream_attrs.is_signed = TRUE;
	}
	else
	{
		g_warning("solaris output: Unknown sound card type: %s", aud_dev.name);
		g_warning("solaris output: Assuming capable of the bitstream");
		stream_attrs.output_precision = stream_attrs.precision;
	}

	stream_attrs.bps = rate * nch;
	if (stream_attrs.precision == 16)
		stream_attrs.bps *= 2;

	stream_attrs.channels = nch;
	stream_attrs.sample_rate = rate;

	buffer_len = (sun_cfg.buffer_size * stream_attrs.bps) / 1000;
	prebuffer_size = (buffer_len * sun_cfg.prebuffer) / 100;
	if (buffer_len - prebuffer_size < 4096)
		prebuffer_size = buffer_len - 4096;

	buffer_ptr = g_malloc0(buffer_len);
	buffer_write = buffer_ptr;
	buffer_read = buffer_ptr;
	buffer_end = buffer_ptr + buffer_len;

	if (abuffer_startup())
	{
		abuffer_shutdown();
		return(0);
	}

	pthread_create(&buffer_thread, NULL, abuffer_loop, NULL);

	while (audiofd == -2)
		xmms_usleep(10000);

	if (audiofd == -1)
	{
		pthread_join(buffer_thread, NULL);
		return 0;
	}
	return 1;
}


void abuffer_get_volume(int *left, int *right)
{
	audio_info_t info;

	if (ctlfd < 0)
		init_ctlfd();

	if (ctlfd == -1)
		return;

	if (ioctl (ctlfd, AUDIO_GETINFO, &info) >= 0)
	{
		int gain = ((info.play.gain - AUDIO_MIN_GAIN) * 100) / (AUDIO_MAX_GAIN - AUDIO_MIN_GAIN);
		int balance = ((info.play.balance - AUDIO_MID_BALANCE) * 100) /
			(AUDIO_RIGHT_BALANCE - AUDIO_LEFT_BALANCE);

		if (balance == 0)
		{
			*left = gain;
			*right = gain;
		}
		else if (balance > 0)
		{
			*right = gain;
			*left = (gain * (100 - balance)) / 100;
		}
		else
		{
			*left = gain;
			*right = (gain * (100 + balance)) / 100;
		}
	}
}

void abuffer_set_volume(int left, int right)
{
	audio_info_t info;

	if (ctlfd < 0)
		init_ctlfd();

	if (ctlfd == -1)
		return;

	AUDIO_INITINFO (&info);

	info.play.gain = (MAX(left, right) * (AUDIO_MAX_GAIN - AUDIO_MIN_GAIN)) / 100;

	if (left + right == 0)
		info.play.balance = AUDIO_MID_BALANCE;
	else
		info.play.balance = AUDIO_LEFT_BALANCE + (right * AUDIO_RIGHT_BALANCE) / (left + right);


        if ((info.play.gain & 0xf) >= 4)
		info.play.gain += 4;

        info.record.gain =  info.play.gain;
        info.record.balance = info.play.balance;

        ioctl (ctlfd, AUDIO_SETINFO, &info);
}

int abuffer_isopen(void)
{
	if (audiofd < 0)
		return 0;

	return 1;
}


int abuffer_update_dev(void)
{
	audio_info_t ainfo;

	if (audiofd < 0)
		return 1;

	if (ioctl(audiofd, AUDIO_GETINFO, &ainfo) == -1)
		return 1;

	sun_cfg.channel_flags = ainfo.play.port;

	return 0;
}

int abuffer_set_dev(void)
{
	audio_info_t ainfo;
	if (audiofd < 0)
		return 1;

	AUDIO_INITINFO(&ainfo);
	ainfo.play.port = sun_cfg.channel_flags;
	ioctl(audiofd, AUDIO_SETINFO, &ainfo);
	return 0;
}
