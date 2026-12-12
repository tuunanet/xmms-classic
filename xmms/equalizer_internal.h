/*  XMMS - Cross-platform multimedia player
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
#ifndef EQUALIZER_INTERNAL_H
#define EQUALIZER_INTERNAL_H

#include "xmms.h"

extern cairo_surface_t *equalizerwin_bg;
extern GList *equalizerwin_wlist;
extern EqSlider *equalizerwin_preamp, *equalizerwin_bands[10];
extern gboolean equalizerwin_focus;

void equalizerwin_create_widgets(void);
void eq_paint_bg(SkinnedWindow * sw, cairo_t * cr);
void eq_apply_shade(SkinnedWindow * sw, gboolean shaded);

gboolean equalizerwin_scroll_event(GtkWidget * widget, WidgetEvent * event,
				   gpointer callback_data);
void equalizerwin_press(GtkWidget * widget, WidgetEvent * event,
			gpointer callback_data);
void equalizerwin_motion(GtkWidget * widget, WidgetEvent * event,
			 gpointer callback_data);
void equalizerwin_release(GtkWidget * widget, WidgetEvent * event,
			  gpointer callback_data);
void equalizerwin_focus_in(GtkWidget * widget, WidgetEvent * event,
			   gpointer callback_data);
void equalizerwin_focus_out(GtkWidget * widget, WidgetEvent * event,
			    gpointer callback_data);
gboolean equalizerwin_keypress(GtkWidget * widget, WidgetEvent * event,
			       gpointer data);

#endif
