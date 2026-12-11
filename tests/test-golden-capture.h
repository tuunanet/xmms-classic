/* Golden-image settle engine and capture mode for test-golden-parity. */
#include <gdk-pixbuf/gdk-pixbuf.h>
#include <glib.h>

#ifndef XMMS_TEST_GOLDEN_CAPTURE_H
#define XMMS_TEST_GOLDEN_CAPTURE_H

#define GOLDEN_SCREEN_GEOMETRY "1920x1440x24"
#define GOLDEN_SHADED_HEIGHT 14
#define GOLDEN_WAIT_ATTEMPTS 150
#define GOLDEN_WAIT_DELAY_US 20000

typedef struct
{
	const gchar *id;
	const gchar *title;
	guint base_width;
	guint base_height;
} GoldenWindow;

typedef struct
{
	const gchar *label;
	const gchar *scale_text;
	gfloat scale;
	gboolean shaded;
} GoldenCombo;

extern const GoldenWindow golden_windows[];
extern const guint golden_window_count;
extern const GoldenCombo golden_combos[];
extern const guint golden_combo_count;

typedef struct
{
	guint run;
	gint64 run_start_us;
} GoldenSettle;

typedef enum
{
	GOLDEN_SETTLE_HOLD,
	GOLDEN_SETTLE_ACCEPT
} GoldenSettleDecision;

void golden_settle_reset(GoldenSettle *settle);
GoldenSettleDecision golden_settle_step(GoldenSettle *settle,
					gboolean changed, gint64 now_us);

typedef struct
{
	const gchar *binary;
	gboolean attempted;
	GdkPixbuf **images;
	gchar **errors;
	guint count;
} GoldenCapture;

GoldenCapture *golden_capture_new(const gchar *binary, guint count);
void golden_capture_free(GoldenCapture *capture);
void golden_capture_all(const gchar *display_name, GoldenCapture *capture);
gchar *golden_capture_image_name(guint index);
int golden_capture_run_mode(int argc, char **argv);

#endif
