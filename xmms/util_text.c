/*  XMMS - Cross-platform multimedia player
 *  Copyright (C) 1998-2001  Peter Alm, Mikael Alm, Olle Hallnas,
 *                           Thomas Nilsson and 4Front Technologies
 *  Copyright (C) 1999-2006  Haavard Kvaalen <havardk@xmms.org>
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
#include "util_text.h"

#include <string.h>

gchar *util_filter_text(const gchar *text)
{
	static const struct
	{
		const gchar from[3];
		const char to;
	} map[] = {
		{ "\xe2\x80\x98", '\'' },
		{ "\xe2\x80\x99", '\'' },
		{ "\xe2\x80\x9a", ','  },
		{ "\xe2\x80\x9c", '"'  },
		{ "\xe2\x80\x9d", '"'  },
		{ "\xe2\x80\x9e", '"'  },
		{ "\xe2\x80\x93", '-'  },
		{ "\xe2\x80\x94", '-'  },
		{ "\xe2\x88\x92", '-'  },
	};
	GString *out;
	const guchar *p;
	gboolean replaced;
	guint i;

	if (!text)
		return NULL;

	out = g_string_sized_new(strlen(text) + 8);
	for (p = (const guchar *) text; *p; p++)
	{
		replaced = FALSE;
		if (*p == 0xe2 && p[1] && p[2])
		{
			if (!memcmp(p, "\xe2\x80\xa6", 3))
			{
				g_string_append(out, "...");
				p += 2;
				continue;
			}
			for (i = 0; i < G_N_ELEMENTS(map); i++)
			{
				if (!memcmp(p, map[i].from, 3))
				{
					g_string_append_c(out, map[i].to);
					p += 2;
					replaced = TRUE;
					break;
				}
			}
		}
		if (!replaced)
			g_string_append_c(out, *p);
	}
	return g_string_free(out, FALSE);
}
