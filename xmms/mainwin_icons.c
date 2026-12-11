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

#include "main_internal.h"
#include "xmms_mini.xpm"
#include "xmms_icon_32.xpm"
#include "xmms_icon_48.xpm"
#include "xmms_icon_64.xpm"
#include "xmms_icon_128.xpm"

static GList *mainwin_icon_pixbufs(void)
{
	static gchar **xpms[] =
		{ xmms_mini_xpm, xmms_icon_32_xpm, xmms_icon_48_xpm,
		  xmms_icon_64_xpm, xmms_icon_128_xpm, NULL };
	static GList *pixbufs = NULL;
	gint i;

	if (!pixbufs)
		for (i = 0; xpms[i]; i++)
		{
			GdkPixbuf *pixbuf = gdk_pixbuf_new_from_xpm_data (
				(const char **) xpms[i]);

			if (pixbuf)
				pixbufs = g_list_append (pixbufs, pixbuf);
		}
	return pixbufs;
}

static unsigned long mainwin_visual_channel(unsigned char value, unsigned long mask)
{
	unsigned long remaining = mask;
	int bits = 0, shift = 0;

	if (!mask)
		return 0;
	while (!(remaining & 1))
	{
		remaining >>= 1;
		shift++;
	}
	while (remaining & 1)
	{
		remaining >>= 1;
		bits++;
	}
	return ((unsigned long) value * ((1UL << bits) - 1) / 255) << shift;
}

static void mainwin_set_net_wm_icon(Display *dpy, Window xwin)
{
	GList *node;
	GArray *data = g_array_new(FALSE, FALSE, sizeof(glong));

	for (node = mainwin_icon_pixbufs(); node; node = node->next)
	{
		GdkPixbuf *pixbuf = node->data;
		gint width = gdk_pixbuf_get_width(pixbuf);
		gint height = gdk_pixbuf_get_height(pixbuf);
		gint n_channels = gdk_pixbuf_get_n_channels(pixbuf);
		gboolean has_alpha = gdk_pixbuf_get_has_alpha(pixbuf);
		gint rowstride = gdk_pixbuf_get_rowstride(pixbuf);
		const guchar *pixels = gdk_pixbuf_get_pixels(pixbuf);
		glong w = width, h = height;
		gint x, y;

		g_array_append_val(data, w);
		g_array_append_val(data, h);
		for (y = 0; y < height; y++)
		{
			const guchar *row = pixels + y * rowstride;

			for (x = 0; x < width; x++)
			{
				const guchar *p = row + x * n_channels;
				glong argb = has_alpha ? p[3] : 0xff;

				argb = (argb << 24) | ((glong) p[0] << 16) |
					((glong) p[1] << 8) | p[2];
				g_array_append_val(data, argb);
			}
		}
	}

	XChangeProperty(dpy, xwin, XInternAtom(dpy, "_NET_WM_ICON", FALSE),
			XA_CARDINAL, 32, PropModeReplace,
			(unsigned char *) data->data, data->len);
	g_array_free(data, TRUE);
}

static void mainwin_set_legacy_icons(Display *dpy, Window xwin)
{
	static Pixmap icon_pixmap = None;
	static Pixmap mask_pixmap = None;
	GdkPixbuf *mini;
	Window root = DefaultRootWindow(dpy);
	int screen = DefaultScreen(dpy);
	XImage *image;
	XWMHints *wm_hints;
	GC gc;
	gulong property[2];
	Atom atom;
	gint width, height, n_channels, rowstride, x, y;
	gboolean has_alpha;
	const guchar *pixels;

	mini = gdk_pixbuf_new_from_xpm_data((const char **) xmms_mini_xpm);
	if (!mini)
		return;
	width = gdk_pixbuf_get_width(mini);
	height = gdk_pixbuf_get_height(mini);
	n_channels = gdk_pixbuf_get_n_channels(mini);
	rowstride = gdk_pixbuf_get_rowstride(mini);
	has_alpha = gdk_pixbuf_get_has_alpha(mini);
	pixels = gdk_pixbuf_get_pixels(mini);

	if (icon_pixmap == None)
	{
		image = XCreateImage(dpy, DefaultVisual(dpy, screen),
				      DefaultDepth(dpy, screen), ZPixmap, 0,
				      NULL, width, height, 32, 0);
		if (image)
		{
			image->data = g_malloc0(image->bytes_per_line * height);
			for (y = 0; y < height; y++)
			{
				const guchar *row = pixels + y * rowstride;

				for (x = 0; x < width; x++)
				{
					const guchar *p = row + x * n_channels;

					XPutPixel(image, x, y,
						  mainwin_visual_channel(p[0], DefaultVisual(dpy, screen)->red_mask) |
						  mainwin_visual_channel(p[1], DefaultVisual(dpy, screen)->green_mask) |
						  mainwin_visual_channel(p[2], DefaultVisual(dpy, screen)->blue_mask));
				}
			}
			icon_pixmap = XCreatePixmap(dpy, root, width, height,
						    DefaultDepth(dpy, screen));
			gc = XCreateGC(dpy, icon_pixmap, 0, NULL);
			XPutImage(dpy, icon_pixmap, gc, image, 0, 0, 0, 0,
				  width, height);
			XFreeGC(dpy, gc);
			XDestroyImage(image);
		}

		{
			gint row_bytes = (width + 7) / 8;
			gchar *bits = g_malloc0(row_bytes * height);

			for (y = 0; y < height; y++)
			{
				const guchar *row = pixels + y * rowstride;

				for (x = 0; x < width; x++)
				{
					const guchar *p = row + x * n_channels;
					gboolean opaque = !has_alpha || p[3];

					if (opaque)
						bits[y * row_bytes + (x >> 3)] |= 0x80 >> (x & 7);
				}
			}
			mask_pixmap = XCreateBitmapFromData(dpy, root, bits,
							    width, height);
			g_free(bits);
		}
	}
	g_object_unref(mini);

	if (icon_pixmap == None || mask_pixmap == None)
		return;

	atom = XInternAtom(dpy, "KWM_WIN_ICON", FALSE);
	property[0] = icon_pixmap;
	property[1] = mask_pixmap;
	XChangeProperty(dpy, xwin, atom, atom, 32, PropModeReplace,
			(unsigned char *) property, 2);

	wm_hints = XGetWMHints(dpy, xwin);
	if (!wm_hints)
		wm_hints = XAllocWMHints();
	if (wm_hints)
	{
		wm_hints->flags |= IconPixmapHint | IconMaskHint;
		wm_hints->icon_pixmap = icon_pixmap;
		wm_hints->icon_mask = mask_pixmap;
		XSetWMHints(dpy, xwin, wm_hints);
		XFree(wm_hints);
	}
}

static gboolean mainwin_write_icons(GtkWidget *win)
{
	GdkSurface *surface;
	Display *dpy;
	Window xwin;

	surface = gtk_native_get_surface(GTK_NATIVE(win));
	if (!surface || !GDK_IS_X11_SURFACE(surface))
		return FALSE;
	dpy = GDK_DISPLAY_XDISPLAY(gdk_surface_get_display(surface));
	xwin = GDK_SURFACE_XID(surface);

	mainwin_set_net_wm_icon(dpy, xwin);
	mainwin_set_legacy_icons(dpy, xwin);
	return TRUE;
}

static void mainwin_map_icons(GtkWidget *win, gpointer data)
{
	(void) data;
	mainwin_write_icons(win);
}

void mainwin_set_icon(GtkWidget *win)
{
	gtk_window_set_icon_name(GTK_WINDOW(win), PACKAGE);
	mainwin_write_icons(win);
	g_signal_connect(win, "map", G_CALLBACK(mainwin_map_icons), NULL);
}
