/*  XMMS - Cross-platform multimedia player
 *  Copyright (C) 1998-2003  Peter Alm, Mikael Alm, Olle Hallnas,
 *                           Thomas Nilsson and 4Front Technologies
 *  Copyright (C) 1999-2006  Haavard Kvaalen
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
#include "xmms.h"
#include "playlist_internal.h"
#include <time.h>
#include "libxmms/util.h"
#include "libxmms/charset.h"
#include <sys/stat.h>
#include <unistd.h>

GList *get_playlist(void)
{
	return playlist;
}

GList *get_queue(void)
{
	return queued_list;
}

int __get_playlist_position(void)
{
	if (playlist && playlist_current_locked())
		return g_list_index(playlist, playlist_current_locked());
	return 0;
}

int get_playlist_position(void)
{
	int retval;

	PL_LOCK();
	retval = __get_playlist_position();
	PL_UNLOCK();

	return retval;
}

char * playlist_get_filename(int pos)
{
	char *ret;
	PlaylistEntry *entry;
	GList *node;

	PL_LOCK();
	if (!playlist)
	{
		PL_UNLOCK();
		return NULL;
	}
	node = g_list_nth(playlist, pos);
	if (!node)
	{
		PL_UNLOCK();
		return NULL;
	}
	entry = node->data;

	ret = g_strdup(entry->filename);
	PL_UNLOCK();

	return ret;
}

char * playlist_get_songtitle(int pos)
{
	char *title = NULL, *filename;
	PlaylistEntry *entry;
	GList *node;

	PL_LOCK();
	if (!playlist)
	{
		PL_UNLOCK();
		return NULL;
	}
	node = g_list_nth(playlist, pos);
	if (!node)
	{
		PL_UNLOCK();
		return NULL;
	}
	entry = node->data;

	filename = g_strdup(entry->filename);

	if (entry->title == NULL && entry->length == -1)
	{
		if (playlist_get_info_entry(entry))
			title = g_strdup(entry->title);

		PL_UNLOCK();
	}
	else
	{
		title = g_strdup(entry->title);
		PL_UNLOCK();
	}

	if (title == NULL)
		title = g_strdup(g_basename(filename));

	g_free(filename);

	return title;
}

int playlist_get_songtime(int pos)
{
	int retval = -1;
	PlaylistEntry *entry;
	GList *node;

	PL_LOCK();
	if (!playlist)
	{
		PL_UNLOCK();
		return -1;
	}
	node = g_list_nth(playlist, pos);
	if (!node)
	{
		PL_UNLOCK();
		return -1;
	}
	entry = node->data;

	if (entry->title == NULL && entry->length == -1)
	{
		if (playlist_get_info_entry(entry))
			retval = entry->length;

		PL_UNLOCK();
	}
	else
	{
		retval = entry->length;
		PL_UNLOCK();
	}

	return retval;
}

char *playlist_get_info_text(void)
{
	char *text, *title, *tmp, *numbers, *length;

	PL_LOCK();
	if (!playlist_current_locked())
	{
		PL_UNLOCK();
		return NULL;
	}

	if (playlist_current_locked()->title)
		title = playlist_current_locked()->title;
	else
		title = g_basename(playlist_current_locked()->filename);


	if (cfg.show_numbers_in_pl)
		numbers = g_strdup_printf("%d. ", __get_playlist_position() + 1);
	else
		numbers = g_strdup("");

	if (playlist_current_locked()->length != -1)
		length = g_strdup_printf(" (%d:%-2.2d)",
					 playlist_current_locked()->length / 60000,
					 (playlist_current_locked()->length / 1000) % 60);
	else
		length = g_strdup("");

	text = g_strdup_printf("%s%s%s", numbers, title, length);
	g_free(numbers);
	g_free(length);

	PL_UNLOCK();

	if (cfg.convert_underscore)
		while ((tmp = strchr(text, '_')) != NULL)
			*tmp = ' ';
	if (cfg.convert_twenty)
		while ((tmp = strstr(text, "%20")) != NULL)
		{
			char *tmp2;
			tmp2 = tmp + 3;
			*(tmp++) = ' ';
			while (*tmp2)
				*(tmp++) = *(tmp2++);
			*tmp = '\0';
		}

	return text;
}
