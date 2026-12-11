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
#include "main_internal.h"
#include "playlist_notify.h"
#include "playlistwin_internal.h"

#define NOTIFY_LIST		(1u << 0)
#define NOTIFY_POSITION		(1u << 1)
#define NOTIFY_CLEAR		(1u << 2)
#define NOTIFY_INFO_TEXT	(1u << 3)
#define NOTIFY_SONG_INFO	(1u << 4)
#define NOTIFY_PLAYBACK_START	(1u << 5)
#define NOTIFY_PLAYBACK_STARTED	(1u << 6)

static pthread_t notify_main_thread;
static gboolean notify_main_thread_set;
static GMutex notify_mutex;
static guint notify_pending;
static guint notify_idle;
static int notify_rate, notify_freq, notify_nch;
static gchar *notify_started_filename;
static gint viewport_first, viewport_count;

static gboolean notify_on_main_thread(void)
{
	return notify_main_thread_set &&
		pthread_equal(pthread_self(), notify_main_thread);
}

static void notify_position_dispatch(void)
{
	int pos;

	if (!get_playlist_length())
		return;
	pos = get_playlist_position();
	playlistwin_check_pos_current(pos);
	playlistwin_update_list();
	mainwin_set_info_text();
}

static void notify_playback_started_dispatch(const char *filename)
{
	if (!filename)
		return;
	equalizerwin_load_auto_preset((char *) filename);
	input_set_eq(cfg.equalizer_active, cfg.equalizer_preamp,
		     cfg.equalizer_bands);
}

static void notify_dispatch(guint pending)
{
	if (pending & NOTIFY_CLEAR)
		mainwin_clear_song_info();
	if (pending & NOTIFY_LIST)
		playlistwin_update_list();
	if (pending & NOTIFY_POSITION)
		notify_position_dispatch();
	if (pending & NOTIFY_INFO_TEXT)
		mainwin_set_info_text();
	if (pending & NOTIFY_SONG_INFO)
		mainwin_set_song_info(notify_rate, notify_freq, notify_nch);
	if (pending & NOTIFY_PLAYBACK_START)
	{
		vis_clear_data(mainwin_vis);
		vis_clear_data(playlistwin_vis);
		svis_clear_data(mainwin_svis);
		mainwin_disable_seekbar();
	}
	if (pending & NOTIFY_PLAYBACK_STARTED)
	{
		notify_playback_started_dispatch(notify_started_filename);
		g_free(notify_started_filename);
		notify_started_filename = NULL;
	}
}

static gboolean notify_idle_cb(gpointer data)
{
	guint pending;

	(void) data;

	g_mutex_lock(&notify_mutex);
	pending = notify_pending;
	notify_pending = 0;
	notify_idle = 0;
	g_mutex_unlock(&notify_mutex);

	notify_dispatch(pending);
	return G_SOURCE_REMOVE;
}

static void notify_post(guint event)
{
	if (notify_on_main_thread())
	{
		notify_dispatch(event);
		return;
	}

	g_mutex_lock(&notify_mutex);
	notify_pending |= event;
	if (!notify_idle)
		notify_idle = g_idle_add(notify_idle_cb, NULL);
	g_mutex_unlock(&notify_mutex);
}

void playlist_notify_init(pthread_t main_thread)
{
	notify_main_thread = main_thread;
	notify_main_thread_set = TRUE;
}

void playlist_notify_list(void)
{
	notify_post(NOTIFY_LIST);
}

void playlist_notify_position(void)
{
	notify_post(NOTIFY_POSITION);
}

void playlist_notify_check_position(int pos)
{
	if (pos < 0)
		return;
	if (notify_on_main_thread())
	{
		playlistwin_check_pos_current(pos);
		return;
	}
	g_mutex_lock(&notify_mutex);
	notify_pending |= NOTIFY_POSITION;
	if (!notify_idle)
		notify_idle = g_idle_add(notify_idle_cb, NULL);
	g_mutex_unlock(&notify_mutex);
}

void playlist_notify_clear(void)
{
	notify_post(NOTIFY_CLEAR);
}

void playlist_notify_info_text(void)
{
	notify_post(NOTIFY_INFO_TEXT);
}

void playlist_notify_song_info(int rate, int freq, int nch)
{
	if (notify_on_main_thread())
	{
		mainwin_set_song_info(rate, freq, nch);
		return;
	}

	g_mutex_lock(&notify_mutex);
	notify_rate = rate;
	notify_freq = freq;
	notify_nch = nch;
	notify_pending |= NOTIFY_SONG_INFO;
	if (!notify_idle)
		notify_idle = g_idle_add(notify_idle_cb, NULL);
	g_mutex_unlock(&notify_mutex);
}

void playlist_notify_playback_start(void)
{
	notify_post(NOTIFY_PLAYBACK_START);
}

void playlist_notify_playback_started(const char *filename)
{
	if (notify_on_main_thread())
	{
		notify_playback_started_dispatch(filename);
		return;
	}

	g_mutex_lock(&notify_mutex);
	g_free(notify_started_filename);
	notify_started_filename = g_strdup(filename);
	notify_pending |= NOTIFY_PLAYBACK_STARTED;
	if (!notify_idle)
		notify_idle = g_idle_add(notify_idle_cb, NULL);
	g_mutex_unlock(&notify_mutex);
}

void playlist_notify_set_viewport(int first, int count)
{
	g_atomic_int_set(&viewport_first, first);
	g_atomic_int_set(&viewport_count, count);
}

void playlist_notify_get_viewport(int *first, int *count)
{
	if (first)
		*first = g_atomic_int_get(&viewport_first);
	if (count)
		*count = g_atomic_int_get(&viewport_count);
}
