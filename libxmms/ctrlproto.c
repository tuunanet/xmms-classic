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
#include "ctrlproto.h"

#ifdef HAVE_UNISTD_H
#include <unistd.h>
#endif

int xmms_ctrl_read_all(int fd, void *buf, size_t count)
{
	size_t left = count;
	int r;

	do {
		r = read(fd, buf, left);
		if (r < 0)
			return -1;
		left -= r;
		buf = (char *)buf + r;
	} while (left > 0 && r > 0);
	return count - left;
}

int xmms_ctrl_write_all(int fd, const void *buf, size_t count)
{
	size_t left = count;

	do {
		int written = write(fd, buf, left);

		if (written < 0)
		{
			g_warning("xmms_ctrl_write_all(): Failed to send data: %s",
				  strerror(errno));
			return -1;
		}
		left -= written;
		buf = (const char *)buf + written;
	} while (left > 0);
	return count;
}

static gboolean ctrl_write_frame(int fd, const void *header, size_t header_length,
				 const void *data, guint32 length)
{
	if (xmms_ctrl_write_all(fd, header, header_length) < 0)
		return FALSE;
	if (data && length > 0)
		return xmms_ctrl_write_all(fd, data, length) >= 0;
	return TRUE;
}

gboolean xmms_ctrl_send_request(int fd, guint16 command, const void *data, guint32 length)
{
	ClientPktHeader hdr;

	hdr.version = XMMS_PROTOCOL_VERSION;
	hdr.command = command;
	hdr.data_length = length;
	return ctrl_write_frame(fd, &hdr, sizeof (hdr), data, length);
}

gboolean xmms_ctrl_send_reply(int fd, const void *data, guint32 length)
{
	ServerPktHeader hdr;

	memset(&hdr, 0, sizeof (hdr));
	hdr.version = XMMS_PROTOCOL_VERSION;
	hdr.data_length = length;
	return ctrl_write_frame(fd, &hdr, sizeof (hdr), data, length);
}

gboolean xmms_ctrl_send_ack(int fd)
{
	return xmms_ctrl_send_reply(fd, NULL, 0);
}

static gboolean ctrl_recv_header(int fd, void *header, size_t length)
{
	return xmms_ctrl_read_all(fd, header, length) == (int)length;
}

static gboolean ctrl_recv_payload(int fd, guint32 length, gpointer *data)
{
	*data = NULL;
	if (length == 0)
		return TRUE;
	*data = g_malloc0(length);
	if (xmms_ctrl_read_all(fd, *data, length) != (int)length)
	{
		g_free(*data);
		*data = NULL;
		return FALSE;
	}
	return TRUE;
}

gboolean xmms_ctrl_recv_request(int fd, ClientPktHeader *hdr, gpointer *data)
{
	*data = NULL;
	if (!ctrl_recv_header(fd, hdr, sizeof (*hdr)))
		return FALSE;
	return ctrl_recv_payload(fd, hdr->data_length, data);
}

gboolean xmms_ctrl_recv_reply(int fd, ServerPktHeader *hdr, gpointer *data)
{
	*data = NULL;
	if (!ctrl_recv_header(fd, hdr, sizeof (*hdr)))
		return FALSE;
	return ctrl_recv_payload(fd, hdr->data_length, data);
}

void xmms_ctrl_recv_ack(int fd)
{
	ServerPktHeader hdr;
	gpointer data;

	if (xmms_ctrl_recv_reply(fd, &hdr, &data))
		g_free(data);
}
