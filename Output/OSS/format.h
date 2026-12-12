#ifndef OSS_FORMAT_H
#define OSS_FORMAT_H

#include "OSS.h"

int oss_format_from_xmms(AFormat fmt);
int oss_format_bps(int oss_fmt, int rate, int channels);

#endif
