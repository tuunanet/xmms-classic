/* Mini window manager for the popup tests; see mini-wm.c. */
#ifndef XMMS_TEST_MINI_WM_H
#define XMMS_TEST_MINI_WM_H

#include <X11/Xlib.h>
#include <glib.h>

extern Display *mini_wm_dpy;

gboolean mini_wm_take_over(void);
void mini_wm_handle(XEvent *ev);
void mini_wm_release(void);

#endif
