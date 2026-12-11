/* Mini window manager for the popup tests: SubstructureRedirect on the
 * root, transients without USPosition centered on their parent, plain
 * windows mapped in place, ConfigureRequests honored. Built as a
 * standalone process (MINI_WM_STANDALONE) or linked in-process. */
#include <X11/Xlib.h>
#include <X11/Xatom.h>
#include <X11/Xutil.h>

#include "mini-wm.h"

Display *mini_wm_dpy = NULL;
static Window mini_wm_root = None;

static int mini_wm_ignore_handler(Display * dpy, XErrorEvent * e)
{
	return 0;
}

static void mini_wm_center_transient(Window xid)
{
	Window parent = None;
	XSizeHints hints;
	long supplied = 0;

	if (!XGetTransientForHint(mini_wm_dpy, xid, &parent) || parent == None)
		return;
	if (!(XGetWMNormalHints(mini_wm_dpy, xid, &hints, &supplied) &&
	      (hints.flags & USPosition)))
	{
		XWindowAttributes wa, pa;
		Window child;
		int px = 0, py = 0;

		if (XGetWindowAttributes(mini_wm_dpy, xid, &wa) &&
		    XGetWindowAttributes(mini_wm_dpy, parent, &pa) &&
		    XTranslateCoordinates(mini_wm_dpy, parent, mini_wm_root,
					  0, 0, &px, &py, &child))
		{
			XMoveWindow(mini_wm_dpy, xid,
				    px + (pa.width - wa.width) / 2,
				    py + (pa.height - wa.height) / 2);
		}
	}
}

gboolean mini_wm_take_over(void)
{
	mini_wm_dpy = XOpenDisplay(NULL);
	if (!mini_wm_dpy)
		return FALSE;
	mini_wm_root = DefaultRootWindow(mini_wm_dpy);
	XSetErrorHandler(mini_wm_ignore_handler);
	XSelectInput(mini_wm_dpy, mini_wm_root,
		     SubstructureRedirectMask | SubstructureNotifyMask);
	XSync(mini_wm_dpy, False);
	XSetErrorHandler(mini_wm_ignore_handler);
	return TRUE;
}

void mini_wm_handle(XEvent * ev)
{
	switch (ev->type)
	{
	case MapRequest:
		mini_wm_center_transient(ev->xmaprequest.window);
		XMapWindow(mini_wm_dpy, ev->xmaprequest.window);
		break;
	case ConfigureRequest:
		{
			XConfigureRequestEvent *e = &ev->xconfigurerequest;
			XWindowChanges wc;

			wc.x = e->x;
			wc.y = e->y;
			wc.width = e->width;
			wc.height = e->height;
			wc.border_width = e->border_width;
			wc.sibling = e->above;
			wc.stack_mode = e->detail;
			XConfigureWindow(mini_wm_dpy, e->window,
					 e->value_mask, &wc);
		}
		break;
	default:
		break;
	}
}

void mini_wm_release(void)
{
	if (!mini_wm_dpy)
		return;
	XSetErrorHandler(mini_wm_ignore_handler);
	XCloseDisplay(mini_wm_dpy);
	mini_wm_dpy = NULL;
}

#ifdef MINI_WM_STANDALONE
int main(int argc, char **argv)
{
	XSetErrorHandler(mini_wm_ignore_handler);
	if (!mini_wm_take_over())
		return 1;

	for (;;)
	{
		XEvent ev;

		XNextEvent(mini_wm_dpy, &ev);
		mini_wm_handle(&ev);
		XFlush(mini_wm_dpy);
	}
	return 0;
}
#endif
