/* The first 100 ms are a settling interval. 19 equal windows follow.
 * All storage is fixed. The audio thread never buffers input for playback. */
#pragma once
#include <math.h>
#include <stdint.h>
#include <string.h>

enum { BANDS=8, TOTAL=BANDS, ENERGIES=BANDS+1, WINDOWS=19, TONES=6 };
enum { EMPTY, LEARNING, READY, NO_SIGNAL, UNSTABLE, TOO_LOUD };
static const float tones[TONES]={50,100,150,60,120,180};
typedef struct {
    float power[ENERGIES];
    unsigned hum;  /* Bits 0..2 for 50 Hz, 3..5 for 60 Hz. */
} Profile;
typedef struct {
    double cs[TONES], sn[TONES];
    uint32_t rate;
} Plan;
typedef struct {
    uint32_t samples, boundary, count, frame;
    float sum[ENERGIES], sorted[ENERGIES][WINDOWS], partial;
    double a[TONES], b[TONES];
    float real[TONES], imag[TONES];
} Learn;

static void plan_init(Plan *p, uint32_t rate) {
    p->rate=rate;
    for (int k=0;k<TONES;++k) {
        const double w=2*M_PI*tones[k]*8.0/rate;
        p->cs[k]=cos(w);
        p->sn[k]=sin(w);
    }
}
static void learn_begin(Learn *l,const Plan *p) {
    memset(l,0,sizeof(*l));
    l->boundary=p->rate/10;
}

static int finish_learn(const Learn *l,Profile *result) {
    const float *level=l->sorted[TOTAL];
    const float mid=level[WINDOWS/2];
    if (!(mid>1e-13f)) return NO_SIGNAL;
    if (mid>0.01f) return TOO_LOUD;
    int stable=0;
    for (int i=0;i<WINDOWS;++i)
        if (level[i]>mid*.25f && level[i]<mid*4.f) ++stable;
    if (stable<13) return UNSTABLE;

    for (int b=0;b<ENERGIES;++b)
        result->power[b]=fmaxf(l->sorted[b][WINDOWS/2],1e-18f);
    /* Coherent fraction of the window power. Requiring stable phase avoids
     * identifying a random narrow peak as a mains harmonic. */
    float score[2]={0}, fraction[TONES];
    for (int k=0;k<TONES;++k) {
        const float re=l->real[k]/WINDOWS, im=l->imag[k]/WINDOWS;
        fraction[k]=re*re+im*im;
        score[k/3]+=fraction[k];
    }
    const int first=score[1]>score[0]?3:0;
    result->hum=0;
    for (int k=first;k<first+3;++k)
        if (fraction[k]>.006f) result->hum |= 1u<<k;
    return READY;
}

static int learn_tick(Learn *l,const Plan *p,const float *band,float x,Profile *result) {
    ++l->samples;
    if (l->frame) {
        for (int i=0;i<ENERGIES;++i) l->sum[i]+=band[i]*band[i];
        /* Six Goertzel probes, clocked at Fs/8 only during calibration.
         * All frequencies are integer cycles in a 100 ms window. */
        l->partial+=x;
        if ((++l->count & 7u)==0) {
            for (int k=0;k<TONES;++k) {
                double next=l->partial+2*p->cs[k]*l->a[k]-l->b[k];
                l->b[k]=l->a[k];
                l->a[k]=next;
            }
            l->partial=0;
        }
    }
    if (l->samples<l->boundary) return LEARNING;
    if (l->frame) {
        const float norm=sqrtf(2.f/(l->count*fmaxf(1e-20f,l->sum[TOTAL])));
        for (int k=0;k<TONES;++k) {
            l->real[k]+=(float)(l->a[k]-p->cs[k]*l->b[k])*norm;
            l->imag[k]+=(float)(p->sn[k]*l->b[k])*norm;
            l->a[k]=l->b[k]=0;
        }
        for (int i=0;i<ENERGIES;++i) {
            const float v=l->sum[i]/l->count;
            int j=(int)l->frame-1;
            while (j>0 && v<l->sorted[i][j-1]) {
                l->sorted[i][j]=l->sorted[i][j-1];
                --j;
            }
            l->sorted[i][j]=v;
            l->sum[i]=0;
        }
        l->partial=0;
        l->count=0;
        if (l->frame==WINDOWS) return finish_learn(l,result);
    }
    ++l->frame;
    l->boundary=p->rate*(l->frame+1)/10;
    return LEARNING;
}
