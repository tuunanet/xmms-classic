#ifndef SOLARIS_DEVICE_H
#define SOLARIS_DEVICE_H

#include "Sun.h"
#include "cards.h"

extern int solaris_audiofd;
extern struct solaris_stream_attrs solaris_attrs;

char *solaris_get_audiodev(void);

#endif
