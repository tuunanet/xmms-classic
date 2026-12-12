/*  XMMS - Cross-platform multimedia player
 *  Copyright (C) 1998-2004  Peter Alm, Mikael Alm, Olle Hallnas,
 *                           Thomas Nilsson and 4Front Technologies
 *  Copyright (C) 1999-2004  Haavard Kvaalen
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
#if defined(HAVE_CONFIG_H)
#include "config.h"
#endif

#include <glib.h>
#include <errno.h>
#include <string.h>
#include "xmmsctrl.h"
#include "ctrlproto.h"
#include "xmmsctrl_internal.h"

#ifdef HAVE_UNISTD_H
#include <unistd.h>
#endif

/*
 * One command is one connection: send the request, read the reply, then
 * read the server's ack. The codec owns the framing; this helper owns the
 * session dance.
 */
gboolean xmms_ctrl_client_request(int session, guint32 cmd, const void *arg,
				  guint32 arg_length, gpointer *reply,
				  guint32 *reply_length)
{
	ServerPktHeader pkt_hdr;
	gpointer data = NULL;
	gint fd;

	if ((fd = xmms_connect_to_session(session)) == -1)
		return FALSE;
	if (!xmms_ctrl_send_request(fd, cmd, arg, arg_length))
	{
		close(fd);
		return FALSE;
	}
	if (reply && !xmms_ctrl_recv_reply(fd, &pkt_hdr, &data))
	{
		close(fd);
		return FALSE;
	}
	xmms_ctrl_recv_ack(fd);
	close(fd);
	if (reply)
	{
		*reply = data;
		if (reply_length)
			*reply_length = pkt_hdr.data_length;
	}
	return TRUE;
}

void xmms_ctrl_client_send_guint32(int session, guint32 cmd, guint32 val)
{
	xmms_ctrl_client_request(session, cmd, &val, sizeof (guint32), NULL, NULL);
}

void xmms_ctrl_client_send_boolean(int session, guint32 cmd, gboolean val)
{
	xmms_ctrl_client_request(session, cmd, &val, sizeof (gboolean), NULL, NULL);
}

void xmms_ctrl_client_send_gfloat(int session, guint32 cmd, float value)
{
	xmms_ctrl_client_request(session, cmd, &value, sizeof (float), NULL, NULL);
}

void xmms_ctrl_client_send_string(int session, guint32 cmd, char * string)
{
	xmms_ctrl_client_request(session, cmd, string,
				 string ? strlen(string) + 1 : 0, NULL, NULL);
}

gboolean xmms_ctrl_client_cmd(int session, guint32 cmd)
{
	return xmms_ctrl_client_request(session, cmd, NULL, 0, NULL, NULL);
}

gboolean xmms_ctrl_client_get_gboolean(int session, int cmd)
{
	gpointer data = NULL;
	gboolean ret = FALSE;

	if (xmms_ctrl_client_request(session, cmd, NULL, 0, &data, NULL) && data)
	{
		ret = *((gboolean *) data);
		g_free(data);
	}
	return ret;
}

gint xmms_ctrl_client_get_gint(int session, int cmd)
{
	gpointer data = NULL;
	gint ret = 0;

	if (xmms_ctrl_client_request(session, cmd, NULL, 0, &data, NULL) && data)
	{
		ret = *((gint *) data);
		g_free(data);
	}
	return ret;
}

gint xmms_ctrl_client_get_gint_pos(int session, int cmd, guint32 pos)
{
	gpointer data = NULL;
	gint ret = 0;

	if (xmms_ctrl_client_request(session, cmd, &pos, sizeof (guint32), &data, NULL) && data)
	{
		ret = *((gint *) data);
		g_free(data);
	}
	return ret;
}

gfloat xmms_ctrl_client_get_gfloat(int session, int cmd)
{
	gpointer data = NULL;
	gfloat ret = 0.0;

	if (xmms_ctrl_client_request(session, cmd, NULL, 0, &data, NULL) && data)
	{
		ret = *((gfloat *) data);
		g_free(data);
	}
	return ret;
}

char *xmms_ctrl_client_get_string(int session, int cmd)
{
	gpointer data = NULL;

	if (!xmms_ctrl_client_request(session, cmd, NULL, 0, &data, NULL))
		return NULL;
	return data;
}

char *xmms_ctrl_client_get_string_pos(int session, int cmd, guint32 pos)
{
	gpointer data = NULL;

	if (!xmms_ctrl_client_request(session, cmd, &pos, sizeof (guint32), &data, NULL))
		return NULL;
	return data;
}
