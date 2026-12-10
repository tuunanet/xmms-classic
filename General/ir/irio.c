#include "ir.h"


static int portfd = 0;
static int portflags = 0;
static int oldflags = 0;
static struct termios oldterm;
static struct termios portterm;


int ir_open_port(char *filename)
{
	int parnum = 0;

#ifdef SUNATTEMPT
	int hand = TIOCM_DTR | TIOCM_RTS;

#endif
	int baudrate = B9600;

	if ((portfd = open(filename, O_RDWR | O_NOCTTY | O_NDELAY)) < 0)
	{
		return -1;
	}

	if (!isatty(portfd))
	{
		return -1;
	}

	if (tcgetattr(portfd, &oldterm) < 0)
	{
		return -1;
	}

	if ((oldflags = fcntl(portfd, F_GETFL)) < 0)
	{
		return -1;
	}


	portterm = oldterm;
	portflags = oldflags;

	portterm.c_cflag &= ~PARENB;
	portterm.c_cflag &= ~PARODD;
	portterm.c_cflag &= ~CSTOPB;
	portterm.c_cflag &= ~CSIZE;

	portterm.c_cflag |= CS8;
	portterm.c_cflag |= parnum;

	portterm.c_cflag |= CREAD | CLOCAL;

#ifdef CNEW_RTSCTS
	portterm.c_cflag &= ~CNEW_RTSCTS;
#else
#ifdef CRTSCTS
	portterm.c_cflag &= ~CRTSCTS;
#endif
#ifdef CRTSXOFF
	portterm.c_cflag &= ~CRTSXOFF;
#endif
#endif

	portterm.c_cc[VMIN] = 1;
	portterm.c_cc[VTIME] = 1;

	cfsetispeed(&portterm, baudrate);
	cfsetospeed(&portterm, baudrate);

	portterm.c_lflag = 0;

	portterm.c_iflag = 0;
	portterm.c_iflag |= IGNBRK;
	portterm.c_oflag &= ~OPOST;

	cfsetispeed(&portterm, baudrate);
	cfsetospeed(&portterm, baudrate);

	tcflush(portfd, TCIOFLUSH);
	if (tcsetattr(portfd, TCSANOW, &portterm) < 0)
	{
		return -1;
	}

	if (fcntl(portfd, F_SETFL, (portflags |= O_NONBLOCK)) < 0)
	{
		return -1;
	}

#ifdef SUNATTEMPT
	if (ioctl(portfd, TIOCMSET, &hand) < 0)
	{
		printf("ioctl error\n");
		return -1;
	}
#endif

	ir_usleep(IR_POWER_ON_LATENCY);

	return 0;
}

int ir_get_portfd(void)
{
	return portfd;
}


int ir_close_port(void)
{
	int retval = 0;

	if (!portfd)
	{
		errno = EBADF;
		return -1;
	}

	if (tcsetattr(portfd, TCSADRAIN, &oldterm) < 0)
	{
		retval = -1;
	}

	if (fcntl(portfd, F_SETFL, oldflags) < 0)
	{
		retval = -1;
	}

	close(portfd);
	portfd = 0;

	return retval;
}


int ir_write_char(unsigned char data)
{
	if (write(portfd, &data, 1) != 1)
		return -1;
	else
	{
#ifdef DEBUG_COMM
		printf("{%02x}", data);
		fflush(stdout);
#endif
		return 0;
	}
}


int ir_read_char(long timeout)
{
	unsigned char rdchar;
	int ok;
	fd_set rdfds;
	struct timeval tv;

	FD_ZERO(&rdfds);
	FD_SET(portfd, &rdfds);


	if (timeout < 0)
	{
		ok = select(portfd + 1, &rdfds, NULL, NULL, NULL);
	}
	else
	{
		tv.tv_sec = timeout / 1000000;
		tv.tv_usec = (timeout % 1000000);
		ok = select(portfd + 1, &rdfds, NULL, NULL, &tv);
	}

	if (ok > 0)
	{
		ok = read(portfd, &rdchar, 1);
		if (ok == 0)
		{
			return EOF;
		}
#ifdef COMM_DEBUG
		printf("[%02x]", rdchar);
		fflush(stdout);
#endif
		return rdchar;
	}
	else if (ok < 0)
	{
		return EOF - 1;
	}
	else
	{
		errno = ETIMEDOUT;
		return EOF - 1;
	}

	return 0;
}


void ir_clear_buffer(void)
{
	while (ir_read_char(IR_GARBAGE_TIMEOUT) >= 0)
		;
}


void ir_usleep(unsigned long usec)
{
	struct timeval tv;

	tv.tv_sec = usec / 1000000;
	tv.tv_usec = (usec % 1000000);
	(void) select(0, NULL, NULL, NULL, &tv);
}

