#ifndef XMMS_UTIL_H
#define XMMS_UTIL_H
#include <gtk/gtk.h>

#ifdef __cplusplus
extern "C" {
#endif

GtkWidget *xmms_show_message(gchar * title, gchar * text, gchar * button_text, gboolean modal, GCallback button_action, gpointer action_data);
gboolean xmms_check_realtime_priority(void);
void xmms_usleep(gint usec);

/* gtk_box_pack_start()'s expand/fill/padding triplet becomes append
 * plus the expand flags and margins on the child. Header-local so the
 * player and every plugin dialog share one definition instead of a
 * static copy each (xmms/prefswin.c, Input/{vorbis,mpg123,cdaudio,
 * mikmod}). */
static inline void xmms_box_pack_start(GtkBox * box, GtkWidget * child,
				       gboolean expand, gint padding)
{
	gtk_box_append(box, child);
	if (expand)
	{
		gtk_widget_set_hexpand(child, TRUE);
		gtk_widget_set_vexpand(child, TRUE);
	}
	if (padding)
	{
		gtk_widget_set_margin_start(child, padding);
		gtk_widget_set_margin_end(child, padding);
		gtk_widget_set_margin_top(child, padding);
		gtk_widget_set_margin_bottom(child, padding);
	}
}

#ifdef __cplusplus
}
#endif
	
#endif
