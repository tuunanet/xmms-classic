#include "ir.h"

static unsigned char *ir_read_code(unsigned long timeout);

static int ir_hex_to_int(unsigned char hex);

static int ir_enabled = 0;

static char ir_hexdigit[16] =
{
	'0', '1', '2', '3', '4', '5', '6', '7', '8', '9', 'a', 'b', 'c', 'd', 'e', 'f'
};


static unsigned char *ir_read_code(unsigned long timeout)
{
	static unsigned char codebuf[IR_MAX_CODE_LEN];
	int i, datum;

	datum = ir_read_char(timeout);
	if (datum < 0)
		return NULL;

	codebuf[0] = (unsigned char) datum;

	for (i = 1; i < ircfg.codelen; i++)
	{
		datum = ir_read_char(IR_POLL_TIMEOUT);
		if (datum < 0)
		{
			return NULL;
		}
		else
		{
			codebuf[i] = (unsigned char) datum;
		}
	}

	return codebuf;
}

unsigned char *ir_get_code(void)
{
	if (!ir_enabled)
	{
		errno = ENXIO;
		return NULL;
	}

	return ir_read_code(IR_BLOCKING);
}

unsigned char *ir_poll_code(void)
{
	if (!ir_enabled)
	{
		errno = ENXIO;
		return NULL;
	}

	return ir_read_code(0);
}

int ir_valid_code(char *text)
{
	char *c;

	if (strlen(text) != ircfg.codelen * 2)
		return 0;

	for (c = text; *c; c++)
		if (!isxdigit(*c))
			return 0;

	return 1;
}

char *ir_code_to_text(unsigned char *code)
{
	static char text[2 * IR_MAX_CODE_LEN + 1];
	int i;
	char *j;

	j = text;
	for (i = 0; i < ircfg.codelen; i++)
	{
		*j++ = ir_hexdigit[(code[i] >> 4) & 0x0f];
		*j++ = ir_hexdigit[code[i] & 0x0f];
	}
	*j = '\0';

	return text;
}

static int ir_hex_to_int(unsigned char hex)
{
	if (hex >= '0' && hex <= '9')
		return hex - '0';

	hex = tolower(hex);
	if (hex >= 'a' && hex <= 'f')
		return hex - 'a' + 10;

	return 0;
}

unsigned char *ir_text_to_code(char *text)
{
	static char code[IR_MAX_CODE_LEN];
	int i;
	char *j;

	j = text;
	for (i = 0; i < ircfg.codelen; i++)
	{
		if (!j[0] || !j[1])
		{
			break;
		}
		code[i] = (ir_hex_to_int(*j++) << 4) & 0xf0;
		code[i] += (ir_hex_to_int(*j++)) & 0x0f;
	}

	for (; i < ircfg.codelen; i++)
		code[i] = '\0';

	return code;
}

void ir_set_enabled(int val)
{
	ir_enabled = val;
}

