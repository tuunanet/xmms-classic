#include "xmms.h"
#include <X11/extensions/shape.h>


typedef struct
{
	GtkWidget *w;
	gint offset_x, offset_y;
} DockedWindow;

/* --- X11 accessors ----------------------------------------------------
 * GTK4 deleted every GdkWindow query this file made; the X11 calls
 * below read the toplevel's X window directly, which is the epic's
 * decision for the X11 layer. All coordinates are X pixels, the same
 * space GDK2 returned. */

static Display *dock_display(void)
{
	return GDK_DISPLAY_XDISPLAY(gdk_display_get_default());
}

/* The toplevel's X window, or None while it has no surface yet. */
static Window dock_window_xid(GtkWidget *w)
{
	GdkSurface *surface;

	if (!GTK_IS_NATIVE(w))
		return None;
	surface = gtk_native_get_surface(GTK_NATIVE(w));
	if (!surface || !GDK_IS_X11_SURFACE(surface))
		return None;
	return GDK_SURFACE_XID(surface);
}

/* gdk_window_get_size(): the X server's geometry of the window. */
static void dock_window_size(GtkWidget *w, gint *width, gint *height)
{
	Window xwin = dock_window_xid(w);
	XWindowAttributes attrs;

	if (xwin != None && XGetWindowAttributes(dock_display(), xwin, &attrs))
	{
		*width = attrs.width;
		*height = attrs.height;
		return;
	}
	*width = gtk_widget_get_size(w, GTK_ORIENTATION_HORIZONTAL);
	*height = gtk_widget_get_size(w, GTK_ORIENTATION_VERTICAL);
}

/* gdk_screen_width()/height(): the whole X screen - both the snap
 * boundary and the limit the docked group is kept inside. */
static void dock_screen_size(gint *width, gint *height)
{
	Display *dpy = dock_display();

	*width = DisplayWidth(dpy, DefaultScreen(dpy));
	*height = DisplayHeight(dpy, DefaultScreen(dpy));
}

void dock_get_widget_pos(GtkWidget *w, gint *x,gint *y)
{
	Window xwin = dock_window_xid(w);
	Window child;
	int tx, ty;

	/* Once the window is mapped, the X server's current root position
	 * replaces the stored copy the GTK2 configure-event kept fresh:
	 * GTK4 has no move notification, so the server is asked directly
	 * (the same XTranslateCoordinates widget_surface_root_origin()
	 * uses) and a WM move is picked up without any event. Until the
	 * window is mapped the answer stays stored: a position set before
	 * realize is applied by the map hook, so the X window still
	 * carries its create-time (0,0) and a live read would clobber the
	 * deferred position. GTK2's configure-based tracking likewise only
	 * ever ran while the window was mapped. */
	if (xwin != None && gtk_widget_get_mapped(w) &&
	    XTranslateCoordinates(dock_display(), xwin,
				  gdk_x11_display_get_xrootwindow(gdk_display_get_default()),
				  0, 0, &tx, &ty, &child))
	{
		*x = tx;
		*y = ty;
		return;
	}
	*x = GPOINTER_TO_INT(g_object_get_data(G_OBJECT(w), "window_x"));
	*y = GPOINTER_TO_INT(g_object_get_data(G_OBJECT(w), "window_y"));
}

static gint docked_list_compare(DockedWindow *a, DockedWindow *b)
{
	if (a->w == b->w)
		return 0;
	return 1;
}

static void snap_edge(gint *x, gint *y, gint w, gint h, gint bx, gint by, gint bw, gint bh)
{
	gint sd = cfg.snap_distance;

	if ((*x + w > bx - sd) && (*x + w < bx + sd) &&
	    (*y > by - h - sd) && (*y < by + bh + sd))
	{
		*x = bx - w;
		if((*y > by - sd) && (*y < by + sd))
			*y = by;
		if((*y + h > by + bh - sd) && (*y + h < by + bh + sd))
			*y = by + bh - h;
	}
	if((*x > bx + bw - sd) && (*x < bx + bw + sd) &&
	   (*y > by - h - sd) && (*y < by + bh + sd))
	{
		*x = bx + bw;
		if((*y > by - sd) && (*y < by + sd))
			*y = by;
		if((*y + h > by + bh - sd) && (*y + h < by + bh +sd))
			*y = by + bh - h;
	}
}

static void snap(gint *x,gint *y,gint w, gint h, gint bx, gint by, gint bw, gint bh)
{
	snap_edge(x,y,w,h,bx,by,bw,bh);
	snap_edge(y,x,h,w,by,bx,bh,bw);
}

static void calc_snap_offset(GList *dlist, GList *wlist, gint x, gint y,gint *off_x, gint *off_y)
{
	gint nx,ny,nw,nh,sx,sy,sw,sh;
	gint screen_w, screen_h;
	GtkWidget *w;
	GList *dnode,*wnode;
	DockedWindow temp,*dw;
  

	*off_x = 0;
	*off_y = 0;

	if (!cfg.snap_windows)
		return;

	dock_screen_size(&screen_w, &screen_h);

	/*
	 * FIXME: Why not break out of the loop when we find someting
	 * to snap to?
	 */
	for (dnode = dlist; dnode; dnode = g_list_next(dnode))
	{
		dw = dnode->data;
		dock_window_size(dw->w, &nw, &nh);


		nx = dw->offset_x + *off_x + x;
		ny = dw->offset_y + *off_y + y;

		/* Snap to screen edges */
		if (abs(nx) < cfg.snap_distance)
			*off_x -= nx;
		if (abs(ny) < cfg.snap_distance)
			*off_y -= ny;
		if (abs(nx + nw - screen_w) < cfg.snap_distance)
			*off_x -= nx + nw - screen_w;
		if (abs(ny + nh - screen_h) < cfg.snap_distance)
			*off_y -= ny + nh - screen_h;

		/* Snap to other windows */
		for (wnode = wlist; wnode; wnode = g_list_next(wnode))
		{
			temp.w = wnode->data;
			if (g_list_find_custom(dlist, &temp, (GCompareFunc)docked_list_compare))
				/* These windows are already docked */
				continue;

			w = GTK_WIDGET(wnode->data);
			dock_get_widget_pos(w, &sx, &sy);
			dock_window_size(w, &sw, &sh);
			
			nx = dw->offset_x + *off_x + x;
			ny = dw->offset_y + *off_y + y;

			snap(&nx, &ny, nw, nh, sx, sy, sw, sh);

			*off_x += nx - (dw->offset_x + *off_x + x);
			*off_y += ny - (dw->offset_y + *off_y + y);
		}
	}
}


static gboolean is_docked(gint a_x, gint a_y, gint a_w, gint a_h,
			  gint b_x, gint b_y, gint b_w, gint b_h)
{
	if(((a_x == b_x + b_w) || (a_x + a_w == b_x)) &&
	   (b_y + b_h >= a_y) && (b_y <= a_y + a_h))
		return TRUE;

	if(((a_y == b_y + b_h) || (a_y + a_h == b_y)) &&
	   (b_x >= a_x - b_w) && (b_x <= a_x + a_w))
		return TRUE;

	return FALSE;
}     

/*
 * Builds a list of all windows that are docked to the window "w".
 * Recursively adds all windows that are docked to the windows that are
 * docked to "w" and so on...
 * FIXME: init_off_?  ?
 */

static GList *get_docked_list(GList *dlist, GList *wlist, GtkWidget *w, gint init_off_x, gint init_off_y)
{
	GList *node;
	DockedWindow *dwin, temp;
	gint w_x, w_y, w_width, w_height;
	gint t_x, t_y, t_width, t_height;
  

	dock_get_widget_pos(w, &w_x, &w_y);
	dock_window_size(w, &w_width, &w_height);
	if (!dlist)
	{
		dwin = g_malloc0(sizeof(DockedWindow));
		dwin->w = w;
		dlist = g_list_append(dlist,dwin);
	}
	
	for (node = wlist; node; node = g_list_next(node))
	{
		temp.w = node->data;
		if (g_list_find_custom(dlist, &temp, (GCompareFunc)docked_list_compare))
			continue;

		dock_get_widget_pos(GTK_WIDGET(node->data), &t_x, &t_y);
		dock_window_size(GTK_WIDGET(node->data), &t_width, &t_height);
		if (is_docked(w_x, w_y, w_width, w_height, t_x, t_y, t_width, t_height))
		{
			dwin = g_malloc(sizeof(DockedWindow));
			dwin->w = node->data;
			
			dwin->offset_x = t_x - w_x + init_off_x;
			dwin->offset_y = t_y - w_y + init_off_y;

			dlist = g_list_append(dlist, dwin);

			dlist = get_docked_list(dlist, wlist, dwin->w, dwin->offset_x, dwin->offset_y);
		}
	}
	return dlist;
}

static void free_docked_list(GList *dlist)
{
	GList *node;

	for(node = dlist; node; node = g_list_next(node))
		g_free(node->data);
	g_list_free(dlist);
}

static void docked_list_move(GList *list, gint x, gint y)
{
	GList *node;
	DockedWindow *dw;

	for (node = list; node; node = g_list_next(node))
	{
		dw = node->data;
		dock_set_uposition(dw->w, x + dw->offset_x, y + dw->offset_y);
		/* gdk_flush() is gone: XFlush pushes the moves out, and the
		 * position queries the dock makes are roundtrips on the same
		 * connection, so they see the moves applied. */
		XFlush(dock_display());
	}
}

static GList *shade_move_list(GList *list, GtkWidget *widget, gint offset)
{
	gint x, y, w, h;
	GList *node;
	DockedWindow *dw;

	dock_get_widget_pos(widget, &x, &y);
	dock_window_size(widget, &w, &h);
  
  
	for (node = list; node;)
	{
		gint dx, dy, dwidth, dheight;

		dw = node->data;
		dock_get_widget_pos(dw->w, &dx, &dy);
		dock_window_size(dw->w, &dwidth, &dheight);
		if (is_docked(x, y, w, h, dx, dy, dwidth, dheight) &&
		    ((dx + dwidth) > x && dx < (x + w)))
		{
			list = g_list_remove_link(list, node);
			g_list_free_1(node);

			node = list = shade_move_list(list, dw->w, offset);
		}
		else
			node = g_list_next(node);
	}
	dock_set_uposition(widget, x, y + offset);
	return list;
}

/*
 * Builds a list of the windows in the list of DockedWindows "winlist"
 * that are docked to the top or bottom of the window, and recursively
 * adds all windows that are docked to the top or bottom of that window,
 * and so on...
 * Note: The data in "winlist" is not copied.
 */
static GList *find_shade_list(GtkWidget *widget, GList *winlist, GList *shade_list)
{
	gint x,y,w,h;
	gint dx, dy, dwidth, dheight;
	GList *node;
	
	dock_get_widget_pos(widget, &x, &y);
	dock_window_size(widget, &w, &h);
	for(node = winlist; node; node = g_list_next(node))
	{
		DockedWindow *dw = node->data;
		if (g_list_find_custom(shade_list, dw, (GCompareFunc)docked_list_compare))
			continue;
		dock_get_widget_pos(dw->w, &dx, &dy);
		dock_window_size(dw->w, &dwidth, &dheight);

		/* FIXME. Is the is_docked() necessary? */
		if (is_docked(x, y, w, h, dx, dy, dwidth, dheight) &&
		    ((dx + dwidth) > x && dx < (x + w)))
		{
			shade_list = g_list_append(shade_list, dw);
			shade_list = find_shade_list(dw->w, winlist, shade_list);
		}
	}
	return shade_list;
}

static void dock_window_resize(GtkWidget *widget, int new_w, int new_h, int w, int h)
{
	/* gdk_window_set_hints() + gdk_window_resize() became the X calls
	 * underneath them: widen the min/max hints so the WM allows the
	 * resize, resize, then lock the hints to the new size. */
	Display *dpy = dock_display();
	Window xwin = dock_window_xid(widget);
	XSizeHints hints;

	if (xwin == None)
		return;

	memset(&hints, 0, sizeof(hints));
	hints.flags = PMinSize | PMaxSize;
	hints.min_width = MIN(w, new_w);
	hints.min_height = MIN(h, new_h);
	hints.max_width = MAX(w, new_w);
	hints.max_height = MAX(h, new_h);
	XSetWMNormalHints(dpy, xwin, &hints);
	XResizeWindow(dpy, xwin, new_w, new_h);
	hints.min_width = hints.max_width = new_w;
	hints.min_height = hints.max_height = new_h;
	XSetWMNormalHints(dpy, xwin, &hints);
}

void dock_shade(GList *window_list, GtkWidget *widget, gint new_h)
{
	gint x, y, w, h, off_y, orig_off_y;
	gint screen_w, screen_h;
	GList *node, *docked_list, *slist;
	DockedWindow *dw;

	dock_get_widget_pos(widget, &x, &y);
	dock_window_size(widget, &w, &h);
	dock_screen_size(&screen_w, &screen_h);

	if (cfg.show_wm_decorations)
	{
		dock_window_resize(widget, w, new_h, w, h);
		return;
	}

	docked_list = get_docked_list(NULL, window_list, widget, 0, 0);
	slist = find_shade_list(widget, docked_list, NULL);

	off_y = new_h - h;
	do
	{
		orig_off_y = off_y;
		for (node = slist; node; node = g_list_next(node))
		{
			gint dx, dy, dwidth, dheight;
			
			dw = node->data;
			if (dw->w == widget)
				continue;
			dock_get_widget_pos(dw->w, &dx, &dy);
			dock_window_size(dw->w, &dwidth, &dheight);
			if ((dy >= y) &&
			    ((dy + off_y + dheight) > screen_h))
				off_y -= (dy + off_y + dheight) - screen_h;
			else if ((dy >= y) &&
				 ((dy + dheight) == screen_h))
				off_y = 0;

			if (((dy >= y) && ((dy + off_y) < 0)))
				off_y -= dy + off_y;
			if ((dy < y) && ((dy + (off_y - (new_h - h))) < 0))
				off_y -= dy + (off_y - (new_h - h));
		}
	} while (orig_off_y != off_y);
	if (slist)
	{
		GList *mlist = g_list_copy(slist);

		/* Remove this widget from the list */
		for (node = mlist; node; node = g_list_next(node))
		{
			dw = node->data;
			if (dw->w == widget)
			{
				mlist = g_list_remove_link(mlist, node);
				g_list_free_1(node);
				break;
			}
		}
		for (node = mlist; node;)
		{
			GList *temp;
			gint dx, dy, dwidth, dheight;
	  
			dw = node->data;

			dock_get_widget_pos(dw->w, &dx, &dy);
			dock_window_size(dw->w, &dwidth,&dheight);
			/*
			 * Find windows that are directly docked to this window,
			 * move it, and any windows docked to that window again
			 */
			if (is_docked(x, y, w, h, dx, dy, dwidth, dheight) &&
			    ((dx + dwidth) > x && dx < (x + w)))
			{
				mlist = g_list_remove_link(mlist, node);
				g_list_free_1(node);
				if (dy > y)
					temp = shade_move_list(mlist, dw->w, off_y);
				else if(off_y - (new_h - h) != 0)
					temp = shade_move_list(mlist, dw->w, off_y - (new_h - h));
				else
					temp = mlist;
				node = mlist = temp;
			}
			else
				node = g_list_next(node);
		}
		g_list_free(mlist);
	}
	g_list_free(slist);
	free_docked_list(docked_list);
	dock_set_uposition(widget, x, y + off_y - (new_h - h));
	dock_window_resize(widget, w, new_h, w, h);
}

static GList *resize_move_list(GList *list, GtkWidget *widget, gint offset_x, gint offset_y)
{
	gint x,y,w,h;
	GList *node;
	DockedWindow *dw;

	dock_get_widget_pos(widget,&x,&y);
	dock_window_size(widget, &w,&h);
  
  
	for(node = list; node;)
	{
		gint dx, dy, dwidth, dheight;
		dw = node->data;
		dock_get_widget_pos(dw->w, &dx, &dy);
		dock_window_size(dw->w, &dwidth,&dheight);
		if(is_docked(x,y,w,h,dx,dy,dwidth,dheight))
		{
			
			list = g_list_remove_link(list, node);
			g_list_free_1(node);			
			node = list = resize_move_list(list, dw->w, offset_x, offset_y);
		}
		else
			node = g_list_next(node);
	}
	dock_set_uposition(widget, x + offset_x, y + offset_y);
	return list;
}

static GList *resize_calc_offset(GList *list, GtkWidget *widget, gint offset_x, gint offset_y, gint *goffset_x, gint *goffset_y)
{
	gint x, y, w, h;
	gint screen_w, screen_h;
	GList *node;
	DockedWindow *dw;

	dock_get_widget_pos(widget, &x, &y);
	dock_window_size(widget, &w, &h);
	dock_screen_size(&screen_w, &screen_h);
  
  
	for(node = list; node;)
	{
		gint dx, dy, dwidth, dheight;
		dw = node->data;
		dock_get_widget_pos(dw->w, &dx, &dy);
		dock_window_size(dw->w, &dwidth,&dheight);
		if (is_docked(x, y, w, h, dx, dy, dwidth, dheight))
		{
			if (dx + offset_x + dwidth > screen_w)
			{
				offset_x -= dx + offset_x + dwidth - screen_w;
				(*goffset_x) -= dx + offset_x + dwidth - screen_w;
			}
			if (dy + offset_y + dheight > screen_h)
			{
				offset_y -= dy + offset_y + dheight - screen_h;
				(*goffset_y) -= dy + offset_y + dheight - screen_h;
			}
			list = g_list_remove_link(list, node);
			g_list_free_1(node);			
			node = list = resize_calc_offset(list, dw->w, offset_x, offset_y, goffset_x, goffset_y);
		}
		else
			node = g_list_next(node);
	}
	return list;
}

void dock_resize(GList *window_list, GtkWidget *widget, gint new_w, gint new_h)
{
	gint x, y, w, h;
	gint dx, dy, dwidth, dheight;
	gint off_x, off_y;
	gint screen_w, screen_h;
	GList *list, *dlist = NULL, *tlist = NULL, *mlist = NULL, *node;
	DockedWindow *dw;
	
	dock_get_widget_pos(widget, &x, &y);
	dock_window_size(widget, &w, &h);
	dock_screen_size(&screen_w, &screen_h);
	if (cfg.show_wm_decorations)
	{
		dock_window_resize(widget, new_w, new_h, w, h);
		return;
	}

	list = get_docked_list(NULL, window_list,widget,0,0);

	off_x = 0;
	off_y = 0;

	for (node = list; node; node = g_list_next(node))
	{
		dw = node->data;
		if(dw->w != widget)
		{
			dock_get_widget_pos(dw->w, &dx, &dy);
			dock_window_size(dw->w, &dwidth,&dheight);
			if(is_docked(x, y, w, h, dx, dy, dwidth, dheight))
				dlist = g_list_append(dlist, dw);
			else
				mlist = g_list_append(mlist, dw);
		}
	}
	tlist = g_list_copy(mlist);
	for (node = dlist; node; node = g_list_next(node))
	{
		gint doff_x, doff_y;
		dw = node->data;
		dock_get_widget_pos(dw->w, &dx, &dy);
		dock_window_size(dw->w, &dwidth,&dheight);
		if (dx - x - w == 0)
			doff_x = (x + off_x + new_w) - dx;
		else
			doff_x = (x + off_x + (dx - x)) - dx;
				  
		if (dy - y - h == 0)
			doff_y = (y + off_y + new_h) - dy;
		else
			doff_y = (y + off_y + (dy - y)) - dy;
		
		if (dx + doff_x + dwidth > screen_w)
		{
			off_x -= dx + doff_x + dwidth - screen_w;
			doff_x -= dx + doff_x + dwidth - screen_w;
		}
		if (dy + doff_y + dheight > screen_h)
		{
			off_y -= dy + doff_y + dheight - screen_h;
			doff_y -= dy + doff_y + dheight - screen_h;
		}		
		tlist = resize_calc_offset(tlist, dw->w, doff_x, doff_y, &off_x, &off_y);
	}
	if((x + off_x + new_w) > screen_w)
		off_x -= x + off_x + new_w - screen_w;
	if((y + off_y + new_h) > screen_h)
		off_y -= y + off_y + new_h - screen_h;
		
	g_list_free(tlist);
	for(node = dlist; node; node = g_list_next(node))
	{
		gint doff_x, doff_y;
		dw = node->data;
		dock_get_widget_pos(dw->w, &dx, &dy);
		if(dx - x - w == 0)
			doff_x = (x + off_x + new_w) - dx;
		else
			doff_x = (x + off_x + (dx - x)) - dx;
		
		if(dy - y - h == 0)
			doff_y = (y + off_y + new_h) - dy;
		else
			doff_y = (y + off_y + (dy - y)) - dy;
		mlist = resize_move_list(mlist, dw->w, doff_x, doff_y);
		dock_set_uposition(dw->w, dx + doff_x, dy + doff_y);
	}
		   
	
	dock_set_uposition(widget, x + off_x, y + off_y);
	dock_window_resize(widget, new_w, new_h, w, h);
}
	
void dock_move_press(GList *window_list, GtkWidget *w, WidgetEvent *event, gboolean move_list)
{
	gint mx,my;
	DockedWindow *dwin;
	Window xwin = dock_window_xid(w);
	Window root, child;
	int root_x, root_y, win_x, win_y;
	unsigned int mask;

	if (cfg.show_wm_decorations)
		return;

	if (xwin != None)
		XRaiseWindow(dock_display(), xwin);
	/* gdk_window_get_pointer(w->window) was XQueryPointer on the
	 * window's X id; the pointer position relative to that window is
	 * the drag offset. */
	if (xwin == None ||
	    !XQueryPointer(dock_display(), xwin, &root, &child,
			   &root_x, &root_y, &win_x, &win_y, &mask))
		return;
	mx = win_x;
	my = win_y;
	g_object_set_data(G_OBJECT(w), "move_offset_x", GINT_TO_POINTER(mx));
	g_object_set_data(G_OBJECT(w), "move_offset_y", GINT_TO_POINTER(my));
	if (move_list)
		g_object_set_data(G_OBJECT(w),"docked_list", get_docked_list(NULL,window_list,w,0,0));
	else
	{
		dwin = g_malloc0(sizeof(DockedWindow));
		dwin->w = w;
		g_object_set_data(G_OBJECT(w),"docked_list", g_list_append(NULL, dwin));
	}
	g_object_set_data(G_OBJECT(w), "window_list", window_list);
	g_object_set_data(G_OBJECT(w), "is_moving", GINT_TO_POINTER(1));
}

void dock_move_motion(GtkWidget *w, WidgetEvent *event)
{
	gint offset_x, offset_y, win_x, win_y, x, y, mx, my;
	GList *dlist;
	GList *window_list;
	Window root, child;
	int root_x, root_y, win_xq, win_yq;
	unsigned int mask;

	/* GTK2 drained X's pending MotionNotify queue here (gdk_flush() +
	 * XCheckTypedEvent) so a drag always used the newest pointer
	 * position. The drain is gone: XCheckTypedEvent would steal
	 * events GDK has not dispatched yet (the same reason mainwin_motion
	 * dropped its drain), and the XQueryPointer below reads the newest
	 * position from the server directly - which is all the drain was
	 * after. */

	if (!g_object_get_data(G_OBJECT(w), "is_moving"))
		return;
	
	offset_x = GPOINTER_TO_INT(g_object_get_data(G_OBJECT(w), "move_offset_x"));
	offset_y = GPOINTER_TO_INT(g_object_get_data(G_OBJECT(w), "move_offset_y"));
	dlist = g_object_get_data(G_OBJECT(w), "docked_list");
	window_list = g_object_get_data(G_OBJECT(w), "window_list");
		
	dock_get_widget_pos(w, &win_x, &win_y);

	/* gdk_window_get_pointer(NULL, ...) was the pointer in root
	 * coordinates; XQueryPointer on the root window answers the same. */
	if (!XQueryPointer(dock_display(),
			   gdk_x11_display_get_xrootwindow(gdk_display_get_default()),
			   &root, &child, &root_x, &root_y,
			   &win_xq, &win_yq, &mask))
		return;
	mx = root_x;
	my = root_y;

	x = mx - offset_x;
	y = my - offset_y;

	calc_snap_offset(dlist, window_list, x, y, &offset_x, &offset_y);
	x += offset_x;
	y += offset_y;

	docked_list_move(dlist, x, y);
}

void dock_move_release(GtkWidget *w)
{
	GList *dlist;
	/* gtk_object_remove_data() had no GObject twin: setting the key
	 * to NULL is how qdata is removed. */
	g_object_set_data(G_OBJECT(w), "is_moving", NULL);
	g_object_set_data(G_OBJECT(w), "move_offset_x", NULL);
	g_object_set_data(G_OBJECT(w), "move_offset_y", NULL);
	if ((dlist = g_object_get_data(G_OBJECT(w), "docked_list")) != NULL)
		free_docked_list(dlist);
	g_object_set_data(G_OBJECT(w), "docked_list", NULL);
	g_object_set_data(G_OBJECT(w), "window_list", NULL);
}

gboolean dock_is_moving(GtkWidget *w)
{
	if(g_object_get_data(G_OBJECT(w),"is_moving"))
		return TRUE;
	return FALSE;
}

/* GTK2 kept window_x/window_y fresh through a configure-event handler on
 * every docked window; GTK4 deleted configure-event for moves, so
 * dock_get_widget_pos() reads the position from the X server instead and
 * the stored copy only backs a window that has no surface yet. */
GList *dock_add_window(GList *list, GtkWidget *w)
{
	list = g_list_append(list, w);
	return list;
}

/* Applied on the first map when the position was set before the window
 * was realized: GTK4 has no gtk_window_move() to queue it, and the X
 * window does not exist yet, so the move waits for the surface. */
static void dock_move_on_map(GtkWidget *w, gpointer data)
{
	Window xwin = dock_window_xid(w);
	gint x, y;

	g_signal_handlers_disconnect_by_func(w, dock_move_on_map, NULL);
	x = GPOINTER_TO_INT(g_object_get_data(G_OBJECT(w), "window_x"));
	y = GPOINTER_TO_INT(g_object_get_data(G_OBJECT(w), "window_y"));
	if (xwin == None)
		return;
	XMoveWindow(dock_display(), xwin, x, y);
}
	
void dock_set_uposition(GtkWidget *w, gint x, gint y)
{
	Window xwin = dock_window_xid(w);

	g_object_set_data(G_OBJECT(w), "window_x", GINT_TO_POINTER(x));
	g_object_set_data(G_OBJECT(w), "window_y", GINT_TO_POINTER(y));

	if (xwin != None)
		XMoveWindow(dock_display(), xwin, x, y);
	else
		/* One-shot: the handler disconnects itself on first fire. */
		g_signal_connect(w, "map", G_CALLBACK(dock_move_on_map), NULL);
}

/* cairo packs A1 in platform endianness order (see cairo.h): the first
 * pixel of a byte is the least significant bit on little-endian. */
#ifdef G_WORDS_BIGENDIAN
#define DOCK_A1_SET(row, x)	(((row)[(x) >> 3] >> (7 - ((x) & 7))) & 1)
#else
#define DOCK_A1_SET(row, x)	(((row)[(x) >> 3] >> ((x) & 7)) & 1)
#endif

/* Applies a mask raster (skin.c's region.txt polygons, CAIRO_FORMAT_A1,
 * 1 bit = visible) to a toplevel as its X shape. The bounding shape
 * clips output and input alike, which is what
 * gtk_widget_shape_combine_mask() did through XShape under GTK2; GTK4
 * has no shape API at all, so the region goes onto the X window
 * directly. An empty rect list clears the shape, so an all-clipped mask
 * makes the window invisible - the nullmask trick GTK2 used on hide.
 * The mask is in skin (logical) pixels while the X window is in device
 * pixels: with Xft.dpi above the baseline GTK raises the surface scale
 * (2 at 192 dpi), so each rect is multiplied by the surface's scale
 * factor - never hardcode the factor, the scale is not always 2.
 * Without that a scaled window gets shaped to its top-left quarter and
 * renders cropped. */
void dock_apply_shape_mask(GtkWidget *w, cairo_surface_t *mask)
{
	Display *dpy = dock_display();
	Window xwin = dock_window_xid(w);
	GdkSurface *surface;
	GArray *rects;
	guchar *data;
	gint width, height, stride, x, y, i, scale;

	if (w == NULL || xwin == None || !mask)
		return;

	surface = gtk_native_get_surface(GTK_NATIVE(w));
	scale = surface ? gdk_surface_get_scale_factor(surface) : 1;

	cairo_surface_flush(mask);
	data = cairo_image_surface_get_data(mask);
	stride = cairo_image_surface_get_stride(mask);
	width = cairo_image_surface_get_width(mask);
	height = cairo_image_surface_get_height(mask);
	if (!data || width <= 0 || height <= 0)
		return;

	/* One XRectangle per horizontal run of set pixels: the rasters
	 * come from polygons filled without antialiasing, so the runs are
	 * few and the list stays far below a single X request. */
	rects = g_array_new(FALSE, FALSE, sizeof(XRectangle));
	for (y = 0; y < height; y++)
	{
		const guchar *row = data + y * stride;

		x = 0;
		while (x < width)
		{
			gint start;

			while (x < width && !DOCK_A1_SET(row, x))
				x++;
			start = x;
			while (x < width && DOCK_A1_SET(row, x))
				x++;
			if (x > start)
			{
				XRectangle rect;

				rect.x = start * scale;
				rect.y = y * scale;
				rect.width = (x - start) * scale;
				rect.height = scale;
				g_array_append_val(rects, rect);
			}
		}
	}

	/* Batched so no single request can exceed the server's limit. */
	for (i = 0; i < (gint) rects->len; i += 8192)
	{
		XShapeCombineRectangles(dpy, xwin, ShapeBounding, 0, 0,
					 (XRectangle *) rects->data + i,
					 MIN(8192, (gint) rects->len - i),
					 i ? ShapeUnion : ShapeSet,
					 Unsorted);
	}

	g_array_free(rects, TRUE);
}
