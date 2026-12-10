/*
 *    Copyright (C) 1999-2000, 2001,  Espen Skoglund
 *    Copyright (C) 1999-2004  Haavard Kvaalen
 *
 * $Id: id3_frame.c,v 1.21 2004/04/04 16:14:31 havard Exp $
 *
 * This program is free software; you can redistribute it and/or
 * modify it under the terms of the GNU General Public License
 * as published by the Free Software Foundation; either version 2
 * of the License, or (at your option) any later version.
 *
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

#ifdef HAVE_LIBZ
#include <zlib.h>
#endif
#include <glib.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <stdarg.h>

#include "id3.h"
#include "id3_header.h"

static void* id3_frame_get_dataptr(struct id3_frame *frame);
static int id3_frame_get_size(struct id3_frame *frame);
static int id3_read_frame_v22(struct id3_tag *id3);


static struct id3_framedesc framedesc[] = {
	{ID3_AENC, "AENC", "Audio encryption"},
	{ID3_APIC, "APIC", "Attached picture"},
	{ID3_ASPI, "ASPI", "Audio seek point index"},

	{ID3_COMM, "COMM", "Comments"},
	{ID3_COMR, "COMR", "Commercial frame"},

	{ID3_ENCR, "ENCR", "Encryption method registration"},
	{ID3_EQUA, "EQUA", "Equalization"},
	{ID3_EQU2, "EQU2", "Equalization (2)"},
	{ID3_ETCO, "ETCO", "Event timing codes"},

	{ID3_GEOB, "GEOB", "General encapsulated object"},
	{ID3_GRID, "GRID", "Group identification registration"},

	{ID3_IPLS, "IPLS", "Involved people list"},

	{ID3_LINK, "LINK", "Linked information"},

	{ID3_MCDI, "MCDI", "Music CD identifier"},
	{ID3_MLLT, "MLLT", "MPEG location lookup table"},

	{ID3_OWNE, "OWNE", "Ownership frame"},

	{ID3_PRIV, "PRIV", "Private frame"},
	{ID3_PCNT, "PCNT", "Play counter"},
	{ID3_POPM, "POPM", "Popularimeter"},
	{ID3_POSS, "POSS", "Position synchronisation frame"},

	{ID3_RBUF, "RBUF", "Recommended buffer size"},
	{ID3_RVAD, "RVAD", "Relative volume adjustment"},
	{ID3_RVA2, "RVA2", "RVA2 Relative volume adjustment (2)"},
	{ID3_RVRB, "RVRB", "Reverb"},

	{ID3_SEEK, "SEEK", "Seek frame"},
	{ID3_SIGN, "SIGN", "Signature frame"},
	{ID3_SYLT, "SYLT", "Synchronized lyric/text"},
	{ID3_SYTC, "SYTC", "Synchronized tempo codes"},

	{ID3_TALB, "TALB", "Album/Movie/Show title"},
	{ID3_TBPM, "TBPM", "BPM (beats per minute)"},
	{ID3_TCOM, "TCOM", "Composer"},
	{ID3_TCON, "TCON", "Content type"},
	{ID3_TCOP, "TCOP", "Copyright message"},
	{ID3_TDAT, "TDAT", "Date"},
	{ID3_TDEN, "TDEN", "Encoding time"},
	{ID3_TDLY, "TDLY", "Playlist delay"},
	{ID3_TDOR, "TDOR", "Original release time"},
	{ID3_TDRC, "TDRC", "Recording time"},
	{ID3_TDRL, "TDRL", "Release time"},
	{ID3_TDTG, "TDTG", "Tagging time"},

	{ID3_TENC, "TENC", "Encoded by"},
	{ID3_TEXT, "TEXT", "Lyricist/Text writer"},
	{ID3_TFLT, "TFLT", "File type"},
	{ID3_TIME, "TIME", "Time"},
	{ID3_TIPL, "TIPL", "Involved people list"},
	{ID3_TIT1, "TIT1", "Content group description"},
	{ID3_TIT2, "TIT2", "Title/songname/content description"},
	{ID3_TIT3, "TIT3", "Subtitle/Description refinement"},
	{ID3_TKEY, "TKEY", "Initial key"},
	{ID3_TLAN, "TLAN", "Language(s)"},
	{ID3_TLEN, "TLEN", "Length"},
	{ID3_TMCL, "TMCL", "Musician credits list"},
	{ID3_TMOO, "TMOO", "Mood"},
	{ID3_TMED, "TMED", "Media type"},
	{ID3_TOAL, "TOAL", "Original album/movie/show title"},
	{ID3_TOFN, "TOFN", "Original filename"},
	{ID3_TOLY, "TOLY", "Original lyricist(s)/text writer(s)"},
	{ID3_TOPE, "TOPE", "Original artist(s)/performer(s)"},
	{ID3_TORY, "TORY", "Original release year"},
	{ID3_TOWN, "TOWN", "File owner/licensee"},
	{ID3_TPE1, "TPE1", "Lead performer(s)/Soloist(s)"},
	{ID3_TPE2, "TPE2", "Band/orchestra/accompaniment"},
	{ID3_TPE3, "TPE3", "Conductor/performer refinement"},
	{ID3_TPE4, "TPE4", "Interpreted, remixed, or otherwise modified by"},
	{ID3_TPOS, "TPOS", "Part of a set"},
	{ID3_TPRO, "TPRO", "Produced notice"},
	{ID3_TPUB, "TPUB", "Publisher"},
	{ID3_TRCK, "TRCK", "Track number/Position in set"},
	{ID3_TRDA, "TRDA", "Recording dates"},
	{ID3_TRSN, "TRSN", "Internet radio station name"},
	{ID3_TRSO, "TRSO", "Internet radio station owner"},
	{ID3_TSIZ, "TSIZ", "Size"},
	{ID3_TSOA, "TSOA", "Album sort order"},
	{ID3_TSOP, "TSOP", "Performer sort order"},
	{ID3_TSOT, "TSOT", "Title sort order"},

	{ID3_TSRC, "TSRC", "ISRC (international standard recording code)"},
	{ID3_TSSE, "TSSE", "Software/Hardware and settings used for encoding"},
	{ID3_TSST, "TSST", "Set subtitle"},
	{ID3_TYER, "TYER", "Year"},
	{ID3_TXXX, "TXXX", "User defined text information frame"},

	{ID3_UFID, "UFID", "Unique file identifier"},
	{ID3_USER, "USER", "Terms of use"},
	{ID3_USLT, "USLT", "Unsychronized lyric/text transcription"},

	{ID3_WCOM, "WCOM", "Commercial information"},
	{ID3_WCOP, "WCOP", "Copyright/Legal information"},
	{ID3_WOAF, "WOAF", "Official audio file webpage"},
	{ID3_WOAR, "WOAR", "Official artist/performer webpage"},
	{ID3_WOAS, "WOAS", "Official audio source webpage"},
	{ID3_WORS, "WORS", "Official internet radio station homepage"},
	{ID3_WPAY, "WPAY", "Payment"},
	{ID3_WPUB, "WPUB", "Publishers official webpage"},
	{ID3_WXXX, "WXXX", "User defined URL link frame"},
};

struct id3_framedesc22 {
	guint32 fd_v22, fd_v24;
};

static struct id3_framedesc22 framedesc22[] = {
	{ID3_BUF, ID3_RBUF},

	{ID3_CNT, ID3_PCNT},
	{ID3_COM, ID3_COMM},
	{ID3_CRA, ID3_AENC},
	{ID3_CRM, 0},

	{ID3_ETC, ID3_ETCO},
	{ID3_EQU, 0},

	{ID3_GEO, ID3_GEOB},

	{ID3_IPL, 0},

	{ID3_LNK, 0},

	{ID3_MCI, ID3_MCDI},
	{ID3_MLL, ID3_MLLT},

	{ID3_PIC, 0},
	{ID3_POP, ID3_POPM},

	{ID3_REV, ID3_RVRB},
	{ID3_RVA, 0},

	{ID3_SLT, ID3_SYLT},
	{ID3_STC, ID3_SYTC},

	{ID3_TAL, ID3_TALB},
	{ID3_TBP, ID3_TBPM},
	{ID3_TCM, ID3_TCOM},
	{ID3_TCO, ID3_TCON},
	{ID3_TCR, ID3_TCOP},
	{ID3_TDA, 0},
	{ID3_TDY, ID3_TDLY},
	{ID3_TEN, ID3_TENC},
	{ID3_TFT, ID3_TFLT},
	{ID3_TIM, 0},
	{ID3_TKE, ID3_TKEY},
	{ID3_TLA, ID3_TLAN},
	{ID3_TLE, ID3_TLEN},
	{ID3_TMT, ID3_TMED},
	{ID3_TOA, ID3_TOPE},
	{ID3_TOF, ID3_TOFN},
	{ID3_TOL, ID3_TOLY},
	{ID3_TOR, ID3_TDOR},
	{ID3_TOT, ID3_TOAL},
	{ID3_TP1, ID3_TPE1},
	{ID3_TP2, ID3_TPE2},
	{ID3_TP3, ID3_TPE3},
	{ID3_TP4, ID3_TPE4},
	{ID3_TPA, ID3_TPOS},
	{ID3_TPB, ID3_TPUB},
	{ID3_TRC, ID3_TSRC},
	{ID3_TRD, 0},
	{ID3_TRK, ID3_TRCK},
	{ID3_TSI, 0},
	{ID3_TSS, ID3_TSSE},
	{ID3_TT1, ID3_TIT1},
	{ID3_TT2, ID3_TIT2},
	{ID3_TT3, ID3_TIT3},
	{ID3_TXT, ID3_TEXT},
	{ID3_TXX, ID3_TXXX},
	{ID3_TYE, ID3_TDRC},

	{ID3_UFI, ID3_UFID},
	{ID3_ULT, ID3_USLT},

	{ID3_WAF, ID3_WOAF},
	{ID3_WAR, ID3_WOAR},
	{ID3_WAS, ID3_WOAS},
	{ID3_WCM, ID3_WCOM},
	{ID3_WCP, ID3_WCOP},
	{ID3_WPB, ID3_WPUB},
	{ID3_WXX, ID3_WXXX},
};

static struct id3_framedesc *find_frame_description(guint32 id)
{
	int i;
	for (i = 0; i < sizeof(framedesc) / sizeof(struct id3_framedesc); i++)
		if (framedesc[i].fd_id == id)
			return &framedesc[i];
	return NULL;
}


int id3_read_frame(struct id3_tag *id3)
{
	struct id3_frame *frame;
	guint32 id;
	guint8 *buf;

	if (id3->id3_version == 2)
		return id3_read_frame_v22(id3);

	buf = id3->id3_read(id3, NULL, ID3_FRAMEHDR_SIZE);
	if (buf == NULL)
		return -1;

	if (!((buf[0] >= '0' && buf[0] <= '9') || (buf[0] >= 'A' && buf[0] <= 'Z')))
	{
		id3->id3_seek(id3, id3->id3_tagsize - id3->id3_pos);
		return 0;
	}
	id = ID3_FRAME_ID(buf[0], buf[1], buf[2], buf[3]);

	frame = g_malloc0(sizeof(*frame));

	frame->fr_owner = id3;
	if (id3->id3_version == 4)
	{
		if ((buf[4] | buf[5] | buf[6] | buf[7]) & 0x80)
		{
			g_free(frame);
			return -1;
		}
		frame->fr_raw_size = ID3_GET_SIZE28(buf[4], buf[5],
						       buf[6], buf[7]);
	}
	else
		frame->fr_raw_size = (guint32) buf[4] << 24 |
				     (guint32) buf[5] << 16 |
				     (guint32) buf[6] << 8 | buf[7];
	if (frame->fr_raw_size > 1000000)
	{
		g_free(frame);
		return -1;
	}
	frame->fr_flags = buf[8] << 8 | buf[9];


	frame->fr_desc = find_frame_description(id);

	if (frame->fr_desc == NULL)
	{
		if (id3->id3_seek(id3, frame->fr_raw_size) < 0)
		{
			g_free(frame);
			return -1;
		}
		g_free(frame);
		return 0;
	}


	frame->fr_raw_data = g_malloc0(frame->fr_raw_size + 2);
	if (id3->id3_read(id3, frame->fr_raw_data, frame->fr_raw_size) == NULL)
	{
		g_free(frame->fr_raw_data);
		g_free(frame);
		return -1;
	}

	id3->id3_frame = g_list_append(id3->id3_frame, frame);

	if (frame->fr_flags & ID3_FHFLAG_COMPRESS)
		return 0;

	frame->fr_data = id3_frame_get_dataptr(frame);
	frame->fr_size = id3_frame_get_size(frame);

	return 0;
}


struct id3_frame *id3_get_frame(struct id3_tag *id3, guint32 type, int num)
{
	GList *node;

	for (node = id3->id3_frame; node != NULL; node = node->next)
	{
		struct id3_frame *fr = node->data;
		if (fr->fr_desc && fr->fr_desc->fd_id == type)
		{
			if (--num <= 0)
				return fr;
		}
	}
	return NULL;
}

static int decompress_frame(struct id3_frame *frame)
{
#ifdef HAVE_LIBZ
	z_stream z;
	int r;

	frame->fr_size_z = g_ntohl(*((guint32 *) frame->fr_raw_data));
	if (frame->fr_size_z < 0 || frame->fr_size_z > 1000000)
		return -1;

	frame->fr_data_z = g_malloc(frame->fr_size_z +
				    (id3_frame_is_text(frame) ? 2 : 0));

	z.next_in = id3_frame_get_dataptr(frame);
	z.avail_in = id3_frame_get_size(frame);
	z.zalloc = NULL;
	z.zfree = NULL;
	z.opaque = NULL;

	r = inflateInit(&z);
	switch (r)
	{
		case Z_OK:
			break;
		case Z_MEM_ERROR:
			id3_error(frame->fr_owner, "zlib - no memory");
			goto Error_init;
		case Z_VERSION_ERROR:
			id3_error(frame->fr_owner, "zlib - invalid version");
			goto Error_init;
		default:
			id3_error(frame->fr_owner, "zlib - unknown error");
			goto Error_init;
	}

	z.next_out = frame->fr_data_z;
	z.avail_out = frame->fr_size_z;
	r = inflate(&z, Z_SYNC_FLUSH);
	switch (r)
	{
		case Z_STREAM_END:
			break;
		case Z_OK:
			if (z.avail_in == 0)
				break;
			id3_error(frame->fr_owner, "zlib - buffer exhausted");
			goto Error_inflate;
		default:
			id3_error(frame->fr_owner, "zlib - unknown error");
			goto Error_inflate;
	}

	r = inflateEnd(&z);
	if (r != Z_OK)
		id3_error(frame->fr_owner, "zlib - inflateEnd error");

	if (id3_frame_is_text(frame))
	{
		((char *) frame->fr_data_z)[frame->fr_size_z] = 0;
		((char *) frame->fr_data_z)[frame->fr_size_z + 1] = 0;
	}
	frame->fr_data = frame->fr_data_z;
	frame->fr_size = frame->fr_size_z + (id3_frame_is_text(frame) ? 2 : 0);

	return 0;

 Error_inflate:
	r = inflateEnd(&z);
 Error_init:
	g_free(frame->fr_data_z);
	frame->fr_data_z = NULL;
#endif
	return -1;
}

int id3_decompress_frame(struct id3_frame *frame)
{
	if (!(frame->fr_flags & ID3_FHFLAG_COMPRESS))
		return 0;
	if (frame->fr_data_z)
		return 0;
	return decompress_frame(frame);
}


int id3_delete_frame(struct id3_frame *frame)
{
	GList *list = frame->fr_owner->id3_frame;
	int ret;

	if (g_list_find(list, frame) != NULL)
	{
		ret = -1;
	}
	else
	{
		list = g_list_remove(list, frame);
		frame->fr_owner->id3_altered = 1;
		ret = 0;
	}

	if (frame->fr_raw_data)
		g_free(frame->fr_raw_data);
	if (frame->fr_data_z)
		g_free(frame->fr_data_z);
	g_free(frame);

	return ret;
}


struct id3_frame *id3_add_frame(struct id3_tag *id3, guint32 type)
{
	struct id3_frame *frame;
	int i;

	frame = g_malloc0(sizeof(*frame));

	frame->fr_owner = id3;

	for (i = 0; i < sizeof(framedesc) / sizeof(struct id3_framedesc); i++)
	{
		if (framedesc[i].fd_id == type)
		{
			frame->fr_desc = &framedesc[i];
			break;
		}
	}

	id3->id3_frame = g_list_append(id3->id3_frame, frame);
	id3->id3_altered = 1;

	return frame;
}


void id3_destroy_frames(struct id3_tag *id)
{
	GList *node;

	for (node = id->id3_frame; node != NULL; node = node->next)
	{
		struct id3_frame *frame = node->data;
		if (frame->fr_raw_data)
			g_free(frame->fr_raw_data);
		if (frame->fr_data_z)
			g_free(frame->fr_data_z);
		g_free(frame);
	}
	g_list_free(id->id3_frame);
	id->id3_frame = NULL;
}

static int id3_frame_extra_headers(struct id3_frame *frame)
{
	int retv = 0;
	if (frame->fr_flags & ID3_FHFLAG_COMPRESS)
		retv += 4;
	if (frame->fr_flags & ID3_FHFLAG_ENCRYPT)
		retv += 1;

	if (frame->fr_flags & ID3_FHFLAG_GROUP)
		retv += 1;

	return retv;
}

static void* id3_frame_get_dataptr(struct id3_frame *frame)
{
	char *ptr = frame->fr_raw_data;

	ptr += id3_frame_extra_headers(frame);

	return ptr;
}

static int id3_frame_get_size(struct id3_frame *frame)
{
	return frame->fr_raw_size - id3_frame_extra_headers(frame);
}

void id3_frame_clear_data(struct id3_frame *frame)
{
	if (frame->fr_raw_data)
		g_free(frame->fr_raw_data);
	if (frame->fr_data_z)
		g_free(frame->fr_data_z);
	frame->fr_raw_data = NULL;
	frame->fr_raw_size = 0;
	frame->fr_data = NULL;
	frame->fr_size = 0;
	frame->fr_data_z = NULL;
	frame->fr_size_z = 0;
}

static guint32 find_v24_id(guint32 v22)
{
	int i;
	for (i = 0; i < sizeof(framedesc22) / sizeof(framedesc22[0]); i++)
		if (framedesc22[i].fd_v22 == v22)
			return framedesc22[i].fd_v24;

	return 0;
}

static int id3_read_frame_v22(struct id3_tag *id3)
{
	struct id3_frame *frame;
	guint32 id, idv24;
	guint8 *buf;
	int size;

	buf = id3->id3_read(id3, NULL, ID3_FRAMEHDR_SIZE_22);
	if (buf == NULL)
		return -1;

	if (!((buf[0] >= '0' && buf[0] <= '9') || (buf[0] >= 'A' && buf[0] <= 'Z')))
	{
		id3->id3_seek(id3, id3->id3_tagsize - id3->id3_pos);
		return 0;
	}

	id = ID3_FRAME_ID_22(buf[0], buf[1], buf[2]);
	size = buf[3] << 16 | buf[4] << 8 | buf[5];

	if ((idv24 = find_v24_id(id)) == 0)
	{
		if (id3->id3_seek(id3, size) < 0)
			return -1;
		return 0;
	}

	frame = g_malloc0(sizeof(*frame));

	frame->fr_owner = id3;
	frame->fr_raw_size = size;
	if (frame->fr_raw_size < 0 || frame->fr_raw_size > 1000000)
	{
		g_free(frame);
		return -1;
	}

	frame->fr_desc = find_frame_description(idv24);

	frame->fr_raw_data = g_malloc0(frame->fr_raw_size + 2);
	if (id3->id3_read(id3, frame->fr_raw_data, frame->fr_raw_size) == NULL)
	{
		g_free(frame->fr_raw_data);
		g_free(frame);
		return -1;
	}

	id3->id3_frame = g_list_append(id3->id3_frame, frame);

	frame->fr_data = frame->fr_raw_data;
	frame->fr_size = frame->fr_raw_size;

	return 0;
}
