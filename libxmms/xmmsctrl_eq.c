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
#include <string.h>
#include "xmmsctrl.h"
#include "ctrlproto.h"
#include "xmmsctrl_internal.h"

void xmms_remote_get_eq_data(int session)
{
}

void xmms_remote_set_eq_data(int session)
{
}

void xmms_remote_get_eq(int session, float *preamp, float **bands)
{
	gpointer data = NULL;
	guint32 length = 0;

	if (preamp)
		*preamp = 0.0;

	if (bands)
		*bands = NULL;

	if (!xmms_ctrl_client_request(session, CMD_GET_EQ, NULL, 0, &data, &length) || !data)
		return;
	if (length >= 11 * sizeof(gfloat))
	{
		if (preamp)
			*preamp = *((float *) data);
		if (bands)
			*bands = g_memdup((float *)data + 1, 10 * sizeof(float));
	}
	g_free(data);
}

float xmms_remote_get_eq_preamp(int session)
{
	return xmms_ctrl_client_get_gfloat(session, CMD_GET_EQ_PREAMP);
}

float xmms_remote_get_eq_band(int session, int band)
{
	gpointer data = NULL;
	gfloat val = 0.0;

	if (xmms_ctrl_client_request(session, CMD_GET_EQ_BAND, &band, sizeof(band), &data, NULL) && data)
	{
		val = *((gfloat *) data);
		g_free(data);
	}
	return val;
}

void xmms_remote_set_eq(int session, float preamp, float *bands)
{
	float data[11];
	int i;

	g_return_if_fail(bands != NULL);

	data[0] = preamp;
	for (i = 0; i < 10; i++)
		data[i + 1] = bands[i];
	xmms_ctrl_client_request(session, CMD_SET_EQ, data, sizeof(data), NULL, NULL);
}

void xmms_remote_set_eq_preamp(int session, float preamp)
{
	xmms_ctrl_client_send_gfloat(session, CMD_SET_EQ_PREAMP, preamp);
}

void xmms_remote_set_eq_band(int session, int band, float value)
{
	char data[sizeof(int) + sizeof(float)];

	memcpy(data, &band, sizeof(band));
	memcpy(data + sizeof(int), &value, sizeof(value));
	xmms_ctrl_client_request(session, CMD_SET_EQ_BAND, data, sizeof(data), NULL, NULL);
}
