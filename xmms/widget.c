/*  XMMS - Cross-platform multimedia player
 *  Copyright (C) 1998-2000  Peter Alm, Mikael Alm, Olle Hallnas, Thomas Nilsson and 4Front Technologies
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

int inside_widget(gint x, gint y, void *p)
{
	Widget *w = (Widget *) p;

	if (x >= w->x && x < w->x + w->width && y >= w->y && y < w->y + w->height && w->visible)
		return 1;
	return 0;
}

void show_widget(void *w)
{
	((Widget *) w)->visible = 1;
	draw_widget(w);
}

void hide_widget(void *w)
{
	((Widget *) w)->visible = 0;
}

void resize_widget(void *w, gint width, gint height)
{
	((Widget *) w)->width = width;
	((Widget *) w)->height = height;
	draw_widget(w);
}

void move_widget(void *w, gint x, gint y)
{
	((Widget *) w)->x = x;
	((Widget *) w)->y = y;
	draw_widget(w);
}

void draw_widget(void *p)
{
	Widget *w = (Widget *) p;
	lock_widget(w);
	w->redraw = TRUE;
	unlock_widget(w);

}

void add_widget(GList ** list, void *w)
{
	(*list) = g_list_append(*list, w);
	pthread_mutex_init(&((Widget *)w)->mutex,NULL);
}

void handle_press_cb(GList * wlist, GtkWidget * widget, GdkEventButton * event)
{
	GList *wl;

	wl = wlist;
	while (wl)
	{
		if (((Widget *) wl->data)->button_press_cb)
			((Widget *) wl->data)->button_press_cb(widget, event, (Widget *) wl->data);
		wl = wl->next;
	}
}

void handle_release_cb(GList * wlist, GtkWidget * widget, GdkEventButton * event)
{
	GList *wl;

	wl = wlist;
	while (wl)
	{
		if (((Widget *) wl->data)->button_release_cb)
			((Widget *) wl->data)->button_release_cb(widget, event, (Widget *) wl->data);
		wl = wl->next;
	}
}

void handle_motion_cb(GList * wlist, GtkWidget * widget, GdkEventMotion * event)
{
	GList *wl;

	wl = wlist;
	while (wl)
	{
		if (((Widget *) wl->data)->motion_cb)
			((Widget *) wl->data)->motion_cb(widget, event, (Widget *) wl->data);
		wl = wl->next;
	}
}

void draw_widget_list(GList * wlist, gboolean * redraw, gboolean force)
{
	/*
	 * The widget list should be locked before calling this
	 */

	GList *wl;
	Widget *w;

	*redraw = FALSE;
	wl = wlist;
	while (wl)
	{
		w = (Widget *) wl->data;
		if ((w->redraw || force) && w->visible && w->draw)
		{
			w->draw(w);
			/*w->redraw=FALSE; */
			*redraw = TRUE;
		}
		wl = wl->next;
	}
}

void widget_list_change_surface(GList * wlist, cairo_surface_t * surface)
{
	GList *wl;

	wl = wlist;
	while (wl)
	{
		((Widget *) wl->data)->parent = surface;
		wl = wl->next;
	}
}

void clear_widget_list_redraw(GList * wlist)
{
	/*
	 * The widget list should be locked before calling this
	 */
	
	GList *wl;
	Widget *w;

	wl = wlist;
	while (wl)
	{
		w = (Widget *) wl->data;
		w->redraw = FALSE;
		wl = wl->next;
	}
}

void lock_widget(void *w)
{
	pthread_mutex_lock(&((Widget *) w)->mutex);
}

void unlock_widget(void *w)
{
	pthread_mutex_unlock(&((Widget *) w)->mutex);
}

void lock_widget_list(GList * wlist)
{
	GList *wl;

	wl = wlist;
	while (wl)
	{
		lock_widget(wl->data);
		wl = wl->next;
	}
}

void unlock_widget_list(GList * wlist)
{
	GList *wl;

	wl = wlist;
	while (wl)
	{
		unlock_widget(wl->data);
		wl = wl->next;
	}
}

void widget_surface_paint(cairo_t *cr, cairo_surface_t *surface, gint scale)
{
	if (!surface || scale < 1)
		return;

	/* Widgets compose into the surface from their own contexts; make
	 * sure those writes are visible before reading them back. */
	cairo_surface_flush(surface);

	cairo_save(cr);
	cairo_scale(cr, scale, scale);
	cairo_set_source_surface(cr, surface, 0, 0);
	/* Integer pixel replication, which is what create_scaled_image()
	 * did by hand before the window owned a drawing area. */
	cairo_pattern_set_filter(cairo_get_source(cr), CAIRO_FILTER_NEAREST);
	cairo_paint(cr);
	cairo_restore(cr);
}

void widget_queue_draw_area(GtkWidget *area, gint x, gint y, gint width,
			    gint height, gint scale)
{
	/* GTK4 dropped gtk_widget_queue_draw_area()/_region(), so
	 * invalidation is whole-widget. The rect and scale still record
	 * which part of the 1x surface changed: that is the granularity
	 * the composition runs at (only dirty widgets re-render into the
	 * surface), while the paint itself is a single scaled blit. */
	(void) x;
	(void) y;
	(void) width;
	(void) height;
	(void) scale;

	if (area)
		gtk_widget_queue_draw(area);
}

/* Copies a 1x rect out of a backing surface so a widget that draws over
 * the window background (the playlist scrollbar thumb) can put it back.
 * The caller owns the returned surface. */
cairo_surface_t *widget_surface_snapshot(cairo_surface_t *surface, gint x,
					 gint y, gint width, gint height)
{
	cairo_surface_t *snapshot;
	cairo_t *cr;

	if (!surface || width <= 0 || height <= 0)
		return NULL;

	snapshot = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, width, height);
	cr = cairo_create(snapshot);
	cairo_set_source_surface(cr, surface, -x, -y);
	cairo_paint(cr);
	cairo_destroy(cr);

	return snapshot;
}

/* Paints `src' with its top-left corner at (x, y) of `dest'. Only the
 * source's own extent is written, so the surrounding pixels stay as
 * they were. */
void widget_surface_blit(cairo_surface_t *dest, cairo_surface_t *src, gint x,
			 gint y)
{
	cairo_t *cr;

	if (!dest || !src)
		return;

	cr = cairo_create(dest);
	cairo_set_source_surface(cr, src, x, y);
	cairo_paint(cr);
	cairo_destroy(cr);
}
