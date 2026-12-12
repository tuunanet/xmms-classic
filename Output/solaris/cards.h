#ifndef SOLARIS_CARDS_H
#define SOLARIS_CARDS_H

#include "Sun.h"

struct solaris_stream_attrs
{
	gboolean is_signed;
	gboolean is_bigendian;
	guint sample_rate;
	guint channels;
	guint precision;
	gint bps;
	gint output_precision;
};

void solaris_stream_format(AFormat fmt, int rate, int nch,
			   struct solaris_stream_attrs *attrs);

#endif
