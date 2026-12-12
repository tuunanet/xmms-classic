#include "Sun.h"
#include "cards.h"
#include "device.h"

void solaris_stream_format(AFormat fmt, int rate, int nch,
			   struct solaris_stream_attrs *attrs)
{
	int ctlfd;
	struct audio_device aud_dev;
	char *ctl_dev;

	switch (fmt)
	{
		case FMT_U8:
		case FMT_S8:
			attrs->precision = 8;
			break;
		case FMT_U16_LE:
		case FMT_U16_BE:
		case FMT_U16_NE:
		case FMT_S16_LE:
		case FMT_S16_BE:
		case FMT_S16_NE:
			attrs->precision = 16;
			break;
	}

	switch (fmt)
	{
		case FMT_S8:
		case FMT_S16_LE:
		case FMT_S16_BE:
		case FMT_S16_NE:
			attrs->is_signed = TRUE;
			break;
		case FMT_U8:
		case FMT_U16_LE:
		case FMT_U16_BE:
		case FMT_U16_NE:
			attrs->is_signed = FALSE;
			break;
	}

	switch (fmt)
	{
		case FMT_S8:
		case FMT_U8:
		case FMT_S16_NE:
		case FMT_U16_NE:
#if WORDS_BIGENDIAN
			attrs->is_bigendian = TRUE;
#else
			attrs->is_bigendian = FALSE;
#endif
			break;
		case FMT_S16_LE:
		case FMT_U16_LE:
			attrs->is_bigendian = FALSE;
			break;
		case FMT_U16_BE:
		case FMT_S16_BE:
			attrs->is_bigendian = TRUE;
			break;
	}

	ctl_dev = g_strconcat(solaris_get_audiodev(), "ctl", NULL);
	ctlfd = open(ctl_dev, O_WRONLY);
	g_free(ctl_dev);
	ioctl(ctlfd, AUDIO_GETDEV, &aud_dev);
	close(ctlfd);

	if (!strcmp(aud_dev.name, "SUNW,CS4231"))
	{
		attrs->output_precision = 16;
		attrs->is_signed = TRUE;
	}
	else if (!strcmp(aud_dev.name, "SUNW,dbri"))
	{
		attrs->output_precision = 16;
		attrs->is_signed = TRUE;
	}
	else if (!strcmp(aud_dev.name, "SUNW,audioens"))
	{
		attrs->output_precision = attrs->precision;
		attrs->is_signed = TRUE;
		sun_cfg.channel_flags = 0;
	}
	else if (!strcmp(aud_dev.name, "SUNW,sb16") ||
		 !strcmp(aud_dev.name, "TOOLS,sbpci"))
	{
		attrs->output_precision = attrs->precision;
	}
	else if (!strcmp(aud_dev.name, "SUNW,sbpro"))
	{
		attrs->output_precision = 8;
	}
	else if (!strcmp(aud_dev.name, "SUNW,audiots"))
	{
		attrs->output_precision = 16;
		attrs->is_signed = TRUE;
	}
	else if (!strcmp(aud_dev.name, "USB Audio"))
	{
		attrs->output_precision = attrs->precision;
	}
	else if (!strcmp(aud_dev.name, "SUNW,audio810"))
	{
		attrs->output_precision = attrs->precision;
		attrs->is_signed = TRUE;
		sun_cfg.channel_flags = 0;
	}
	else if (!strcmp(aud_dev.name, "SUNW,oss"))
	{
		attrs->output_precision = 16;
		attrs->is_signed = TRUE;
	}
	else
	{
		g_warning("solaris output: Unknown sound card type: %s",
			  aud_dev.name);
		g_warning("solaris output: Assuming capable of the bitstream");
		attrs->output_precision = attrs->precision;
	}

	attrs->bps = rate * nch;
	if (attrs->precision == 16)
		attrs->bps *= 2;

	attrs->channels = nch;
	attrs->sample_rate = rate;
}
