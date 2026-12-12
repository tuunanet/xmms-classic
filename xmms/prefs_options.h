#ifndef PREFS_OPTIONS_H
#define PREFS_OPTIONS_H

#include <gtk/gtk.h>

typedef struct PrefsOptions PrefsOptions;

PrefsOptions *prefs_options_new(void);
GtkWidget *prefs_options_options_page(PrefsOptions *options);
GtkWidget *prefs_options_fonts_page(PrefsOptions *options);
GtkWidget *prefs_options_title_page(PrefsOptions *options);
void prefs_options_read(PrefsOptions *options);
void prefs_options_write(PrefsOptions *options);

#endif
