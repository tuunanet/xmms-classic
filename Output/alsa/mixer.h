#ifndef ALSA_MIXER_H
#define ALSA_MIXER_H

#include "alsa.h"

void alsa_debug(char *str, ...) G_GNUC_PRINTF(1, 2);
int alsa_mixer_open(void);
int alsa_setup_mixer(void);
void alsa_cleanup_mixer(void);
void alsa_volume_adjust(void *data, int length, AFormat fmt, int channels);

#endif
