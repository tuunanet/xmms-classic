/*  XMMS - Cross-platform multimedia player
 *  Copyright (C) 1998-2003  Peter Alm, Mikael Alm, Olle Hallnas,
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
#include "xmms.h"

#ifdef HAVE_GTK_MCP
#include <gtk-mcp-agent.h>

void gtk_mcp_init(void)
{
	GtkApplication *app;
	GError *error = NULL;

	/* A registered non-unique GtkApplication gives the agent an app
	 * identity without taking over a D-Bus name; XMMS uses a plain loop. */
	app = gtk_application_new("org.xmms.XMMS", G_APPLICATION_NON_UNIQUE);
	if (!g_application_register(G_APPLICATION(app), NULL, &error))
	{
		g_warning("gtk-mcp: cannot register application: %s",
			  error->message);
		g_error_free(error);
		g_object_unref(app);
		return;
	}
	gtk_mcp_agent_attach(app);
	g_object_unref(app);
}
#else
void gtk_mcp_init(void)
{
}
#endif
