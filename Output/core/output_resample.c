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

void output_core_bswap16(void *data, int len)
{
	guint16 *ptr = data;
	int i;

	for (i = 0; i < len; i += 2, ptr++)
		*ptr = GUINT16_SWAP_LE_BE(*ptr);
}

void output_core_swap_sign(void *data, int len, int bits)
{
	int i;

	if (bits == 16)
	{
		guint16 *ptr = data;

		for (i = 0; i < len; i += 2, ptr++)
			*ptr ^= 1 << 15;
	}
	else
	{
		guint8 *ptr = data;

		for (i = 0; i < len; i++, ptr++)
			*ptr ^= 1 << 7;
	}
}

void output_core_copy_convert(void *dst, const void *src, int len,
			      gboolean native_endian, gboolean is_signed,
			      int precision)
{
	if (native_endian && is_signed)
	{
		memcpy(dst, src, len);
		return;
	}

	if (!native_endian)
	{
		guint16 *csrc = (guint16 *)src;
		guint16 *csend = (guint16 *)((char *)src + len);
		guint16 *cdst = dst;

		while (csrc < csend)
		{
			*cdst = GUINT16_SWAP_LE_BE(*csrc);
			if (!is_signed)
				*cdst ^= 1 << 15;
			csrc++;
			cdst++;
		}
		return;
	}

	if (precision == 16)
	{
		guint16 *csrc = (guint16 *)src;
		guint16 *csend = (guint16 *)((char *)src + len);
		guint16 *cdst = dst;

		while (csrc < csend)
			*cdst++ = *csrc++ ^ (1 << 15);
	}
	else
	{
		guint8 *csrc = (guint8 *)src;
		guint8 *csend = (guint8 *)src + len;
		guint8 *cdst = dst;

		while (csrc < csend)
			*cdst++ = *csrc++ ^ (1 << 7);
	}
}

#define RESAMPLE_STEREO(sample_type)					\
do {									\
	const gint shift = sizeof(sample_type);				\
	gint i, in_samples, out_samples, x, delta;			\
	sample_type *inptr = (sample_type *)ob, *outptr;		\
	guint nlen = (((length >> shift) * espeed) / speed);		\
	if (nlen == 0)							\
		break;							\
	nlen <<= shift;							\
	if (!core->output.native_endian)				\
		output_core_bswap16(ob, length);			\
	if (nlen > nbuffer_size)					\
	{								\
		nbuffer = g_realloc(nbuffer, nlen);			\
		nbuffer_size = nlen;					\
	}								\
	outptr = (sample_type *)nbuffer;				\
	in_samples = length >> shift;					\
	out_samples = nlen >> shift;					\
	delta = (in_samples << 12) / out_samples;			\
	for (x = 0, i = 0; i < out_samples; i++)			\
	{								\
		gint x1, frac;						\
		x1 = (x >> 12) << 12;					\
		frac = x - x1;						\
		*outptr++ =						\
			(sample_type)					\
			((inptr[(x1 >> 12) << 1] *			\
			  ((1 << 12) - frac) +				\
			  inptr[((x1 >> 12) + 1) << 1] *		\
			  frac) >> 12);					\
		*outptr++ =						\
			(sample_type)					\
			((inptr[((x1 >> 12) << 1) + 1] *		\
			  ((1 << 12) - frac) +				\
			  inptr[(((x1 >> 12) + 1) << 1) + 1] *		\
			  frac) >> 12);					\
		x += delta;						\
	}								\
	if (!core->output.native_endian)				\
		output_core_bswap16(nbuffer, nlen);			\
	w = output_core_device_write(core, nbuffer, nlen);		\
} while (0)

#define RESAMPLE_MONO(sample_type)					\
do {									\
	const gint shift = sizeof(sample_type) - 1;			\
	gint i, x, delta, out_samples;				\
	sample_type *inptr = (sample_type *)ob, *outptr;		\
	guint nlen = (((length >> shift) * espeed) / speed);		\
	if (nlen == 0)							\
		break;							\
	nlen <<= shift;							\
	if (!core->output.native_endian)				\
		output_core_bswap16(ob, length);			\
	if (nlen > nbuffer_size)					\
	{								\
		nbuffer = g_realloc(nbuffer, nlen);			\
		nbuffer_size = nlen;					\
	}								\
	outptr = (sample_type *)nbuffer;				\
	out_samples = nlen >> shift;					\
	delta = ((length >> shift) << 12) / out_samples;		\
	for (x = 0, i = 0; i < out_samples; i++)			\
	{								\
		gint x1, frac;						\
		x1 = (x >> 12) << 12;					\
		frac = x - x1;						\
		*outptr++ =						\
			(sample_type)					\
			((inptr[x1 >> 12] * ((1 << 12) - frac) +	\
			  inptr[(x1 >> 12) + 1] * frac) >> 12);		\
		x += delta;						\
	}								\
	if (!core->output.native_endian)				\
		output_core_bswap16(nbuffer, nlen);			\
	w = output_core_device_write(core, nbuffer, nlen);		\
} while (0)

int output_core_downsample(output_core *core, gpointer ob, guint length,
			   guint speed, guint espeed)
{
	guint w = 0;
	gpointer nbuffer = core->resample_buffer;
	gint nbuffer_size = core->resample_buffer_size;

	switch (core->output.kind)
	{
		case OUTPUT_SAMPLE_S16:
			if (core->output.channels == 2)
				RESAMPLE_STEREO(gint16);
			else
				RESAMPLE_MONO(gint16);
			break;
		case OUTPUT_SAMPLE_U16:
			if (core->output.channels == 2)
				RESAMPLE_STEREO(guint16);
			else
				RESAMPLE_MONO(guint16);
			break;
		case OUTPUT_SAMPLE_S8:
			if (core->output.channels == 2)
				RESAMPLE_STEREO(gint8);
			else
				RESAMPLE_MONO(gint8);
			break;
		case OUTPUT_SAMPLE_U8:
			if (core->output.channels == 2)
				RESAMPLE_STEREO(guint8);
			else
				RESAMPLE_MONO(guint8);
			break;
	}

	core->resample_buffer = nbuffer;
	core->resample_buffer_size = nbuffer_size;

	return w;
}
