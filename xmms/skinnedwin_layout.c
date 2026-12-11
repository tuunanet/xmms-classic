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
#include "xmms.h"
#include "skinnedwin_internal.h"

typedef struct
{
	gint x, y, w, h;
} SWDockGeom;

static gboolean sw_dock_resnap_pair(GtkWidget * follower, gint * fx, gint * fy,
				    gint fw, gint fh,
				    const SWDockGeom * leader_old,
				    const SWDockGeom * leader_new)
{
	gint nx = *fx, ny = *fy;

	if (abs(*fx - leader_old->x) <= cfg.snap_distance)
	{
		if (abs(*fy - (leader_old->y + leader_old->h)) <= cfg.snap_distance)
			ny = leader_new->y + leader_new->h;
		else if (abs((*fy + fh) - leader_old->y) <= cfg.snap_distance)
			ny = leader_new->y - fh;
	}
	if (abs(*fy - leader_old->y) <= cfg.snap_distance)
	{
		if (abs(*fx - (leader_old->x + leader_old->w)) <= cfg.snap_distance)
			nx = leader_new->x + leader_new->w;
		else if (abs((*fx + fw) - leader_old->x) <= cfg.snap_distance)
			nx = leader_new->x - fw;
	}
	if (nx == *fx && ny == *fy)
		return FALSE;
	*fx = nx;
	*fy = ny;
	dock_set_uposition(follower, nx, ny);
	return TRUE;
}

static void sw_resnap_group(SkinnedWindow * main_sw, SkinnedWindow * eq_sw,
			    SkinnedWindow * pl_sw,
			    const SWDockGeom * main_old,
			    const SWDockGeom * eq_old,
			    const SWDockGeom * pl_old, gboolean eq_resized)
{
	SWDockGeom main_new, eq_new, pl_new;

	main_new = *main_old;
	main_new.w = skinnedwin_device_w(main_sw);
	main_new.h = skinnedwin_device_h(main_sw);

	eq_new = *eq_old;
	if (eq_resized)
	{
		eq_new.w = skinnedwin_device_w(eq_sw);
		eq_new.h = skinnedwin_device_h(eq_sw);
	}

	pl_new = *pl_old;
	pl_new.w = skinnedwin_device_w(pl_sw);
	pl_new.h = skinnedwin_device_h(pl_sw);

	if (eq_resized)
		sw_dock_resnap_pair(skinnedwin_window(eq_sw), &eq_new.x, &eq_new.y,
				    eq_new.w, eq_new.h, main_old, &main_new);
	if (eq_resized &&
	    sw_dock_resnap_pair(skinnedwin_window(pl_sw), &pl_new.x, &pl_new.y,
				pl_new.w, pl_new.h, eq_old, &eq_new))
		return;
	sw_dock_resnap_pair(skinnedwin_window(pl_sw), &pl_new.x, &pl_new.y,
			    pl_new.w, pl_new.h, main_old, &main_new);
}

void skinnedwin_assert_device_size(SkinnedWindow * sw)
{
	gint w, h;

	dock_get_widget_size(skinnedwin_window(sw), &w, &h);
	g_assert_cmpint(w, ==, skinnedwin_device_w(sw));
	g_assert_cmpint(h, ==, skinnedwin_device_h(sw));
}

void skinnedwin_set_scale_all(gboolean ds, gint target)
{
	SkinnedWindow *main_sw = skinnedwin_by_role(SKINNED_ROLE_PLAYER);
	SkinnedWindow *eq_sw = skinnedwin_by_role(SKINNED_ROLE_EQUALIZER);
	SkinnedWindow *pl_sw = skinnedwin_by_role(SKINNED_ROLE_PLAYLIST);
	gboolean eq_resized;
	gint old_scale, new_scale, height;
	SWDockGeom main_old, eq_old, pl_old;

	if (!main_sw || !eq_sw || !pl_sw)
		return;

	old_scale = cfg.doublesize + 1;
	new_scale = ds ? target : 1;
	if (new_scale < 1)
		new_scale = 1;
	cfg.doublesize = new_scale - 1;
	eq_resized = cfg.eq_doublesize_linked;

	height = cfg.player_shaded ? 14 : 116;

	dock_get_widget_pos(skinnedwin_window(main_sw), &main_old.x, &main_old.y);
	dock_get_widget_pos(skinnedwin_window(eq_sw), &eq_old.x, &eq_old.y);
	dock_get_widget_pos(skinnedwin_window(pl_sw), &pl_old.x, &pl_old.y);
	if (cfg.show_wm_decorations)
	{
		main_old.w = 275 * old_scale;
		main_old.h = height * old_scale;
		eq_old.w = 275 * old_scale;
		eq_old.h = (cfg.equalizer_shaded ? 14 : 116) * old_scale;
		pl_old.w = cfg.playlist_width * old_scale;
		pl_old.h = (cfg.playlist_shaded ? 14 : cfg.playlist_height) *
			old_scale;
	}
	else
	{
		dock_get_widget_size(skinnedwin_window(main_sw),
				     &main_old.w, &main_old.h);
		dock_get_widget_size(skinnedwin_window(eq_sw),
				     &eq_old.w, &eq_old.h);
		dock_get_widget_size(skinnedwin_window(pl_sw),
				     &pl_old.w, &pl_old.h);
	}

	dock_resize(dock_window_list, skinnedwin_window(main_sw), 275 * new_scale,
		    height * new_scale);
	skinnedwin_set_shape_mask(main_sw);
	skinnedwin_draw(main_sw, TRUE);
	if (!cfg.show_wm_decorations)
		skinnedwin_assert_device_size(main_sw);

	if (eq_resized)
	{
		skinnedwin_apply_scale(eq_sw);
		if (!cfg.show_wm_decorations)
			skinnedwin_assert_device_size(eq_sw);
	}
	skinnedwin_apply_scale(pl_sw);
	if (!cfg.show_wm_decorations)
		skinnedwin_assert_device_size(pl_sw);

	sw_resnap_group(main_sw, eq_sw, pl_sw, &main_old, &eq_old, &pl_old,
			eq_resized);
}

void skinnedwin_resnap_startup(gboolean positions_scaled)
{
	SkinnedWindow *main_sw = skinnedwin_by_role(SKINNED_ROLE_PLAYER);
	SkinnedWindow *eq_sw = skinnedwin_by_role(SKINNED_ROLE_EQUALIZER);
	SkinnedWindow *pl_sw = skinnedwin_by_role(SKINNED_ROLE_PLAYLIST);
	SWDockGeom main_old, eq_old, pl_old;

	if (!main_sw || !eq_sw || !pl_sw)
		return;

	main_old.x = cfg.player_x;
	main_old.y = cfg.player_y;
	eq_old.x = cfg.equalizer_x;
	eq_old.y = cfg.equalizer_y;
	pl_old.x = cfg.playlist_x;
	pl_old.y = cfg.playlist_y;
	if (positions_scaled && !cfg.show_wm_decorations)
	{
		dock_get_widget_size(skinnedwin_window(main_sw),
				     &main_old.w, &main_old.h);
		dock_get_widget_size(skinnedwin_window(eq_sw),
				     &eq_old.w, &eq_old.h);
		dock_get_widget_size(skinnedwin_window(pl_sw),
				     &pl_old.w, &pl_old.h);
	}
	else
	{
		main_old.w = 275;
		main_old.h = cfg.player_shaded ? 14 : 116;
		eq_old.w = 275;
		eq_old.h = cfg.equalizer_shaded ? 14 : 116;
		pl_old.w = cfg.playlist_width;
		pl_old.h = cfg.playlist_shaded ? 14 : cfg.playlist_height;
	}

	sw_resnap_group(main_sw, eq_sw, pl_sw, &main_old, &eq_old, &pl_old,
			cfg.eq_doublesize_linked);
}

