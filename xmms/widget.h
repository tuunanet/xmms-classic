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

/* ---------------------------------------------------------------------------
 * Event layer: WidgetEvent (xmms-gtk4-9hg)
 *
 * GTK2 handed input to handlers as GdkEventButton/GdkEventMotion/
 * GdkEventKey/GdkEventScroll/GdkEventConfigure/GdkEventClient. GTK4 deleted
 * those structs, so every handler in xmms/ takes one shared WidgetEvent
 * instead, filled in by the adapters below. The fields are exactly the ones
 * handlers read:
 *
 *   type        WidgetEventType - which adapter produced the event
 *               (WIDGET_EVENT_PRESS/RELEASE/MOTION/SCROLL/KEY/FOCUS_IN/
 *               FOCUS_OUT/CONFIGURE/DELETE/CLIENT). Handlers never compare
 *               it against GDK_* constants; the press/double-press
 *               distinction is n_press.
 *   n_press     GtkGestureClick click count: 1 = single press, 2 = double
 *               press. Replaces event->n_press == 2.
 *   button      mouse button (1/2/3), from the click gesture.
 *   x, y        coordinates in window pixels, before the handlers divide
 *               them by the skin scale - the same space GdkEventButton.x
 *               had, so the doublesize math is untouched.
 *   x_root, y_root  root (screen) coordinates. GTK4 dropped x_root/y_root
 *               from its events; the adapters translate (x, y) through the
 *               X root window (XTranslateCoordinates), which is exact on
 *               X11 - the only backend this tree targets.
 *   time        event timestamp (GdkEvent.time), for menu popups.
 *   state       modifier state at event time (GdkEvent.state).
 *   keyval      GDK_KEY_* keysym for key events.
 *   direction   GdkScrollDirection for scroll events. SMOOTH scroll is
 *               passed through untouched, which is how the handlers keep
 *               ignoring touchpad smoothing exactly as they did in GTK2.
 *   width,height window size for configure events (GtkDrawingArea::resize).
 *   message_type X11 Atom of an incoming ClientMessage (the _GTK_READ_RCFILES
 *               path). X11 Atom, not GdkAtom: GTK4 removed GdkAtom; delivery
 *               of ClientMessages is xmms-gtk4-gh9's X11 plumbing, which
 *               fills this field.
 *
 * error_code is deliberately absent: it belongs to XErrorEvent (the X11
 * error handler in tests/), never to a widget event.
 *
 * The adapters wire GTK4's controllers to those fields so callback bodies
 * stay as they are:
 *
 *   widget_connect_click     GtkGestureClick "pressed"/"released"
 *   widget_connect_motion    GtkEventControllerMotion "motion"
 *   widget_connect_scroll    GtkEventControllerScroll "scroll"
 *   widget_connect_key       GtkEventControllerKey "key-pressed"
 *   widget_connect_focus     GtkEventControllerFocus "enter"/"leave"
 *   widget_connect_configure GtkDrawingArea::resize (gives width/height)
 *   widget_connect_close     GtkWindow::close-request (delete-event)
 *
 * Controllers are attached to the toplevel in bubble phase, so events
 * targeted at the window's GtkDrawingArea reach them, as the old signals
 * on the window did.
 * ------------------------------------------------------------------------- */

typedef enum
{
	WIDGET_EVENT_PRESS,
	WIDGET_EVENT_RELEASE,
	WIDGET_EVENT_MOTION,
	WIDGET_EVENT_SCROLL,
	WIDGET_EVENT_KEY,
	WIDGET_EVENT_FOCUS_IN,
	WIDGET_EVENT_FOCUS_OUT,
	WIDGET_EVENT_CONFIGURE,
	WIDGET_EVENT_DELETE,
	WIDGET_EVENT_CLIENT
}
WidgetEventType;

typedef struct _WidgetEvent
{
	WidgetEventType type;
	guint n_press;
	guint button;
	gdouble x, y;
	gdouble x_root, y_root;
	guint32 time;
	GdkModifierType state;
	guint keyval;
	GdkScrollDirection direction;
	gint width, height;
	Atom message_type;
}
WidgetEvent;

typedef void (*WidgetEventCb) (GtkWidget * widget, WidgetEvent * event,
			       gpointer data);
typedef gboolean (*WidgetEventReturnCb) (GtkWidget * widget,
					 WidgetEvent * event, gpointer data);
typedef gboolean (*WidgetCloseCb) (GtkWidget * widget, gpointer data);

void widget_connect_click(GtkWidget * widget, WidgetEventCb press,
			  WidgetEventCb release, gpointer data);
void widget_connect_motion(GtkWidget * widget, WidgetEventCb cb, gpointer data);
void widget_connect_scroll(GtkWidget * widget, WidgetEventReturnCb cb,
			   gpointer data);
void widget_connect_key(GtkWidget * widget, WidgetEventReturnCb cb,
			gpointer data);
void widget_connect_focus(GtkWidget * widget, WidgetEventCb focus_in,
			  WidgetEventCb focus_out, gpointer data);
void widget_connect_configure(GtkWidget * area, WidgetEventReturnCb cb,
			      gpointer data);
void widget_connect_close(GtkWidget * widget, WidgetCloseCb cb, gpointer data);

/* Newest pointer position for a motion event, replacing the GTK2 XSync +
 * XCheckTypedEvent drain in mainwin_motion: GTK4 owns the event queue, so
 * the "use the newest coordinates" behaviour comes from asking GDK where
 * the pointer is now instead of stealing events from X. Overwrites
 * x, y, x_root and y_root. */
void widget_event_update_pointer(GtkWidget * widget, WidgetEvent * event);

/* Root coordinates of a widget's surface origin (X11 translate of (0,0)).
 * Used by the configure handlers that used to call
 * gdk_window_get_root_origin(). */
void widget_surface_root_origin(GtkWidget * widget, gint * x, gint * y);

typedef struct _Widget
{
	/* The owning window's composition surface: an ARGB32 image surface
	 * holding the window at 1x skin coordinates. Widgets draw into it
	 * with a cairo context created from it (cairo_create(parent)) and
	 * the window's GtkDrawingArea scales it on paint; there is no
	 * GdkGC any more. */
	cairo_surface_t *parent;
	gint x, y, width, height, visible;
	void (*button_press_cb) (GtkWidget *, WidgetEvent *, gpointer);
	void (*button_release_cb) (GtkWidget *, WidgetEvent *, gpointer);
	void (*motion_cb) (GtkWidget *, WidgetEvent *, gpointer);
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
void handle_press_cb(GList * wlist, GtkWidget * widget, WidgetEvent * event);
void handle_release_cb(GList * wlist, GtkWidget * widget, WidgetEvent * event);
void handle_motion_cb(GList * wlist, GtkWidget * widget, WidgetEvent * event);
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
