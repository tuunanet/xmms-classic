#ifndef XMMS_OUTPUTPLUGIN_H
#define XMMS_OUTPUTPLUGIN_H

#include <glib.h>

gchar *output_plugin_find_alsa(const gchar *output_plugin_dir);
gchar *output_plugin_resolve_default(const gchar *configured,
				     const gchar *output_plugin_dir);

#endif
