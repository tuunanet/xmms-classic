/*
 *    Copyright (C) 1999, 2001, 2002,  Espen Skoglund
 *    Copyright (C) 2000-2004  Haavard Kvaalen
 *
 * $Id: id3_frame_text.c,v 1.14 2004/04/04 22:12:01 havard Exp $
 *
 * This program is free software; you can redistribute it and/or
 * modify it under the terms of the GNU General Public License
 * as published by the Free Software Foundation; either version 2
 * of the License, or (at your option) any later version.
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program; if not, write to the Free Software
 * Foundation, Inc., 59 Temple Place - Suite 330, Boston, MA  02111-1307, USA.
 */
#include "config.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "id3.h"
#include "id3_header.h"

#include "libxmms/charset.h"


guint id3_string_size(guint8 encoding, const char* text)
{
	int length = 0;

	switch (encoding)
	{
		case ID3_ENCODING_ISO_8859_1:
		case ID3_ENCODING_UTF8:
			length = strlen(text) + 1;
			break;
		case ID3_ENCODING_UTF16:
		case ID3_ENCODING_UTF16BE:
			while (*text != 0 || *(text + 1) != 0)
			{
				text += 2;
				length += 2;
			}
			length += 2;
			break;
	}
	return length;
}

char* id3_string_decode(guint8 encoding, const char* text)
{
	switch (encoding)
	{
		case ID3_ENCODING_ISO_8859_1:
			return g_strdup(text);
		case ID3_ENCODING_UTF8:
			return xmms_charset_from_utf8(text);
		case ID3_ENCODING_UTF16:
			return convert_from_utf16(text);
		case ID3_ENCODING_UTF16BE:
			return convert_from_utf16be(text);
		default:
			return NULL;
	}
}


gint8 id3_get_encoding(struct id3_frame *frame)
{
	if (!id3_frame_is_text(frame) &&
	    frame->fr_desc->fd_id != ID3_WXXX &&
	    frame->fr_desc->fd_id != ID3_IPLS &&
	    frame->fr_desc->fd_id != ID3_USLT &&
	    frame->fr_desc->fd_id != ID3_SYLT &&
	    frame->fr_desc->fd_id != ID3_COMM &&
	    frame->fr_desc->fd_id != ID3_APIC &&
	    frame->fr_desc->fd_id != ID3_GEOB &&
	    frame->fr_desc->fd_id != ID3_USER &&
	    frame->fr_desc->fd_id != ID3_OWNE &&
	    frame->fr_desc->fd_id != ID3_COMR)
		return -1;

	if (id3_decompress_frame(frame) == -1)
		return -1;

	return *(gint8 *) frame->fr_data;
}


int id3_set_encoding(struct id3_frame *frame, gint8 encoding)
{
	if (frame->fr_desc->fd_idstr[0] != 'T' &&
	    frame->fr_desc->fd_id != ID3_WXXX &&
	    frame->fr_desc->fd_id != ID3_IPLS &&
	    frame->fr_desc->fd_id != ID3_USLT &&
	    frame->fr_desc->fd_id != ID3_SYLT &&
	    frame->fr_desc->fd_id != ID3_COMM &&
	    frame->fr_desc->fd_id != ID3_APIC &&
	    frame->fr_desc->fd_id != ID3_GEOB &&
	    frame->fr_desc->fd_id != ID3_USER &&
	    frame->fr_desc->fd_id != ID3_OWNE &&
	    frame->fr_desc->fd_id != ID3_COMR)
		return -1;

	if (id3_decompress_frame(frame) == -1)
		return -1;

	if (*(gint8 *) frame->fr_data != encoding)
		return -1;

	*(gint8 *) frame->fr_data = encoding;
	return 0;
}


char *id3_get_text(struct id3_frame *frame)
{
	int offset = 0;
	if (frame->fr_desc->fd_idstr[0] != 'T')
		return NULL;

	if (id3_decompress_frame(frame) == -1)
		return NULL;

	if (frame->fr_desc->fd_id == ID3_TXXX)
	{
		offset = id3_string_size(ID3_TEXT_FRAME_ENCODING(frame),
					 ID3_TEXT_FRAME_PTR(frame));
		if (offset >= frame->fr_size)
			return NULL;
	}

	return id3_string_decode(ID3_TEXT_FRAME_ENCODING(frame),
				 ID3_TEXT_FRAME_PTR(frame) + offset);
}


char *id3_get_text_desc(struct id3_frame *frame)
{
	if (frame->fr_desc->fd_idstr[0] != 'T')
		return NULL;

	if (frame->fr_desc->fd_id != ID3_TXXX)
		return frame->fr_desc->fd_description;

	if (id3_decompress_frame(frame) == -1)
		return NULL;

	return id3_string_decode(ID3_TEXT_FRAME_ENCODING(frame),
				 ID3_TEXT_FRAME_PTR(frame));
}


int id3_get_text_number(struct id3_frame *frame)
{
	int number = 0;
	char* number_str;

	if (id3_decompress_frame(frame) == -1)
		return -1;

	number_str = id3_string_decode(ID3_TEXT_FRAME_ENCODING(frame),
				       ID3_TEXT_FRAME_PTR(frame));

	if (number_str != NULL)
	{
		sscanf(number_str, "%d", &number);
		g_free(number_str);
	}

	return number;
}


int id3_set_text(struct id3_frame *frame, char *text)
{
	if (frame->fr_desc->fd_idstr[0] != 'T')
		return -1;

	id3_frame_clear_data(frame);

	frame->fr_raw_size = strlen(text) + 1;
	frame->fr_raw_data = g_malloc(frame->fr_raw_size + 1);

	*(gint8 *) frame->fr_raw_data = ID3_ENCODING_ISO_8859_1;
	memcpy((char *) frame->fr_raw_data + 1, text, frame->fr_raw_size);

	frame->fr_altered = 1;
	frame->fr_owner->id3_altered = 1;

	frame->fr_data = frame->fr_raw_data;
	frame->fr_size = frame->fr_raw_size;

	return 0;
}


int id3_set_text_number(struct id3_frame *frame, int number)
{
	char buf[64];
	int pos;
	char *text;

	if (frame->fr_desc->fd_idstr[0] != 'T')
		return -1;

	id3_frame_clear_data(frame);

	pos = 0;
	while (number > 0 && pos < 64)
	{
		buf[pos++] = (number % 10) + '0';
		number /= 10;
	}
	if (pos == 64)
		return -1;
	if (pos == 0)
		buf[pos++] = '0';

	frame->fr_raw_size = pos + 1;
	frame->fr_raw_data = g_malloc(frame->fr_raw_size + 1);

	*(gint8 *) frame->fr_raw_data = ID3_ENCODING_ISO_8859_1;
	text = (char *) frame->fr_raw_data + 1;
	while (--pos >= 0)
		*text++ = buf[pos];
	*text = '\0';

	frame->fr_altered = 1;
	frame->fr_owner->id3_altered = 1;

	frame->fr_data = frame->fr_raw_data;
	frame->fr_size = frame->fr_raw_size;

	return 0;
}

gboolean id3_frame_is_text(struct id3_frame *frame)
{
	if (frame && frame->fr_desc &&
	    (frame->fr_desc->fd_idstr[0] == 'T' ||
	     frame->fr_desc->fd_idstr[0] == 'W'))
		return TRUE;
	return FALSE;
}

char *id3_get_comment(struct id3_frame *frame)
{
	int offset;
	if (frame->fr_desc->fd_id != ID3_COMM)
		return NULL;

	if (id3_decompress_frame(frame) == -1)
		return NULL;

	if (frame->fr_size < 5)
		return NULL;

	offset = 3;

	offset += id3_string_size(ID3_TEXT_FRAME_ENCODING(frame),
				  ID3_TEXT_FRAME_PTR(frame) + offset);
	if (offset >= frame->fr_size)
		return NULL;

	return id3_string_decode(ID3_TEXT_FRAME_ENCODING(frame),
				 ID3_TEXT_FRAME_PTR(frame) + offset);
}
