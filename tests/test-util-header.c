/* Header self-containment (follow-up routed by edj): this translation
 * unit puts xmms/util.h first, with nothing of its own before it, so
 * the header has to bring everything its own declarations need - the
 * gtk include and the WidgetEvent forward declaration behind
 * util_dialog_keypress_cb(). If either goes missing again, this file
 * stops compiling and make check goes red. */
#include "xmms/util.h"

#include <stdio.h>

int main(void)
{
	printf("TAP version 14\n");
	printf("1..1\n");
	printf("ok 1 /util-header/self-contained\n");
	return 0;
}
