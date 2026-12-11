/*  XMMS - Cross-platform multimedia player
 *  Copyright (C) 1998-2003  Peter Alm, Mikael Alm, Olle Hallnas,
 *                           Thomas Nilsson and 4Front Technologies
 *  Copyright (C) 1999-2004  Haavard Kvaalen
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

#ifndef XMMS_MAINWIN_CONTROLS_H
#define XMMS_MAINWIN_CONTROLS_H

#include "xmms.h"

gint mainwin_spos_frame_cb(gint pos);
void mainwin_spos_motion_cb(gint pos);
void mainwin_spos_release_cb(gint pos);
void mainwin_position_motioncb(gint pos);
void mainwin_position_releasecb(gint pos);
gint mainwin_volume_framecb(gint pos);
void mainwin_volume_motioncb(gint pos);
void mainwin_volume_releasecb(gint pos);
gint mainwin_balance_framecb(gint pos);
void mainwin_balance_motioncb(gint pos);
void mainwin_balance_releasecb(gint pos);
void mainwin_pl_pushed(gboolean toggled);
void read_volume(gint when);
gboolean mainwin_controls_inside(gint x, gint y);


#endif /* XMMS_MAINWIN_CONTROLS_H */
