/*  XMMS - Cross-platform multimedia player
 *  Copyright (C) 1998-2001  Peter Alm, Mikael Alm, Olle Hallnas,
 *                           Thomas Nilsson and 4Front Technologies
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

typedef struct
{
	GtkWidget *window;
	GtkWidget *area;
	/* The popup's 1x composition; its GtkDrawingArea scales it to
	 * the skin scale on paint. */
	cairo_surface_t *surface;
	gint num_items;
	gint *nx, *ny;
	gint *sx, *sy;
	gint barx, bary;
	gint active, base;
	void (*handler) (gint item);
}
PlaylistPopup;

static PlaylistPopup *popup = NULL;
static guint popup_poll_tag = 0;

/* TRUE while a drag-menu popup is on screen. The playlist window uses
 * this to reproduce what the popup's pointer grab used to do: swallow
 * presses, leave motion to the popup and turn releases into a popup
 * close. */
gboolean playlist_popup_open(void)
{
	return popup != NULL;
}

static void playlist_popup_draw(PlaylistPopup * popup)
{
	cairo_t *cr;
	gint i;

	/* Composed at 1x exactly like the skinned windows; the drawing
	 * area applies the integer skin scale, so there is no second,
	 * hand-replicated copy of this to maintain. */
	cr = cairo_create(popup->surface);
	skin_draw_pixmap(cr, SKIN_PLEDIT,
			 popup->barx, popup->bary, 0, 0, 3, popup->num_items * 18);
	for (i = 0; i < popup->num_items; i++)
	{
		if (i == popup->active)
			skin_draw_pixmap(cr, SKIN_PLEDIT,
					 popup->sx[i], popup->sy[i],
					 3, i * 18, 22, 18);
		else
			skin_draw_pixmap(cr, SKIN_PLEDIT,
					 popup->nx[i], popup->ny[i],
					 3, i * 18, 22, 18);
	}
	cairo_destroy(cr);

	gtk_widget_queue_draw(popup->window);
}

static void playlist_popup_paint(GtkDrawingArea * area, cairo_t *cr,
				 gint width, gint height, gpointer data)
{
	widget_surface_paint(cr, popup->surface,
			     util_to_logical_scale(cfg.doublesize + 1));
}

void playlist_popup_destroy(void)
{
	if (popup)
	{
		/* The GTK2 pointer grab (gdk_pointer_ungrab/gdk_flush
		 * here, gdk_pointer_grab in playlist_popup()) is replaced
		 * by the button poll below: GTK4.22 has no public grab
		 * API, and the poll notices the release wherever it
		 * lands. */
		if (popup_poll_tag)
		{
			g_source_remove(popup_poll_tag);
			popup_poll_tag = 0;
		}
		gtk_window_destroy(GTK_WINDOW(popup->window));
		cairo_surface_destroy(popup->surface);
		g_free(popup->nx);
		g_free(popup->ny);
		g_free(popup->sx);
		g_free(popup->sy);
		if (popup->handler && popup->active != -1)
			popup->handler(popup->active + popup->base);
		g_free(popup);
		popup = NULL;
	}
}

/* Highlight the item under (wx, wy), coordinates in popup window pixels.
 * Fed by the popup's own motion controller and by the button poll, so the
 * highlight tracks the pointer both while it is over the popup and after
 * it leaves - which is what the GTK2 pointer grab used to deliver. */
static void playlist_popup_update(gdouble wx, gdouble wy)
{
	gint active;
	gint scale = cfg.doublesize + 1;

	if (!popup)
		return;

	wx /= util_to_logical_scale(scale);
	wy /= util_to_logical_scale(scale);

	if (wx >= 0 && wx < 25 && wy >= 0 && wy < popup->num_items * 18)
	{
		active = wy / 18;
		if (popup->active != active)
		{
			popup->active = active;
			playlist_popup_draw(popup);
		}
	}
	else if (popup->active != -1)
	{
		popup->active = -1;
		playlist_popup_draw(popup);
	}
}

static void playlist_popup_motion(GtkWidget * widget, WidgetEvent * event, gpointer callback_data)
{
	playlist_popup_update(event->x, event->y);
}

static void playlist_popup_release(GtkWidget * widget, WidgetEvent * event, gpointer callback_data)
{
	playlist_popup_destroy();
}

/* Replaces the popup's pointer grab. GTK2 grabbed the pointer when the
 * popup appeared, so motion and release reached it even with the pointer
 * somewhere else (the drag-menu is released wherever the user lets go).
 * GTK4.22 has no public grab API, so while the popup is up this poll
 * asks GDK where the pointer is and whether button 1 is still down: the
 * highlight follows the pointer across the popup and the release closes
 * the popup and fires the selected item no matter where it lands - the
 * observable behaviour the grab produced. Runs only while a popup
 * exists; the event-driven motion/release handlers are faster paths for
 * the pointer when it is over the popup itself. */
static gboolean playlist_popup_poll(gpointer data)
{
	GdkSurface *surface;
	GdkSeat *seat;
	GdkDevice *pointer;
	GdkModifierType mask;
	gdouble x, y;

	if (!popup)
	{
		popup_poll_tag = 0;
		return FALSE;
	}

	surface = gtk_native_get_surface(GTK_NATIVE(popup->window));
	seat = surface ? gdk_display_get_default_seat(gdk_surface_get_display(surface)) : NULL;
	pointer = seat ? gdk_seat_get_pointer(seat) : NULL;
	if (!surface || !pointer ||
	    !gdk_surface_get_device_position(surface, pointer, &x, &y, &mask))
		return TRUE;

	if (!(mask & GDK_BUTTON1_MASK))
	{
		playlist_popup_destroy();
		return FALSE;
	}

	playlist_popup_update(x, y);
	return TRUE;
}

void playlist_popup(gint x, gint y, gint num_items, gint * nx, gint * ny, gint * sx, gint * sy,
		    gint barx, gint bary, gint base, void (*handler) (gint item))
{
	gint scale = cfg.doublesize + 1;

	if (popup)
		playlist_popup_destroy();
	popup = g_malloc0(sizeof (PlaylistPopup));
	popup->num_items = num_items;
	popup->nx = g_malloc0(sizeof (gint) * num_items);
	memcpy(popup->nx, nx, sizeof (gint) * num_items);
	popup->ny = g_malloc0(sizeof (gint) * num_items);
	memcpy(popup->ny, ny, sizeof (gint) * num_items);
	popup->sx = g_malloc0(sizeof (gint) * num_items);
	memcpy(popup->sx, sx, sizeof (gint) * num_items);
	popup->sy = g_malloc0(sizeof (gint) * num_items);
	memcpy(popup->sy, sy, sizeof (gint) * num_items);
	popup->barx = barx;
	popup->bary = bary;
	popup->handler = handler;
	popup->active = num_items - 1;
	popup->base = base;
	/* GTK_WINDOW_POPUP was an override-redirect window: no WM frame,
	 * no focus, no taskbar entry, exact placement. GTK4 removed
	 * override-redirect entirely (no API in the 4.22 headers), so the
	 * replacement is an ordinary undecorated transient toplevel:
	 * placement stays exact through util_move_popup_window's
	 * XMoveWindow, the X11 skip hints keep it out of taskbar and
	 * pager, and XRaiseWindow below stacks it without the focus
	 * change gtk_window_present() would make. Residual differences
	 * from override-redirect - the WM may hand it input focus while
	 * the drag lasts, and another window can raise over it - are
	 * bounded by the popup's one-drag lifetime and playlistwin's
	 * playlist_popup_open() guards. GtkPopover was rejected: GTK4
	 * only places a popover adjacent to an anchor rect, and these
	 * drag menus must land pixel-exactly on the skin buttons at every
	 * skin scale. */
	popup->window = gtk_window_new();
	gtk_window_set_decorated(GTK_WINDOW(popup->window), FALSE);
	gtk_window_set_transient_for(GTK_WINDOW(popup->window),
				     GTK_WINDOW(playlistwin));
	gtk_window_set_resizable(GTK_WINDOW(popup->window), FALSE);
	gtk_widget_realize(popup->window);
	{
		GdkSurface *surface =
			gtk_native_get_surface(GTK_NATIVE(popup->window));

		if (surface)
		{
			gdk_x11_surface_set_skip_taskbar_hint(surface, TRUE);
			gdk_x11_surface_set_skip_pager_hint(surface, TRUE);
		}
	}
	/* GTK4 has no gtk_widget_set_app_paintable: the drawing area
	 * below paints the popup's content. */

	popup->surface = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, 25,
						    num_items * 18);
	util_set_default_window_size(GTK_WINDOW(popup->window), 25 * scale,
				      num_items * 18 * scale);
	/* The popup is a skinned window too: a drawing area paints its 1x
	 * surface scaled, which is what the old expose handler did through
	 * set_back_pixmap(). */
	popup->area = gtk_drawing_area_new();
	gtk_drawing_area_set_draw_func(GTK_DRAWING_AREA(popup->area),
				       playlist_popup_paint, NULL, NULL);
	gtk_widget_set_size_request(popup->area,
				    util_to_logical(25 * scale),
				    util_to_logical(num_items * 18 * scale));
	gtk_window_set_child(GTK_WINDOW(popup->window), popup->area);
	/* The GTK2 event signals are replaced by the WidgetEvent adapters
	 * (widget.c); the grab they used to rely on is the button poll
	 * started below. */
	widget_connect_motion(popup->window, playlist_popup_motion, NULL);
	widget_connect_click(popup->window, NULL, playlist_popup_release, NULL);
	util_set_cursor(popup->window);
	util_move_popup_window(popup->window, x - scale, y - scale);
	gtk_widget_show(popup->window);
	/* gdk_window_raise() is gone; XRaiseWindow stacks the surface
	 * without the focus change gtk_window_present() would make. */
	{
		GdkSurface *surface =
			gtk_native_get_surface(GTK_NATIVE(popup->window));

		if (surface)
			XRaiseWindow(GDK_DISPLAY_XDISPLAY(gdk_display_get_default()),
				     GDK_SURFACE_XID(surface));
	}
	playlist_popup_draw(popup);
	popup_poll_tag = g_timeout_add(10, playlist_popup_poll, NULL);
}
