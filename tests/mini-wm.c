/* Minimal window manager used by the popup interaction tests.
 * Takes SubstructureRedirect on the root window and applies the
 * placement policy mainstream WMs use: transient windows without a
 * USPosition hint are centered on their transient parent, plain
 * windows are mapped in place, and client ConfigureRequests are
 * honored. Runs until killed.
 */
#include <X11/Xlib.h>
#include <X11/Xatom.h>
#include <X11/Xutil.h>

static Display *wm_dpy = NULL;
static Window wm_root = None;

static int wm_ignore_handler(Display * dpy, XErrorEvent * e)
{
	return 0;
}

static void wm_center_transient(Window xid)
{
	Window parent = None;
	XSizeHints hints;
	long supplied = 0;

	if (!XGetTransientForHint(wm_dpy, xid, &parent) || parent == None)
		return;
	if (!(XGetWMNormalHints(wm_dpy, xid, &hints, &supplied) &&
	      (hints.flags & USPosition)))
	{
		XWindowAttributes wa, pa;
		Window child;
		int px = 0, py = 0;

		if (XGetWindowAttributes(wm_dpy, xid, &wa) &&
		    XGetWindowAttributes(wm_dpy, parent, &pa) &&
		    XTranslateCoordinates(wm_dpy, parent, wm_root, 0, 0,
					  &px, &py, &child))
		{
			XMoveWindow(wm_dpy, xid,
				    px + (pa.width - wa.width) / 2,
				    py + (pa.height - wa.height) / 2);
		}
	}
}

int main(int argc, char **argv)
{
	XSetErrorHandler(wm_ignore_handler);
	wm_dpy = XOpenDisplay(NULL);
	if (!wm_dpy)
		return 1;
	wm_root = DefaultRootWindow(wm_dpy);
	XSelectInput(wm_dpy, wm_root,
		     SubstructureRedirectMask | SubstructureNotifyMask);
	XSync(wm_dpy, False);

	for (;;)
	{
		XEvent ev;

		XNextEvent(wm_dpy, &ev);
		switch (ev.type)
		{
		case MapRequest:
			wm_center_transient(ev.xmaprequest.window);
			XMapWindow(wm_dpy, ev.xmaprequest.window);
			break;
		case ConfigureRequest:
			{
				XConfigureRequestEvent *e =
					&ev.xconfigurerequest;
				XWindowChanges wc;

				wc.x = e->x;
				wc.y = e->y;
				wc.width = e->width;
				wc.height = e->height;
				wc.border_width = e->border_width;
				wc.sibling = e->above;
				wc.stack_mode = e->detail;
				XConfigureWindow(wm_dpy, e->window,
						 e->value_mask, &wc);
			}
			break;
		default:
			break;
		}
		XFlush(wm_dpy);
	}
	return 0;
}
