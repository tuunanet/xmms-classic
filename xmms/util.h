/*  XMMS - Cross-platform multimedia player
 *  Copyright (C) 1998-2001  Peter Alm, Mikael Alm, Olle Hallnas,
 *                           Thomas Nilsson and 4Front Technologies
 *  Copyright (C) 1999-2991  Haavard Kvaalen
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
#ifndef UTIL_H
#define UTIL_H

#include "i18n.h"
#include "bitmapfont.h"
#include <gtk/gtk.h>

#define XMMS_LEGACY_PLAYLIST_FONT "-adobe-helvetica-bold-r-*-*-10-*"
#define XMMS_LEGACY_MAINWIN_FONT "-adobe-helvetica-medium-r-*-*-8-*"
#define XMMS_INTERIM_PLAYLIST_FONT \
	"-misc-fixed-bold-r-normal--10-*-*-*-*-*-iso10646-1"
#define XMMS_INTERIM_MAINWIN_FONT \
	"-misc-fixed-medium-r-normal--8-*-*-*-*-*-iso10646-1"
#define XMMS_INTERIM_FIXED_PLAYLIST_FONT \
	"-misc-fixed-bold-r-normal--10-*-*-*-*-*-iso8859-1"
#define XMMS_INTERIM_FIXED_MAINWIN_FONT \
	"-misc-fixed-medium-r-normal--8-*-*-*-*-*-iso8859-1"
#define XMMS_INTERIM_PROPORTIONAL_PLAYLIST_FONT \
	"-adobe-helvetica-bold-r-normal--10-*-*-*-p-*-iso8859-1"
#define XMMS_INTERIM_PROPORTIONAL_MAINWIN_FONT \
	"-adobe-helvetica-medium-r-normal--8-*-*-*-p-*-iso8859-1"
#define XMMS_INTERIM_CLASSIC_FONT "fixed"
#define XMMS_INTERIM_SEMICONDENSED_PLAYLIST_FONT \
	"-misc-fixed-bold-r-semicondensed--13-120-75-75-c-60-iso8859-1"
#define XMMS_INTERIM_LATIN1_PLAYLIST_FONT \
	"-misc-fixed-medium-r-semicondensed--12-110-75-75-c-60-iso8859-1"
#define XMMS_INTERIM_LATIN1_MAINWIN_FONT \
	"-misc-fixed-medium-r-semicondensed--13-120-75-75-c-60-iso8859-1"
#define XMMS_INTERIM_PLAYLIST_FONT_SCALE 90
#define XMMS_DEFAULT_PLAYLIST_FONT \
	"-misc-fixed-medium-r-semicondensed--12-110-75-75-c-60-iso10646-1," \
	"-misc-fixed-medium-r-semicondensed--12-110-75-75-c-60-iso8859-1"
#define XMMS_DEFAULT_MAINWIN_FONT \
	"-misc-fixed-medium-r-semicondensed--13-120-75-75-c-60-iso10646-1," \
	"-misc-fixed-medium-r-semicondensed--13-120-75-75-c-60-iso8859-1"
#define XMMS_HIDPI_PLAYLIST_FONT \
	"-misc-fixed-medium-r-normal--20-200-75-75-c-100-iso10646-1," \
	"-misc-fixed-medium-r-normal--20-200-75-75-c-100-iso8859-1"

#define XMMS_MIN_PLAYLIST_FONT_SCALE 25
#define XMMS_DEFAULT_PLAYLIST_FONT_SCALE 100
#define XMMS_MAX_PLAYLIST_FONT_SCALE 400

gint util_playlist_font_scale_for_skin_scale(gint skin_scale);

#define XMMS_DEFAULT_DPI 96
#define XMMS_MAX_SANE_DPI 4096
#define XMMS_HIDPI_DOUBLE_DPI 144
#define XMMS_SKIN_BASE_WIDTH 2560
#define XMMS_SKIN_BASE_HEIGHT 1440
#define XMMS_SKIN_MAX_SCALE 3
#define XMMS_DEFAULT_SKIN_SCALE 1.5
#define XMMS_FIRST_RUN_PLAYLIST_WIDTH 550

gchar *find_file_recursively(const char *dirname, const char *file);
void del_directory(const char *dirname);
char *read_ini_string(const char *filename, const char *section, const char *key);
char *read_ini_string_no_comment(const char *filename, const char *section, const char *key);
GArray *read_ini_array(const gchar * filename, const gchar * section, const gchar * key);
GArray *string_to_garray(const gchar * str);
void glist_movedown(GList * list);
void glist_moveup(GList * list);
void util_move_popup_window(GtkWidget *window, gint x, gint y);
void util_show_popup_window_at(GtkWidget *window, gint x, gint y);
void util_menu_popup(GMenu * menu, guint x_root, guint y_root);
void util_menu_set_action_group(const gchar * prefix, GActionGroup * group);
typedef void (*UtilUrlEntryFunc) (GtkWidget * button, GtkWidget * entry);
GtkWidget *util_create_add_url_window(const gchar * caption, UtilUrlEntryFunc ok_func, UtilUrlEntryFunc enqueue_func);
GtkWidget *util_create_filebrowser(gboolean clear_pl_on_ok);
gboolean util_filebrowser_is_dir(const gchar * path);
BitmapFont *util_font_load(gchar *name);
BitmapFont *util_font_try_load(const gchar *name);
const gchar *util_font_resolve_default(const gchar *name);
const gchar *util_font_snap_default(const gchar *canonical, gint scale_percent);
gchar *util_font_scale_name(const gchar *name, gint scale);
gchar *util_filter_text(const gchar *text);
void util_set_cursor(GtkWidget *window);
typedef struct _WidgetEvent WidgetEvent;
gboolean util_dialog_keypress_cb(GtkWidget *w, WidgetEvent *event, gpointer data);
gint util_xft_dpi_parse(const gchar *value);
gint util_xft_dpi_from_rdb(const gchar *rdb);
gint util_get_xft_dpi(void);
gint util_skin_scale_for_dpi(gint dpi);
gdouble util_skin_coefficient_for_resolution(gint width, gint height);
gint util_skin_scale_for_coefficient(gdouble coefficient);
gint util_skin_scale_for_display(gint width, gint height, gint dpi);
gint util_to_logical(gint device_px);
gdouble util_to_logical_scale(gdouble skin_scale);
void util_set_default_window_size(GtkWindow *window, gint device_width,
				  gint device_height);

#if ENABLE_NLS
    gchar* util_menu_translate(const gchar *path, gpointer func_data);
#else
#   define util_menu_translate NULL
#endif


#endif
