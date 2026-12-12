#ifndef OUTPUT_CORE_INTERNAL_H
#define OUTPUT_CORE_INTERNAL_H

#include <pthread.h>

#include "output_core.h"

struct output_core
{
	const OutputCoreOps *ops;
	void *ctx;

	char *buffer;
	int buffer_size;
	int prebuffer_size;
	int reserve;
	int chunk_size;
	int rd_index;
	int wr_index;
	int device_buffer_used;
	int output_time_offset;
	int written_bps;
	guint64 written;
	guint64 output_bytes;

	gboolean going;
	gboolean prebuffer;
	gboolean paused;
	gboolean do_pause;
	gboolean unpause;
	gboolean remove_prebuffer;
	gboolean realtime;

	int flush;
	gboolean flush_reset_ring;
	gboolean flush_reset_prebuffer;

	OutputCoreFormat input;
	OutputCoreFormat effect;
	OutputCoreFormat output;

	gpointer resample_buffer;
	gint resample_buffer_size;

	pthread_t thread;
	gboolean thread_started;
};

int output_core_downsample(output_core *core, gpointer data, guint length,
			   guint speed, guint espeed);
int output_core_device_write(output_core *core, const void *data, int len);

#endif
