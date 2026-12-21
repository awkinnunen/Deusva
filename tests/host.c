/* Mini LV2 host. Run the actual .so, including the state interface. */
#include "lv2.h"
#include "state.h"
#include "urid.h"
#include <assert.h>
#include <dlfcn.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

enum { IN, OUT, LEARN, RED, SENSE, RELEASE, HUM, LISTEN, STATUS, PROGRESS, FLOOR,
       MAINS, LATENCY, ENABLED, PORTS, BLOCK=1024 };
typedef struct { uint32_t type[32],word[32]; } Store;
typedef struct { LV2_Handle h; float p[PORTS],in[BLOCK],out[BLOCK]; int fs,pos; } Host;
static const LV2_Descriptor *d;
static const LV2_State_Interface *state;
static LV2_URID map(void *ctx,const char *uri) {
    (void)ctx;
    if (strstr(uri,"#level")) return 1+uri[strlen(uri)-1]-'0';
    if (strstr(uri,"#humMask")) return 10;
    if (strstr(uri,"#Float")) return 11;
    if (strstr(uri,"#Int")) return 12;
    return 0;
}
static LV2_State_Status put(void *ctx,uint32_t key,const void *v,size_t n,uint32_t type,uint32_t flags){
    Store *s=ctx;
    assert(key>0 && key<=10 && n==4 && type && flags==3);
    memcpy(s->word+key,v,4); s->type[key]=type;
    return LV2_STATE_SUCCESS;
}
static const void *get(void *ctx,uint32_t key,size_t *n,uint32_t *type,uint32_t *flags) {
    Store *s=ctx;
    assert(key>0 && key<=10);
    *type=s->type[key]; *n=4; *flags=3;
    return *type?s->word+key:NULL;
}
static void init(Host *t,int rate,Store *s) {
    LV2_URID_Map mapper={NULL,map};
    LV2_Feature feature={LV2_URID__map,&mapper};
    const LV2_Feature *features[]={&feature,NULL};
    memset(t,0,sizeof *t);
    t->fs=rate;
    t->p[RED]=18; t->p[RELEASE]=120; t->p[LATENCY]=-1; t->p[ENABLED]=1;
    t->h=d->instantiate(d,rate,"./",features);
    assert(t->h);
    for (int i=2;i<PORTS;++i) d->connect_port(t->h,i,t->p+i);
    d->connect_port(t->h,IN,t->in); d->connect_port(t->h,OUT,t->out);
    if (s) assert(!state->restore(t->h,get,s,0,NULL));
    d->activate(t->h);
    d->run(t->h,0);
    assert(t->p[LATENCY]==0);
}
static uint32_t seed=3449;
static float noise(void){
    seed=1664525u*seed+1013904223u;
    return ((int32_t)seed)*8.0655e-13f;
}
static double play(Host *t,int samples,int hz,float amp,float hiss,int dry) {
    double sum=0;
    for (int left=samples;left>0;) {
        int n=(t->pos%509)+1;
        if (n>left) n=left;
        for (int i=0;i<n;++i) {
            double ph=2*M_PI*hz*t->pos++/t->fs;
            t->in[i]=amp*(sin(ph)+.3*sin(2*ph)) + hiss*noise();
        }
        d->run(t->h,n);
        for (int i=0;i<n;++i) {
            assert(isfinite(t->out[i]));
            if (dry) assert(t->in[i]==t->out[i]);
            sum+=t->out[i]*t->out[i];
        }
        left-=n;
    }
    return sqrt(sum/samples);
}
static void check(int fs,int hz) {
    Host t; init(&t,fs,NULL);
    assert(!t.p[STATUS]);
    play(&t,123,40,.1,1,1);
    t.p[LEARN]=1;
    play(&t,fs*2-1,hz,.003,1,1);
    assert(t.p[STATUS]==1 && t.p[PROGRESS]>99.9f);
    play(&t,1,hz,.003,1,1);
    assert(t.p[STATUS]==2 && t.p[MAINS]==hz);
    float floor=t.p[FLOOR];
    assert(floor< -50 && floor> -54);
    play(&t,fs,hz,.003,1,0); /* held button */
    assert(t.p[STATUS]==2);
    t.p[LEARN]=0;
    double rms=play(&t,fs,hz,.003,1,0);
    double attenuation=floor-20*log10(rms);
    assert(attenuation>14 && attenuation<19);
    play(&t,fs,0,0,0,0);
    memset(t.in,0,sizeof t.in);
    /* A signal well below the threshold is attenuated, but never delayed. */
    t.in[7]=.00001f;
    d->run(t.h,128);
    assert(t.out[7]>1e-6f && t.out[7]<2e-6f);
    for (int i=0;i<7;++i) assert(fabsf(t.out[i])<1e-8f);
    t.in[7]=0;
    t.in[17]=.35f;
    d->run(t.h,128);
    for (int i=0;i<128;++i) assert(fabsf(t.in[i]-t.out[i])<1e-6f);
    /* A failed second calibration must not erase the first. */
    t.p[LEARN]=1;
    play(&t,64,0,0,0,0);
    t.p[LEARN]=0;
    play(&t,2*fs-64,0,0,0,0);
    assert(t.p[STATUS]==3 && floor==t.p[FLOOR]);
    t.p[LEARN]=1;
    play(&t,fs,0,0,500,0);
    t.p[LEARN]=0;
    play(&t,fs,0,0,500,0);
    assert(t.p[STATUS]==5 && floor==t.p[FLOOR]);
    t.p[LEARN]=1;
    play(&t,fs,0,0,1,0);
    t.p[LEARN]=0;
    play(&t,fs,0,0,10,0);
    assert(t.p[STATUS]==4 && floor==t.p[FLOOR]);
    Store s={0};
    assert(!state->save(t.h,put,&s,0,NULL));
    d->cleanup(t.h);
    init(&t,fs,&s);
    assert(t.p[STATUS]==2 && fabsf(t.p[FLOOR]-floor)<.001f && t.p[MAINS]==hz);
    t.p[RED]=0; t.p[HUM]=12;
    play(&t,2*fs,hz,.03,0,0);
    rms=play(&t,fs,hz,.03,0,0);
    double cut=20*log10(.03*sqrt(.545)/rms);
    assert(cut>11 && cut<13);
    /* Disable all attenuation, test an in-place buffer and reactivation. */
    t.p[HUM]=0;
    if (d->deactivate) d->deactivate(t.h);
    d->activate(t.h);
    d->connect_port(t.h,OUT,t.in);
    t.in[0]=.05f; t.in[1]=-.08f;
    d->run(t.h,2);
    assert(t.in[0]==.05f && t.in[1]==-.08f && t.p[STATUS]==2);
    d->cleanup(t.h);
    printf("%d Hz | impulse delay 0 | noise -%.2f dB | hum %d Hz -%.2f dB | state OK\n",
           fs,attenuation,hz,cut);
}

static void transitions(void) {
    /* A quiet demo profile, no mains cuts. The louder note triggers peak
     * protection. The quieter one opens only through the band detector. */
    const float db[]={-72.207f,-72.152f,-76.554f,-84.879f,-94.623f,
                      -95.308f,-94.300f,-94.811f,-68.329f};
    Store s={0};
    for (int i=0;i<9;++i) {
        memcpy(s.word+i+1,db+i,4);
        s.type[i+1]=11;
    }
    s.type[10]=12;
    for (int quiet=0;quiet<2;++quiet) {
        Host t; init(&t,48000,&s);
        t.p[RED]=20; t.p[SENSE]=3.9f; t.p[RELEASE]=40;
        play(&t,36000,0,0,0,0);
        for (int i=0;i<BLOCK;++i) {
            double a=sin(.5*M_PI*fmin(1.,i/480.));
            t.in[i]=(quiet?.00255:.033)*a*a*sin(2*M_PI*55*i/48000.);
        }
        d->run(t.h,BLOCK);
        /* Bound sudden changes of slope while still passing the note. */
        float corner=0,peak=0;
        for (int i=2;i<BLOCK;++i) {
            corner=fmaxf(corner,fabsf(t.out[i]-2*t.out[i-1]+t.out[i-2]));
            peak=fmaxf(peak,fabsf(t.out[i]));
        }
        assert(corner<(quiet?3e-6f:1e-4f));
        assert(peak>(quiet?.002f:.031f));
        d->cleanup(t.h);
    }
    for (int ms=10;ms<=40;ms*=4) {
        Host t; init(&t,48000,&s);
        t.p[RED]=20; t.p[RELEASE]=ms;
        for (int i=0;i<960;++i) t.in[i]=1e-6f;
        d->run(t.h,960);
        float gain=t.out[959]/t.in[959];
        assert(fabsf(gain-(.1f+.9f*expf(-20.f/ms)))<.02f);
        d->cleanup(t.h);
    }
    puts("Smooth peak and band opening, 10 and 40 ms release OK");
}

static void stress(void) {
    Host t; init(&t,48000,NULL);
    t.p[LEARN]=1;
    play(&t,96000,50,.003,1,1);
    for (int r=0;r<8000;++r) {
        t.p[LEARN]=(r%901==402);
        t.p[ENABLED]=(r/7)%2;
        t.p[HUM]=r%19;
        t.p[LISTEN]=(r/4)%2;
        t.p[RED]=r%37;
        t.p[RELEASE]=10+r%491;
        t.p[SENSE]=-6+r%19;
        int n=r%1024;
        for (int i=0;i<n;++i) t.in[i]=noise()*200;
        if (r%8==0) t.in[0]=NAN;
        d->run(t.h,n);
        assert(t.p[LATENCY]==0);
        for (int i=0;i<n;++i) assert(isfinite(t.out[i]) && fabsf(t.out[i])<2);
    }
    d->cleanup(t.h);
    puts("Control stress, 8000 variable blocks OK");
}
static void bench(void) {
    const int fs=48000;
    Host t; init(&t,fs,NULL);
    t.p[LEARN]=1;
    play(&t,2*fs,50,.003,1,1);
    t.p[LEARN]=0;
    for (int r=0;r<4;++r) {
        t.p[HUM]=(r==2)?12:0;
        if (r==1) {
            t.p[LEARN]=1;
            play(&t,2*fs,50,.003,1,0);
            t.p[LEARN]=0;
            assert(t.p[MAINS]==50);
        }
        for (int i=0;i<128;++i) t.in[i]=.1*sin(2*M_PI*i/128)+noise();
        if (r==3) memset(t.in,0,sizeof t.in);
        clock_t begin=clock();
        const int seconds=40;
        for (int i=0;i<seconds*fs/128;++i) {
            t.p[LEARN]=r==0 && (i%750)==0;
            d->run(t.h,128);
        }
        double load=100.*(clock()-begin)/CLOCKS_PER_SEC/seconds;
        printf("CPU mono 48 kHz / 128, %s %.4f%% of one core\n",
            ((const char *[]){"learn","normal","hum","silence"})[r],load);
    }
    d->cleanup(t.h);
}
static void render(void) {
    Host t; init(&t,48000,NULL);
    unsigned long total=0;
    float c[6];
    while (fread(c,sizeof(float),6,stdin)==6) {
        memcpy(t.p+2,c,sizeof c);
        size_t n=fread(t.in,sizeof(float),128,stdin);
        assert(n==128);
        d->run(t.h,n);
        assert(fwrite(t.out,sizeof(float),n,stdout)==n);
        total+=n;
    }
    assert(total>0);
    d->cleanup(t.h);
}
int main(int argc,char **argv) {
    assert(argc>=2);
    void *lib=dlopen(argv[1],RTLD_NOW);
    if (!lib) {fprintf(stderr,"%s\n",dlerror());return 2;}
    LV2_Descriptor_Function load=(LV2_Descriptor_Function)dlsym(lib,"lv2_descriptor");
    assert(load && !load(1));
    d=load(0);
    assert(!strcmp(d->URI,"urn:plugarikehitys:usva"));
    state=d->extension_data(LV2_STATE__interface);
    assert(state);
    if (argc>2 && !strcmp(argv[2],"render")) render();
    else if (argc>2 && !strcmp(argv[2],"bench")) bench();
    else {
        check(44100,50); check(48000,60); check(96000,50); check(192000,60);
        transitions();
        stress();
    }
    dlclose(lib);
    return 0;
}
