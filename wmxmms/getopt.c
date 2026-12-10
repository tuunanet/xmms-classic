/* Getopt for GNU.
   NOTE: getopt is now part of the C library, so if you don't know what
   "Keep this file name-space clean" means, talk to roland@gnu.ai.mit.edu
   before changing it!

   Copyright (C) 1987, 88, 89, 90, 91, 92, 93, 94, 95, 96, 97
   Free Software Foundation, Inc.

   This file is part of the GNU C Library.  Its master source is NOT part of
   the C library, however.  The master source lives in /gd/gnu/lib.

   The GNU C Library is free software; you can redistribute it and/or
   modify it under the terms of the GNU Library General Public License as
   published by the Free Software Foundation; either version 2 of the
   License, or (at your option) any later version.

   The GNU C Library is distributed in the hope that it will be useful,
   but WITHOUT ANY WARRANTY; without even the implied warranty of
   MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
   Library General Public License for more details.

   You should have received a copy of the GNU Library General Public
   License along with the GNU C Library; see the file COPYING.LIB.  If not,
   write to the Free Software Foundation, Inc., 59 Temple Place - Suite 330,
   Boston, MA 02111-1307, USA.  */

#ifndef _NO_PROTO
#define _NO_PROTO
#endif

#ifdef HAVE_CONFIG_H
#include <config.h>
#endif

#if !defined (__STDC__) || !__STDC__
#ifndef const
#define const
#endif
#endif

#include <stdio.h>


#define GETOPT_INTERFACE_VERSION 2
#if !defined (_LIBC) && defined (__GLIBC__) && __GLIBC__ >= 2
#include <gnu-versions.h>
#if _GNU_GETOPT_INTERFACE_VERSION == GETOPT_INTERFACE_VERSION
#define ELIDE_CODE
#endif
#endif

#ifndef ELIDE_CODE

#ifdef	__GNU_LIBRARY__
#include <stdlib.h>
#include <unistd.h>
#endif

#ifdef VMS
#include <unixlib.h>
#if HAVE_STRING_H - 0
#include <string.h>
#endif
#endif

#if defined (WIN32) && !defined (__CYGWIN32__)
#include <windows.h>
#define getpid() GetCurrentProcessId()
#endif

#ifndef _
#ifdef HAVE_LIBINTL_H
#include <libintl.h>
#define _(msgid)	gettext (msgid)
#else
#define _(msgid)	(msgid)
#endif
#endif


#include "getopt.h"


char *optarg = NULL;


int optind = 1;


int __getopt_initialized = 0;


static char *nextchar;


int opterr = 1;


int optopt = '?';


static enum
{
	REQUIRE_ORDER, PERMUTE, RETURN_IN_ORDER
}
ordering;

static char *posixly_correct;

#ifdef	__GNU_LIBRARY__
#include <string.h>
#define	my_index	strchr
#else


char *getenv();

static char *
     my_index(str, chr)
     const char *str;
     int chr;
{
	while (*str)
	{
		if (*str == chr)
			return (char *) str;
		str++;
	}
	return 0;
}

#ifdef __GNUC__
#if !defined (__STDC__) || !__STDC__
extern int strlen(const char *);

#endif
#endif

#endif



static int first_nonopt;
static int last_nonopt;

#ifdef _LIBC

static const char *nonoption_flags;
static int nonoption_flags_len;

static int original_argc;
static char *const *original_argv;

static void store_args(int argc, char *const *argv) __attribute__((unused));
     static void
          store_args(int argc, char *const *argv)
{
	original_argc = argc;
	original_argv = argv;
}
text_set_element(__libc_subinit, store_args);
#endif


#if defined (__STDC__) && __STDC__
static void exchange(char **);

#endif

static void
     exchange(argv)
     char **argv;
{
	int bottom = first_nonopt;
	int middle = last_nonopt;
	int top = optind;
	char *tem;


	while (top > middle && middle > bottom)
	{
		if (top - middle > middle - bottom)
		{
			int len = middle - bottom;
			register int i;

			for (i = 0; i < len; i++)
			{
				tem = argv[bottom + i];
				argv[bottom + i] = argv[top - (middle - bottom) + i];
				argv[top - (middle - bottom) + i] = tem;
			}
			top -= len;
		}
		else
		{
			int len = top - middle;
			register int i;

			for (i = 0; i < len; i++)
			{
				tem = argv[bottom + i];
				argv[bottom + i] = argv[middle + i];
				argv[middle + i] = tem;
			}
			bottom += len;
		}
	}


	first_nonopt += (optind - last_nonopt);
	last_nonopt = optind;
}


#if defined (__STDC__) && __STDC__
static const char *_getopt_initialize(int, char *const *, const char *);

#endif
static const char *
     _getopt_initialize(argc, argv, optstring)
     int argc;
     char *const *argv;
     const char *optstring;
{

	first_nonopt = last_nonopt = optind = 1;

	nextchar = NULL;

	posixly_correct = getenv("POSIXLY_CORRECT");


	if (optstring[0] == '-')
	{
		ordering = RETURN_IN_ORDER;
		++optstring;
	}
	else if (optstring[0] == '+')
	{
		ordering = REQUIRE_ORDER;
		++optstring;
	}
	else if (posixly_correct != NULL)
		ordering = REQUIRE_ORDER;
	else
		ordering = PERMUTE;

#ifdef _LIBC
	if (posixly_correct == NULL
	    && argc == original_argc && argv == original_argv)
	{
		char var[100];

		sprintf(var, "_%d_GNU_nonoption_argv_flags_", getpid());
		nonoption_flags = getenv(var);
		if (nonoption_flags == NULL)
			nonoption_flags_len = 0;
		else
			nonoption_flags_len = strlen(nonoption_flags);
	}
	else
		nonoption_flags_len = 0;
#endif

	return optstring;
}


int
    _getopt_internal(argc, argv, optstring, longopts, longind, long_only)
     int argc;
     char *const *argv;
     const char *optstring;
     const struct option *longopts;
     int *longind;
     int long_only;
{
	optarg = NULL;

	if (!__getopt_initialized || optind == 0)
	{
		optstring = _getopt_initialize(argc, argv, optstring);
		optind = 1;
		__getopt_initialized = 1;
	}

#ifdef _LIBC
#define NONOPTION_P (argv[optind][0] != '-' || argv[optind][1] == '\0'	      \
		     || (optind < nonoption_flags_len			      \
			 && nonoption_flags[optind] == '1'))
#else
#define NONOPTION_P (argv[optind][0] != '-' || argv[optind][1] == '\0')
#endif

	if (nextchar == NULL || *nextchar == '\0')
	{

		if (last_nonopt > optind)
			last_nonopt = optind;
		if (first_nonopt > optind)
			first_nonopt = optind;

		if (ordering == PERMUTE)
		{

			if (first_nonopt != last_nonopt && last_nonopt != optind)
				exchange((char **) argv);
			else if (last_nonopt != optind)
				first_nonopt = optind;


			while (optind < argc && NONOPTION_P)
				optind++;
			last_nonopt = optind;
		}


		if (optind != argc && !strcmp(argv[optind], "--"))
		{
			optind++;

			if (first_nonopt != last_nonopt && last_nonopt != optind)
				exchange((char **) argv);
			else if (first_nonopt == last_nonopt)
				first_nonopt = optind;
			last_nonopt = argc;

			optind = argc;
		}


		if (optind == argc)
		{
			if (first_nonopt != last_nonopt)
				optind = first_nonopt;
			return -1;
		}


		if (NONOPTION_P)
		{
			if (ordering == REQUIRE_ORDER)
				return -1;
			optarg = argv[optind++];
			return 1;
		}


		nextchar = (argv[optind] + 1
			    + (longopts != NULL && argv[optind][1] == '-'));
	}


	if (longopts != NULL
	    && (argv[optind][1] == '-'
		|| (long_only && (argv[optind][2] || !my_index(optstring, argv[optind][1])))))
	{
		char *nameend;
		const struct option *p;
		const struct option *pfound = NULL;
		int exact = 0;
		int ambig = 0;
		int indfound = -1;
		int option_index;

		for (nameend = nextchar; *nameend && *nameend != '='; nameend++)
			  ;

		for (p = longopts, option_index = 0; p->name; p++, option_index++)
			if (!strncmp(p->name, nextchar, nameend - nextchar))
			{
				if ((unsigned int) (nameend - nextchar)
				    == (unsigned int) strlen(p->name))
				{
					pfound = p;
					indfound = option_index;
					exact = 1;
					break;
				}
				else if (pfound == NULL)
				{
					pfound = p;
					indfound = option_index;
				}
				else
					ambig = 1;
			}

		if (ambig && !exact)
		{
			if (opterr)
				fprintf(stderr, _("%s: option `%s' is ambiguous\n"),
					argv[0], argv[optind]);
			nextchar += strlen(nextchar);
			optind++;
			optopt = 0;
			return '?';
		}

		if (pfound != NULL)
		{
			option_index = indfound;
			optind++;
			if (*nameend)
			{
				if (pfound->has_arg)
					optarg = nameend + 1;
				else
				{
					if (opterr)
						if (argv[optind - 1][1] == '-')
							fprintf(stderr,
								_("%s: option `--%s' doesn't allow an argument\n"),
								argv[0], pfound->name);
						else
							fprintf(stderr,
								_("%s: option `%c%s' doesn't allow an argument\n"),
								argv[0], argv[optind - 1][0], pfound->name);

					nextchar += strlen(nextchar);

					optopt = pfound->val;
					return '?';
				}
			}
			else if (pfound->has_arg == 1)
			{
				if (optind < argc)
					optarg = argv[optind++];
				else
				{
					if (opterr)
						fprintf(stderr,
							_("%s: option `%s' requires an argument\n"),
						 argv[0], argv[optind - 1]);
					nextchar += strlen(nextchar);
					optopt = pfound->val;
					return optstring[0] == ':' ? ':' : '?';
				}
			}
			nextchar += strlen(nextchar);
			if (longind != NULL)
				*longind = option_index;
			if (pfound->flag)
			{
				*(pfound->flag) = pfound->val;
				return 0;
			}
			return pfound->val;
		}

		if (!long_only || argv[optind][1] == '-'
		    || my_index(optstring, *nextchar) == NULL)
		{
			if (opterr)
			{
				if (argv[optind][1] == '-')
					fprintf(stderr, _("%s: unrecognized option `--%s'\n"),
						argv[0], nextchar);
				else
					fprintf(stderr, _("%s: unrecognized option `%c%s'\n"),
					argv[0], argv[optind][0], nextchar);
			}
			nextchar = (char *) "";
			optind++;
			optopt = 0;
			return '?';
		}
	}


	{
		char c = *nextchar++;
		char *temp = my_index(optstring, c);

		if (*nextchar == '\0')
			++optind;

		if (temp == NULL || c == ':')
		{
			if (opterr)
			{
				if (posixly_correct)
					fprintf(stderr, _("%s: illegal option -- %c\n"),
						argv[0], c);
				else
					fprintf(stderr, _("%s: invalid option -- %c\n"),
						argv[0], c);
			}
			optopt = c;
			return '?';
		}
		if (temp[0] == 'W' && temp[1] == ';')
		{
			char *nameend;
			const struct option *p;
			const struct option *pfound = NULL;
			int exact = 0;
			int ambig = 0;
			int indfound = 0;
			int option_index;

			if (*nextchar != '\0')
			{
				optarg = nextchar;
				optind++;
			}
			else if (optind == argc)
			{
				if (opterr)
				{
					fprintf(stderr, _("%s: option requires an argument -- %c\n"),
						argv[0], c);
				}
				optopt = c;
				if (optstring[0] == ':')
					c = ':';
				else
					c = '?';
				return c;
			}
			else
				optarg = argv[optind++];


			for (nextchar = nameend = optarg; *nameend && *nameend != '='; nameend++)
				  ;

			for (p = longopts, option_index = 0; p->name; p++, option_index++)
				if (!strncmp(p->name, nextchar, nameend - nextchar))
				{
					if ((unsigned int) (nameend - nextchar) == strlen(p->name))
					{
						pfound = p;
						indfound = option_index;
						exact = 1;
						break;
					}
					else if (pfound == NULL)
					{
						pfound = p;
						indfound = option_index;
					}
					else
						ambig = 1;
				}
			if (ambig && !exact)
			{
				if (opterr)
					fprintf(stderr, _("%s: option `-W %s' is ambiguous\n"),
						argv[0], argv[optind]);
				nextchar += strlen(nextchar);
				optind++;
				return '?';
			}
			if (pfound != NULL)
			{
				option_index = indfound;
				if (*nameend)
				{
					if (pfound->has_arg)
						optarg = nameend + 1;
					else
					{
						if (opterr)
							fprintf(stderr, _("\
%s: option `-W %s' doesn't allow an argument\n"),
								argv[0], pfound->name);

						nextchar += strlen(nextchar);
						return '?';
					}
				}
				else if (pfound->has_arg == 1)
				{
					if (optind < argc)
						optarg = argv[optind++];
					else
					{
						if (opterr)
							fprintf(stderr,
								_("%s: option `%s' requires an argument\n"),
								argv[0], argv[optind - 1]);
						nextchar += strlen(nextchar);
						return optstring[0] == ':' ? ':' : '?';
					}
				}
				nextchar += strlen(nextchar);
				if (longind != NULL)
					*longind = option_index;
				if (pfound->flag)
				{
					*(pfound->flag) = pfound->val;
					return 0;
				}
				return pfound->val;
			}
			nextchar = NULL;
			return 'W';
		}
		if (temp[1] == ':')
		{
			if (temp[2] == ':')
			{
				if (*nextchar != '\0')
				{
					optarg = nextchar;
					optind++;
				}
				else
					optarg = NULL;
				nextchar = NULL;
			}
			else
			{
				if (*nextchar != '\0')
				{
					optarg = nextchar;
					optind++;
				}
				else if (optind == argc)
				{
					if (opterr)
					{
						fprintf(stderr,
							_("%s: option requires an argument -- %c\n"),
							argv[0], c);
					}
					optopt = c;
					if (optstring[0] == ':')
						c = ':';
					else
						c = '?';
				}
				else
					optarg = argv[optind++];
				nextchar = NULL;
			}
		}
		return c;
	}
}

int
    getopt(argc, argv, optstring)
     int argc;
     char *const *argv;
     const char *optstring;
{
	return _getopt_internal(argc, argv, optstring,
				(const struct option *) 0,
				(int *) 0,
				0);
}

#endif

#ifdef TEST


int
    main(argc, argv)
     int argc;
     char **argv;
{
	int c;
	int digit_optind = 0;

	while (1)
	{
		int this_option_optind = optind ? optind : 1;

		c = getopt(argc, argv, "abc:d:0123456789");
		if (c == -1)
			break;

		switch (c)
		{
			case '0':
			case '1':
			case '2':
			case '3':
			case '4':
			case '5':
			case '6':
			case '7':
			case '8':
			case '9':
				if (digit_optind != 0 && digit_optind != this_option_optind)
					printf("digits occur in two different argv-elements.\n");
				digit_optind = this_option_optind;
				printf("option %c\n", c);
				break;

			case 'a':
				printf("option a\n");
				break;

			case 'b':
				printf("option b\n");
				break;

			case 'c':
				printf("option c with value `%s'\n", optarg);
				break;

			case '?':
				break;

			default:
				printf("?? getopt returned character code 0%o ??\n", c);
		}
	}

	if (optind < argc)
	{
		printf("non-option ARGV-elements: ");
		while (optind < argc)
			printf("%s ", argv[optind++]);
		printf("\n");
	}

	exit(0);
}

#endif
