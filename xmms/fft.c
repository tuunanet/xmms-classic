/* fft.c: Iterative implementation of a FFT
 * Copyright (C) 1999 Richard Boulton <richard@tartarus.org>
 * Convolution stuff by Ralph Loader <suckfish@ihug.co.nz>
 *
 *  This program is free software; you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation; either version 2 of the License, or
 *  (at your option) any later version.
 *
 *  This program is distributed in the hope that it will be useful,
 *  but WITHOUT ANY WARRANTY; without even the implied warranty of
 *  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 *  GNU General Public License for more details.
 *
 *  You should have received a copy of the GNU General Public License
 *  along with this program; if not, write to the Free Software
 *  Foundation, Inc., 59 Temple Place - Suite 330, Boston, MA 02111-1307, USA.
 */


#include "config.h"
#include "fft.h"

#include <glib.h>
#include <stdlib.h>
#include <math.h>
#ifndef PI
 #ifdef M_PI
  #define PI M_PI
 #else
  #define PI            3.14159265358979323846
 #endif
#endif


struct _struct_fft_state {
    float real[FFT_BUFFER_SIZE];
    float imag[FFT_BUFFER_SIZE];
};


static void fft_prepare(const sound_sample *input, float * re, float * im);
static void fft_calculate(float * re, float * im);
static void fft_output(const float *re, const float *im, float *output);
static int reverseBits(unsigned int initial);


static unsigned int bitReverse[FFT_BUFFER_SIZE];

static float sintable[FFT_BUFFER_SIZE / 2];
static float costable[FFT_BUFFER_SIZE / 2];


fft_state *fft_init(void) {
    fft_state *state;
    unsigned int i;

    state = g_malloc(sizeof (fft_state));

    for(i = 0; i < FFT_BUFFER_SIZE; i++) {
	bitReverse[i] = reverseBits(i);
    }
    for(i = 0; i < FFT_BUFFER_SIZE / 2; i++) {
	float j = 2 * PI * i / FFT_BUFFER_SIZE;
	costable[i] = cos(j);
	sintable[i] = sin(j);
    }

    return state;
}

void fft_perform(const sound_sample *input, float *output, fft_state *state) {
    fft_prepare(input, state->real, state->imag);

    fft_calculate(state->real, state->imag);

    fft_output(state->real, state->imag, output);
}

void fft_close(fft_state *state) {
    if (state)
        g_free(state);
}


static void fft_prepare(const sound_sample *input, float * re, float * im) {
    unsigned int i;
    float *realptr = re;
    float *imagptr = im;

    for(i = 0; i < FFT_BUFFER_SIZE; i++) {
	*realptr++ = input[bitReverse[i]];
	*imagptr++ = 0;
    }
}

static void fft_output(const float * re, const float * im, float *output) {
    float *outputptr = output;
    const float *realptr   = re;
    const float *imagptr   = im;
    float *endptr    = output + FFT_BUFFER_SIZE / 2;

#ifdef DEBUG
    unsigned int i, j;
#endif

    while(outputptr <= endptr) {
	*outputptr = (*realptr * *realptr) + (*imagptr * *imagptr);
	outputptr++; realptr++; imagptr++;
    }
    *output /= 4;
    *endptr /= 4;

#ifdef DEBUG
    printf("Recalculated input:\n");
    for(i = 0; i < FFT_BUFFER_SIZE; i++) {
        float val_real = 0;
        float val_imag = 0;
	for(j = 0; j < FFT_BUFFER_SIZE; j++) {
	    float fact_real = cos(- 2 * j * i * PI / FFT_BUFFER_SIZE);
	    float fact_imag = sin(- 2 * j * i * PI / FFT_BUFFER_SIZE);
	    val_real += fact_real * re[j] - fact_imag * im[j];
	    val_imag += fact_real * im[j] + fact_imag * re[j];
	}
	printf("%5d = %8f + i * %8f\n", i,
	       val_real / FFT_BUFFER_SIZE,
	       val_imag / FFT_BUFFER_SIZE);
    }
    printf("\n");
#endif
}

static void fft_calculate(float * re, float * im) {
    unsigned int i, j, k;
    unsigned int exchanges;
    float fact_real, fact_imag;
    float tmp_real, tmp_imag;
    unsigned int factfact;

    exchanges = 1;
    factfact = FFT_BUFFER_SIZE / 2;

    for(i = FFT_BUFFER_SIZE_LOG; i != 0; i--) {
	for(j = 0; j != exchanges; j++) {
	    fact_real = costable[j * factfact];
	    fact_imag = sintable[j * factfact];

	    for(k = j; k < FFT_BUFFER_SIZE; k += exchanges << 1) {
		int k1 = k + exchanges;
#ifdef DEBUG
		printf("%d %d %d\n", i,j,k);
		printf("Exchange %d with %d\n", k, k1);
		printf("Factor %9f + i * %8f\n", fact_real, fact_imag);
#endif
		tmp_real = fact_real * re[k1] - fact_imag * im[k1];
		tmp_imag = fact_real * im[k1] + fact_imag * re[k1];
		re[k1] = re[k] - tmp_real;
		im[k1] = im[k] - tmp_imag;
		re[k]  += tmp_real;
		im[k]  += tmp_imag;
#ifdef DEBUG
		for(k1 = 0; k1 < FFT_BUFFER_SIZE; k1++) {
		    printf("%5d = %8f + i * %8f\n", k1, real[k1], imag[k1]);
		}
#endif
	    }
	}
	exchanges <<= 1;
	factfact >>= 1;
    }
}

static int reverseBits(unsigned int initial) {
    unsigned int reversed = 0, loop;
    for(loop = 0; loop < FFT_BUFFER_SIZE_LOG; loop++) {
	reversed <<= 1;
	reversed += (initial & 1);
	initial >>= 1;
    }
    return reversed;
}
