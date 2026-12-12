#include "Sun.h"
#include "cards.h"
#include "device.h"

int solaris_audiofd = -2;
struct solaris_stream_attrs solaris_attrs;

static int ctlfd = -1;

char *solaris_get_audiodev(void)
{
	if (sun_cfg.always_audiodev)
	{
		char *audiodev;
		audiodev = getenv("AUDIODEV");
		if (audiodev != NULL)
			return audiodev;
	}
	return sun_cfg.audio_device;
}

static int init_ctlfd(void)
{
	char *ctlname;
	int port, monitor;
	audio_info_t info;
	audio_device_t device;

	ctlname = g_strconcat(solaris_get_audiodev(), "ctl", NULL);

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
		perror(solaris_get_audiodev());

	return 0;
}

void abuffer_set_audio_params(void)
{
	audio_info_t info;

	if (solaris_audiofd >= 0)
	{
		AUDIO_INITINFO(&info);

		info.play.sample_rate = solaris_attrs.sample_rate;
		info.play.channels = solaris_attrs.channels;
		info.play.precision = solaris_attrs.output_precision;
		info.play.encoding = AUDIO_ENCODING_LINEAR;
		if (sun_cfg.channel_flags)
			info.play.port = sun_cfg.channel_flags;

		info.output_muted = 0;

		info.record.sample_rate = 44100;
		info.record.channels = 2;
		info.record.precision = 16;
		info.record.encoding = AUDIO_ENCODING_LINEAR;

		if (ioctl(solaris_audiofd, AUDIO_SETINFO, &info) == -1)
		{
			perror("xmms: could not set audio params");
		}
		else
		{
			ioctl(solaris_audiofd, AUDIO_GETINFO, &info);
		}
	}
}

void abuffer_get_volume(int *left, int *right)
{
	audio_info_t info;

	if (ctlfd < 0)
		init_ctlfd();

	if (ctlfd == -1)
		return;

	if (ioctl(ctlfd, AUDIO_GETINFO, &info) >= 0)
	{
		int gain = ((info.play.gain - AUDIO_MIN_GAIN) * 100) /
			(AUDIO_MAX_GAIN - AUDIO_MIN_GAIN);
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

	AUDIO_INITINFO(&info);

	info.play.gain = (MAX(left, right) *
			  (AUDIO_MAX_GAIN - AUDIO_MIN_GAIN)) / 100;

	if (left + right == 0)
		info.play.balance = AUDIO_MID_BALANCE;
	else
		info.play.balance = AUDIO_LEFT_BALANCE +
			(right * AUDIO_RIGHT_BALANCE) / (left + right);

	if ((info.play.gain & 0xf) >= 4)
		info.play.gain += 4;

	info.record.gain = info.play.gain;
	info.record.balance = info.play.balance;

	ioctl(ctlfd, AUDIO_SETINFO, &info);
}

int abuffer_isopen(void)
{
	if (solaris_audiofd < 0)
		return 0;

	return 1;
}

int abuffer_update_dev(void)
{
	audio_info_t ainfo;

	if (solaris_audiofd < 0)
		return 1;

	if (ioctl(solaris_audiofd, AUDIO_GETINFO, &ainfo) == -1)
		return 1;

	sun_cfg.channel_flags = ainfo.play.port;

	return 0;
}

int abuffer_set_dev(void)
{
	audio_info_t ainfo;
	if (solaris_audiofd < 0)
		return 1;

	AUDIO_INITINFO(&ainfo);
	ainfo.play.port = sun_cfg.channel_flags;
	ioctl(solaris_audiofd, AUDIO_SETINFO, &ainfo);
	return 0;
}
