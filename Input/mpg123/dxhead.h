#define FRAMES_FLAG     0x0001
#define BYTES_FLAG      0x0002
#define TOC_FLAG        0x0004
#define VBR_SCALE_FLAG  0x0008

typedef struct
{
	int frames;
	int bytes;
	unsigned char toc[100];
} xing_header_t;

int mpg123_get_xing_header(xing_header_t * xing, unsigned char *buf);


int mpg123_seek_point(xing_header_t * xing, float percent);

