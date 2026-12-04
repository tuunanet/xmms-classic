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
#ifndef WIDGET_H
#define	WIDGET_H

typedef struct _Widget
{
	/* The owning window's composition surface: an ARGB32 image surface
	 * holding the window at 1x skin coordinates. Widgets draw into it
	 * with a cairo context created from it (cairo_create(parent)) and
	 * the window's GtkDrawingArea scales it on paint; there is no
	 * GdkGC any more. */
	cairo_surface_t *parent;
	gint x, y, width, height, visible;
	void (*button_press_cb) (GtkWidget *, GdkEventButton *, gpointer);
	void (*button_release_cb) (GtkWidget *, GdkEventButton *, gpointer);
	void (*motion_cb) (GtkWidget *, GdkEventMotion *, gpointer);
	void (*draw) (struct _Widget *);
	gboolean redraw;
	pthread_mutex_t mutex;
}
Widget;

int inside_widget(gint x, gint y, void *w);
void show_widget(void *w);
void hide_widget(void *w);
void resize_widget(void *w, gint width, gint height);
void move_widget(void *w, gint x, gint y);
void draw_widget(void *w);
void add_widget(GList ** list, void *v);
void handle_press_cb(GList * wlist, GtkWidget * widget, GdkEventButton * event);
void handle_release_cb(GList * wlist, GtkWidget * widget, GdkEventButton * event);
void handle_motion_cb(GList * wlist, GtkWidget * widget, GdkEventMotion * event);
void draw_widget_list(GList * wlist, gboolean * redraw, gboolean force);
void widget_list_change_surface(GList * wlist, cairo_surface_t * surface);
void clear_widget_list_redraw(GList * wlist);
void lock_widget(void *w);
void unlock_widget(void *w);
void lock_widget_list(GList * wlist);
void unlock_widget_list(GList * wlist);

/* Window rendering contract: each skinned window owns one 1x ARGB32
 * surface (Widget.parent) plus a GtkDrawingArea. Widgets compose into the
 * surface in skin coordinates; the draw callback paints it scaled by the
 * integer skin scale, which replaces gdk_window_set_back_pixmap() and the
 * manual pixel replication of create_scaled_image(). */
void widget_surface_paint(cairo_t *cr, cairo_surface_t *surface, gint scale);
void widget_queue_draw_area(GtkWidget *area, gint x, gint y, gint width,
			    gint height, gint scale);

/* Restores the owning window's background over one 1x rect and queues that
 * rect for display. Widgets that compose over the window background (the
 * vis strips) carry a pointer to their window's implementation so they can
 * undo themselves; the window sets it when it creates the widget. */
typedef void (*WidgetClearCb) (gint x, gint y, gint width, gint height);

cairo_surface_t *widget_surface_snapshot(cairo_surface_t *surface, gint x,
					 gint y, gint width, gint height);
void widget_surface_blit(cairo_surface_t *dest, cairo_surface_t *src, gint x,
			 gint y);

#endif
