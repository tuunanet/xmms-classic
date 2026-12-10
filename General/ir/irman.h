#ifndef IRMAN_H
#define IRMAN_H

#define IR_MAX_CODE_LEN 6


#define SSEC	* 1000000
#define MSEC	* 1000
#define USEC


#define IR_POWER_ON_LATENCY		(10 MSEC)
#define IR_HANDSHAKE_GAP		(500 USEC)

#define IR_GARBAGE_TIMEOUT		(50 MSEC)
#define IR_HANDSHAKE_TIMEOUT		(2 SSEC)
#define IR_POLL_TIMEOUT			(1 MSEC)

#define IR_BLOCKING			(-1)

#define IR_CMD_ERROR			-1
#define IR_CMD_UNKNOWN			0

#define IR_HT_SIZE			271

#define IR_PORTNAME_LEN			127

#ifndef IR_SYSCONF_DIR
#define IR_SYSCONF_DIR			"/etc"
#endif
#define IR_SYSTEM_IRMANRC		IR_SYSCONF_DIR "/irman.conf"
#define IR_USER_IRMANRC			".irmanrc"

#define IR_ASK_GREETING	"please press the button for %s\n"
#define IR_ASK_REPEAT	"press %s again, to be sure...\n"
#define IR_ASK_OK	"Thankyou.\n"
#define IR_ASK_NOMATCH	"The two codes do not match.  "

#define ir_code_to_name(c)	ir_text_to_name(ir_code_to_text(c))
#define ir_name_to_code(n)	ir_text_to_code(ir_name_to_text(n))


int ir_init_commands(char *rcname, int warn);
char *ir_text_to_name(char *text);
char *ir_name_to_text(char *name);
int ir_bind(char *name, char *text);
int ir_alias(char *newname, char *name);
int ir_register_command(char *name, int command);
int ir_remove_command(char *name);
int ir_get_command(void);
int ir_poll_command(void);
void ir_free_commands(void);
unsigned char *ir_ask_for_code(char *name, int display);
void ir_set_cmd_enabled(int val);
char *ir_default_portname(void);

int ir_init(char *filename);
int ir_finish(void);
unsigned char *ir_get_code(void);
unsigned char *ir_poll_code(void);
int ir_valid_code(char *text);
char *ir_code_to_text(unsigned char *code);
unsigned char *ir_text_to_code(char *text);
void ir_set_enabled(int val);

int ir_open_port(char *filename);
int ir_get_portfd(void);
int ir_close_port(void);
int ir_write_char(unsigned char data);
int ir_read_char(long timeout);
void ir_clear_buffer(void);
void ir_usleep(unsigned long usec);


#ifdef __IR

#else

#endif

#endif

