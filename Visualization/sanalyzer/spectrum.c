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
#include "config.h"

#include <gtk/gtk.h>
#include <math.h>

#include "xmms/plugin.h"
#include "libxmms/util.h"
#include "xmms_logo.xpm"
#include "xmms/i18n.h"


#define NUM_BANDS 16

static GtkWidget *window = NULL,*area;
/* The window background (the XMMS logo), the offscreen frame the bars
 * are stamped into, and the gradient each bar segment is copied from:
 * the old code kept these as GdkPixmaps. */
static cairo_surface_t *bg_surface = NULL, *draw_surface = NULL, *bar_surface = NULL;
static gboolean playing = FALSE;
static gint16 bar_heights[NUM_BANDS];
static gint timeout_tag;
static gdouble scale;

static void sanalyzer_init(void);
static void sanalyzer_cleanup(void);
static void sanalyzer_playback_start(void);
static void sanalyzer_playback_stop(void);
static void sanalyzer_render_freq(gint16 data[2][256]);

VisPlugin sanalyzer_vp =
{
	NULL,
	NULL,
	0,
	NULL, /* Description */
	0,
	1,		
	sanalyzer_init, /* init */
	sanalyzer_cleanup, /* cleanup */
	NULL, /* about */
	NULL, /* configure */
	NULL, /* disable_plugin */
	sanalyzer_playback_start, /* playback_start */
	sanalyzer_playback_stop, /* playback_stop */
	NULL, /* render_pcm */
	sanalyzer_render_freq  /* render_freq */
};

VisPlugin *get_vplugin_info(void)
{
	sanalyzer_vp.description =
		g_strdup_printf(_("Simple spectrum analyzer %s"), VERSION);
	return &sanalyzer_vp;
}

#define WIDTH 250
#define HEIGHT 100


static void sanalyzer_destroy_cb(GtkWidget *w,gpointer data)
{
	sanalyzer_vp.disable_plugin(&sanalyzer_vp);
}

/* gtk_widget_destroyed(): clear the static pointer when the window
 * dies. */
static void sanalyzer_destroyed(GtkWidget *w, gpointer data)
{
	*(GtkWidget **) data = NULL;
}

/* The XMMS logo as a cairo surface, painted where the old code used it
 * as the window's background pixmap. gdk_pixbuf_new_from_xpm_data() is
 * the only in-memory XPM reader GTK4 has (xmms/about.c uses it too);
 * the pixels are copied out by hand because gdk_cairo_set_source_pixbuf()
 * is deprecated as of GTK 4.20. The XPM mask is binary, so premultiplied
 * ARGB32 needs no scaling. */
static cairo_surface_t *sanalyzer_logo_surface(void)
{
	GdkPixbuf *pixbuf;
	cairo_surface_t *surface;
	guchar *src, *dst;
	int width, height, rowstride, nchannels, stride, x, y;

	pixbuf = gdk_pixbuf_new_from_xpm_data((const char **) sanalyzer_xmms_logo_xpm);
	width = gdk_pixbuf_get_width(pixbuf);
	height = gdk_pixbuf_get_height(pixbuf);
	nchannels = gdk_pixbuf_get_n_channels(pixbuf);
	rowstride = gdk_pixbuf_get_rowstride(pixbuf);
	src = gdk_pixbuf_get_pixels(pixbuf);

	surface = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, width, height);
	cairo_surface_flush(surface);
	stride = cairo_image_surface_get_stride(surface);
	dst = cairo_image_surface_get_data(surface);
	for(y = 0; y < height; y++)
	{
		guint32 *d = (guint32 *) (dst + (y * stride));
		guchar *s = src + (y * rowstride);

		for(x = 0; x < width; x++)
		{
			guchar a = (nchannels == 4) ? s[(x * nchannels) + 3] : 0xff;

			if(a)
				d[x] = 0xff000000u | ((guint32) s[x * nchannels] << 16) |
				       ((guint32) s[(x * nchannels) + 1] << 8) |
				       (guint32) s[(x * nchannels) + 2];
			else
				d[x] = 0;
		}
	}
	cairo_surface_mark_dirty(surface);
	g_object_unref(pixbuf);

	return surface;
}

/* The bar gradient the old code pre-rendered into a 25 pixel wide
 * pixmap: red through yellow through green, top to bottom. */
static cairo_surface_t *sanalyzer_bar_surface(void)
{
	cairo_surface_t *surface;
	cairo_t *cr;
	gint i;

	surface = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, 25, HEIGHT);
	cr = cairo_create(surface);
	/* One pixel wide lines: gdk_draw_line() drew single pixels. */
	cairo_set_line_width(cr, 1.0);

	for(i = 0; i < HEIGHT / 2; i++)
	{
		cairo_set_source_rgb(cr,
				     1.0,
				     ((gdouble) ((i * 255) / (HEIGHT / 2))) / 255.0,
				     0.0);
		cairo_move_to(cr, 0, i + 0.5);
		cairo_line_to(cr, 24, i + 0.5);
		cairo_stroke(cr);
	}
	for(i = 0; i < HEIGHT / 2; i++)
	{
		cairo_set_source_rgb(cr,
				     ((gdouble) (255 - ((i * 255) / (HEIGHT / 2)))) / 255.0,
				     1.0,
				     0.0);
		cairo_move_to(cr, 0, i + (HEIGHT / 2) + 0.5);
		cairo_line_to(cr, 24, i + (HEIGHT / 2) + 0.5);
		cairo_stroke(cr);
	}

	cairo_destroy(cr);
	return surface;
}

static void sanalyzer_draw(GtkDrawingArea *drawing_area, cairo_t *cr,
			   gint width, gint height, gpointer data)
{
	if(playing && draw_surface)
	{
		cairo_set_source_surface(cr, draw_surface, 0, 0);
		cairo_paint(cr);
	}
	else if(bg_surface)
	{
		cairo_set_source_surface(cr, bg_surface, 0, 0);
		cairo_paint(cr);
	}
}

static void sanalyzer_init(void)
{
	if(window)
		return;

	window = gtk_window_new();
	gtk_window_set_title(GTK_WINDOW(window),_("Spectrum analyzer"));
	/* gtk_window_set_policy(FALSE, FALSE, FALSE) becomes
	 * gtk_window_set_resizable(FALSE). */
	gtk_window_set_resizable(GTK_WINDOW(window), FALSE);
	gtk_window_set_default_size(GTK_WINDOW(window), WIDTH, HEIGHT);
	g_signal_connect(window,"destroy",G_CALLBACK(sanalyzer_destroy_cb),NULL);
	g_signal_connect(window, "destroy", G_CALLBACK(sanalyzer_destroyed), &window);

	bg_surface = sanalyzer_logo_surface();
	draw_surface = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, WIDTH, HEIGHT);
	bar_surface = sanalyzer_bar_surface();
	{
		cairo_t *cr = cairo_create(draw_surface);
		cairo_set_source_rgb(cr, 0.0, 0.0, 0.0);
		cairo_paint(cr);
		cairo_destroy(cr);
	}
	scale = HEIGHT / log(256);

	area = gtk_drawing_area_new();
	gtk_drawing_area_set_draw_func(GTK_DRAWING_AREA(area), sanalyzer_draw,
				       NULL, NULL);
	gtk_window_set_child(GTK_WINDOW(window),area);

	gtk_window_present(GTK_WINDOW(window));
}

static void sanalyzer_cleanup(void)
{
	if(window)
	{
		gtk_window_destroy(GTK_WINDOW(window));
	}
	if(draw_surface)
	{
		cairo_surface_destroy(draw_surface);
		draw_surface = NULL;
	}
	if(bg_surface)
	{
		cairo_surface_destroy(bg_surface);
		bg_surface = NULL;
	}
	if(bar_surface)
	{
		cairo_surface_destroy(bar_surface);
		bar_surface = NULL;
	}
}

/* Rebuilds the offscreen frame (black, then one gradient segment per
 * band) and asks for a repaint. The old code did this with gdk_draw_* on
 * a pixmap and let the window background show it. */
static gint draw_func(gpointer data)
{
	gint i;
	cairo_t *cr;
	
	if(!window)
	{
		timeout_tag = 0;
		return FALSE;
	}
	
	cr = cairo_create(draw_surface);
	cairo_set_source_rgb(cr, 0.0, 0.0, 0.0);
	cairo_paint(cr);

	for(i = 0; i < NUM_BANDS; i++)
	{
		gint h = bar_heights[i];
		gint dx = i * (WIDTH / NUM_BANDS);
		gint dy = HEIGHT - 1 - h;

		if(h <= 0)
			continue;
		/* The same copy gdk_draw_pixmap() did: the gradient
		 * slice from y = HEIGHT-1-h, h rows tall, lands on the
		 * same rows of the frame, (WIDTH/NUM_BANDS)-1 wide. */
		cairo_save(cr);
		cairo_set_source_surface(cr, bar_surface, dx, 0);
		cairo_rectangle(cr, dx, dy, (WIDTH / NUM_BANDS) - 1, h);
		cairo_clip(cr);
		cairo_paint(cr);
		cairo_restore(cr);
	}
	cairo_destroy(cr);
	cairo_surface_mark_dirty(draw_surface);

	gtk_widget_queue_draw(area);
	return TRUE;
}

static void sanalyzer_playback_start(void)
{
	if(window)
	{
		playing = TRUE;
		gtk_widget_queue_draw(area);
	}
}


static void sanalyzer_playback_stop(void)
{
	if(window)
	{
		playing = FALSE;
		gtk_widget_queue_draw(area);
	}
}


static void sanalyzer_render_freq(gint16 data[2][256])
{
	gint i,c;
	gint y;

	gint xscale[] = {0, 1, 2, 3, 5, 7, 10, 14, 20, 28, 40, 54, 74, 101, 137, 187, 255};
	
	if(!window)
		return;
	for(i = 0; i < NUM_BANDS; i++)
	{
		for(c = xscale[i], y = 0; c < xscale[i + 1]; c++)
		{
			if(data[0][c] > y)
				y = data[0][c];
		}
		y >>= 7;
		if(y != 0)
		{
			y = (gint)(log(y) * scale);
			if(y > HEIGHT - 1)
				y = HEIGHT - 1;
		}
 
		if(y > bar_heights[i])
			bar_heights[i] = y;
		else if(bar_heights[i] > 4)
			bar_heights[i] -= 4;
		else
			bar_heights[i] = 0;
		
	}
	draw_func(NULL);
	return;			
}
