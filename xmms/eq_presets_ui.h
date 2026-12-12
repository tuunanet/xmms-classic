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
#ifndef EQ_PRESETS_UI_H
#define EQ_PRESETS_UI_H

#include <gtk/gtk.h>

#include "eq_presets.h"

typedef struct
{
	EqPresetStore *store;
	GtkWidget *anchor;
	GtkWindow *parent;
	void (*apply) (gfloat preamp, const gfloat bands[EQP_BANDS]);
	void (*capture) (gfloat * preamp, gfloat bands[EQP_BANDS]);
}
EqPresetUi;

void eqpresets_ui_attach(const EqPresetUi * ui);
void eqpresets_ui_popup(const GdkRectangle * pointing);

#endif
