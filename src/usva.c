/* SPDX-License-Identifier: GPL-3.0-or-later
 * Deusva, mono LV2 noise reducer for MOD Dwarf. */
#include <stdatomic.h>
#include <stdlib.h>
#include "lv2.h"
#include "state.h"
#include "urid.h"
#include "learn.h"

#define USVA_URI "urn:plugarikehitys:usva"
enum Port { IN, OUT, LEARN, REDUCTION, SENSITIVITY, RELEASE, HUM, LISTEN,
            STATUS, PROGRESS, FLOOR_DB, MAINS, LATENCY, ENABLED, PORTS };
enum { GROUPS=4, STEP=32 };
typedef struct { float inv,z; } HP;
typedef struct { float a1,a2,a3,damp,s1,s2,mix; } Notch;
typedef struct {
    HP detect[BANDS-1], shelf[GROUPS-1], protect[GROUPS-1];
    Notch notch[TONES];
    float sum[ENERGIES], energy[ENERGIES], factor[ENERGIES];
    float gain[GROUPS], opening[GROUPS], target[GROUPS], listen, previous;
    float sensitivity, release, reduction, minimum, decay;
    unsigned n, hold;
    int pressed, status;
    Learn learn;
} Engine;

/* Only the audio thread publishes a profile. State save can happen on a
 * different thread. Single-word atomics keep the audio path wait-free. */
typedef struct {
    atomic_uint revision, hum;
    _Atomic float power[ENERGIES];
    LV2_URID keys[ENERGIES], mask, f32, integer;
} Snapshot;
typedef struct {
    float *port[PORTS];
    Plan plan;
    Profile profile;
    Snapshot saved;
    Engine e;
    unsigned fade_samples, wet;
    int started;
    float floor_db, open, rapid, edge_scale, smooth, rms[ENERGIES];
} Usva;

static void publish(Usva *u, const Profile *p) {
    u->profile=*p;
    const int ready=p->power[TOTAL]>0;
    u->floor_db=ready?10.f*log10f(p->power[TOTAL]):-140.f;
    u->e.status=ready?READY:EMPTY;
    u->e.sensitivity=-100;
    Snapshot *s=&u->saved;
    unsigned n=atomic_load(&s->revision);
    atomic_store(&s->revision,n+1);
    for (int i=0;i<ENERGIES;++i) atomic_store(&s->power[i],p->power[i]);
    atomic_store(&s->hum,p->hum);
    atomic_store(&s->revision,n+2);
}

static LV2_State_Status save(LV2_Handle handle,LV2_State_Store_Function store,
      LV2_State_Handle ctx,uint32_t flags,const LV2_Feature *const *features) {
    (void)flags; (void)features;
    Snapshot *s=&((Usva *)handle)->saved;
    if (!s->f32) return LV2_STATE_ERR_NO_FEATURE;
    Profile p;
    for (;;) {
        unsigned n=atomic_load(&s->revision);
        if (n&1) continue;
        for (int i=0;i<ENERGIES;++i) p.power[i]=atomic_load(&s->power[i]);
        p.hum=atomic_load(&s->hum);
        if (n==atomic_load(&s->revision)) break;
    }
    if (!p.power[TOTAL]) return LV2_STATE_SUCCESS;
    const uint32_t f=LV2_STATE_IS_POD|LV2_STATE_IS_PORTABLE;
    /* Use dB so even hosts with limited TTL decimal precision keep quiet bins. */
    for (int i=0;i<ENERGIES;++i) {
        float db=10.f*log10f(p.power[i]);
        LV2_State_Status err=store(ctx,s->keys[i],&db,sizeof db,s->f32,f);
        if (err) return err;
    }
    int32_t mask=(int32_t)p.hum;
    return store(ctx,s->mask,&mask,sizeof mask,s->integer,f);
}
static LV2_State_Status restore(LV2_Handle handle,LV2_State_Retrieve_Function get,
      LV2_State_Handle ctx,uint32_t flags,const LV2_Feature *const *features) {
    (void)flags; (void)features;
    Usva *u=handle;
    Snapshot *s=&u->saved;
    if (!s->f32) return LV2_STATE_ERR_NO_FEATURE;
    Profile p={0};
    uint32_t type,f;
    size_t size;
    for (int i=0;i<ENERGIES;++i) {
        const void *value=get(ctx,s->keys[i],&size,&type,&f);
        if (!value && !i) { publish(u,&p); return LV2_STATE_SUCCESS; }
        if (!value || type!=s->f32 || size!=sizeof(float)) return LV2_STATE_ERR_BAD_TYPE;
        float db;
        memcpy(&db,value,sizeof db);
        if (!isfinite(db)||db< -181 || db>1) return LV2_STATE_ERR_BAD_TYPE;
        p.power[i]=powf(10.f,.1f*db);
    }
    const void *m=get(ctx,s->mask,&size,&type,&f);
    if (!m || type!=s->integer || size!=sizeof(int32_t)) return LV2_STATE_ERR_BAD_TYPE;
    int32_t mask;
    memcpy(&mask,m,sizeof mask);
    if (mask<0 || (mask>7 && (mask>56 || (mask&7)))) return LV2_STATE_ERR_BAD_TYPE;
    p.hum=(unsigned)mask;
    publish(u,&p);
    return LV2_STATE_SUCCESS;
}
static const void *extension(const char *uri) {
    static const LV2_State_Interface state={save,restore};
    return !strcmp(uri,LV2_STATE__interface)?&state:NULL;
}

static LV2_Handle create(const LV2_Descriptor *d,double rate,const char *path,
                         const LV2_Feature *const *features) {
    (void)d; (void)path;
    if (!(rate>=16000 && rate<=384000)) return NULL;
    Usva *u=calloc(1,sizeof *u);
    if (!u) return NULL;
    Snapshot *s=&u->saved;
    atomic_init(&s->revision,0); atomic_init(&s->hum,0);
    for (int i=0;i<ENERGIES;++i) atomic_init(&s->power[i],0.f);
    for (int i=0;features && features[i];++i) {
        if (strcmp(features[i]->URI,LV2_URID__map)) continue;
        const LV2_URID_Map *map=features[i]->data;
        char key[]=USVA_URI "#level0";
        for (int j=0;j<ENERGIES;++j) {
            key[sizeof key-2]=(char)('0'+j);
            s->keys[j]=map->map(map->handle,key);
        }
        s->mask=map->map(map->handle,USVA_URI "#humMask");
        s->f32=map->map(map->handle,"http://lv2plug.in/ns/ext/atom#Float");
        s->integer=map->map(map->handle,"http://lv2plug.in/ns/ext/atom#Int");
    }
    plan_init(&u->plan,(uint32_t)(rate+.5));
    u->fade_samples=(unsigned)(rate*.008+.5);
    u->floor_db=-140.f;
    u->open=1.f-expf(-1.f/(.0007f*rate));
    u->rapid=1.f-expf(-1.f/(.00013f*rate));
    u->edge_scale=(float)(rate/48000.);
    u->smooth=1.f-expf(-1.f/(.004f*rate));
    for (int j=0;j<ENERGIES;++j) {
        float tau=j<2?.030f:j<4?.017f:.008f;
        u->rms[j]=1.f-expf(-STEP/(tau*rate));
    }
    return u;
}

static void connect_port(LV2_Handle handle,uint32_t port,void *ptr) {
    if (port<PORTS) ((Usva *)handle)->port[port]=ptr;
}
static void activate(LV2_Handle handle) {
    Usva *u=handle;
    Engine *e=&u->e;
    u->started=0;
    u->wet=0;
    memset(e,0,sizeof *e);
    const float fs=u->plan.rate;
    e->status=u->profile.power[TOTAL]?READY:EMPTY;
    e->sensitivity=e->release=e->reduction=-100.f;
    const float split[]={380,1600,3200};
    for (int i=0;i<BANDS-1;++i) e->detect[i].inv=1.f/(1.f+tanf(M_PI*(80<<i)/fs));
    for (int i=0;i<GROUPS-1;++i) e->shelf[i].inv=1.f/(1.f+tanf(M_PI*split[i]/fs));
    for (int i=0;i<GROUPS;++i) e->gain[i]=e->opening[i]=e->target[i]=1;
    for (int i=0;i<GROUPS-1;++i) e->protect[i].inv=1.f/(1.f+tanf(M_PI*split[i]*0.15f/fs));
    for (int k=0;k<TONES;++k) {
        Notch *n=&e->notch[k];
        float g=tanf(M_PI*tones[k]/fs);
        n->damp=1.f/tones[k];  /* 1 Hz bandwidth */
        n->a1=1.f/(1.f+g*(g+n->damp));
        n->a2=g*n->a1;
        n->a3=g*n->a2;
    }
}

static inline float highpass(HP *h,float x) {
    const float y=(x-h->z)*h->inv;
    h->z=2.f*(x-y)-h->z;
    return y;
}
static inline float notch(Notch *s,float x,float target,float slew) {
    s->mix+=slew*(target-s->mix);
    if (target==0 && s->mix<1e-6f) {
        s->s1=s->s2=s->mix=0;
        return x;
    }
    const float v3=x-s->s2;
    const float v1=s->a1*s->s1+s->a2*v3;
    const float v2=s->s2+s->a2*s->s1+s->a3*v3;
    s->s1=2*v1-s->s1;
    s->s2=2*v2-s->s2;
    return x-s->mix*s->damp*v1;
}
static float control(Usva *u,int index,float def,float lo,float hi) {
    float v=u->port[index]?*u->port[index]:def;
    return isfinite(v)?fminf(hi,fmaxf(lo,v)):def;
}
static void thresholds(Usva *u,float sensitivity) {
    Engine *e=&u->e;
    if (sensitivity==e->sensitivity) return;
    e->sensitivity=sensitivity;
    const float scale=powf(10.f,-.1f*sensitivity);
    for (int b=0;b<ENERGIES;++b)
        e->factor[b]=scale/fmaxf(1e-18f,u->profile.power[b]);
}

/* The control clock only updates targets. Audio and the attack guard run on
 * each current sample. Higher-band activity also protects the lower mids. */
static void update(Usva *u) {
    Engine *e=&u->e;
    float peak=0.f;
    for (int i=TOTAL;i>=0;--i) {
        e->energy[i]+=u->rms[i]*(e->sum[i]/STEP-e->energy[i]);
        e->sum[i]=0;
        if (e->energy[i]<1e-30f) e->energy[i]=0;
        const float ratio=e->energy[i]*e->factor[i];
        if (i==TOTAL) continue;
        peak=fmaxf(peak,ratio*(i<2?.76f:1.f));
        if ((i&1)==0) {
            if (!i) peak=fmaxf(peak,e->energy[TOTAL]*e->factor[TOTAL]);
            float v=fminf(1.f,fmaxf(0.f,(peak-1.6f)*.225f));
            v=v*v*(3.f-2.f*v);
            e->target[i/2]=e->minimum+(1.f-e->minimum)*v;
        }
    }
    e->n=0;
}
static inline void report(Usva *u,int index,float v) {
    if (u->port[index]) *u->port[index]=v;
}
static void meters(Usva *u) {
    const Engine *e=&u->e;
    report(u,STATUS,e->status);
    report(u,PROGRESS,e->status==LEARNING?50.f*e->learn.samples/u->plan.rate:0.f);
    report(u,FLOOR_DB,u->floor_db);
    report(u,MAINS,u->profile.hum?(u->profile.hum&7?50:60):0);
    report(u,LATENCY,0);
}
static inline float sanitize(float x) {
    return isfinite(x) && fabsf(x)<=1e8f ? x : 0.f;
}
/* The peak detector requests a hold, never a hard switch at the threshold.
 * A fast, strong leading edge can still pass on its very first sample.
 * Measure rising magnitude, so zero crossings and falling edges don't open
 * the bands just because a bass note has a large amplitude. */
static inline void advance_gains(Usva *u,float x) {
    Engine *e=&u->e;
    const float magnitude=fabsf(x);
    const float trigger=49.f*fmaxf(u->profile.power[TOTAL],e->energy[TOTAL]);
    const int peak=x*x>trigger;
    if (peak) e->hold=u->plan.rate/100;
    float attack=e->hold?u->rapid:u->open;
    if (peak) {
        const float rise=(magnitude-e->previous)*u->edge_scale;
        if (rise>0 && rise*rise>.01f*trigger) {
            const float edge=fminf(1.f,(rise*rise/trigger-.01f)/.99f);
            const float excess=fminf(1.f,(x*x-trigger)/(3.f*trigger));
            const float w=edge*excess;
            attack+=(1.f-attack)*(w*w*(3.f-2.f*w));
        }
    }
    e->previous=magnitude;
    for (int j=0;j<GROUPS;++j) {
        const float goal=e->hold?1.f:e->target[j];
        const float diff=goal-e->gain[j];
        if (diff>0) {
            /* Two cascaded stages round the corners of the 32-frame
             * targets. Limit the first stage if a target drops mid-rise. */
            e->opening[j]=fminf(e->opening[j],goal);
            e->opening[j]+=attack*(goal-e->opening[j]);
            e->gain[j]+=attack*(e->opening[j]-e->gain[j]);
        } else {
            e->gain[j]+=diff*(j==3?e->decay*2.f:e->decay);
            e->opening[j]=e->gain[j];
        }
        if (fabsf(diff)<1e-5f) e->opening[j]=e->gain[j]=goal;
    }
    if (e->hold) --e->hold;
}
static void dry(Usva *u,uint32_t first,uint32_t count) {
    for (uint32_t i=first;i<count;++i) u->port[OUT][i]=sanitize(u->port[IN][i]);
}
/* Drop the old note and notch tails once, keeping coefficients, profile and
 * LEARN edge state. No allocation or filter redesign on the audio thread. */
static void sleep_filters(Engine *e) {
    e->n=e->hold=0;
    e->listen=e->previous=0;
    memset(e->sum,0,sizeof e->sum);
    memset(e->energy,0,sizeof e->energy);
    for (int j=0;j<BANDS-1;++j) e->detect[j].z=0;
    for (int j=0;j<GROUPS-1;++j) e->shelf[j].z=e->protect[j].z=0;
    for (int j=0;j<GROUPS;++j) e->gain[j]=e->opening[j]=e->target[j]=1;
    for (int k=0;k<TONES;++k) e->notch[k].s1=e->notch[k].s2=e->notch[k].mix=0;
}

static void run(LV2_Handle handle,uint32_t count) {
    Usva *u=handle;
    Engine *e=&u->e;
    const int enabled=control(u,ENABLED,1,0,1)>.5f;
    const int pressed=control(u,LEARN,0,0,1)>.5f;
    if (!u->started) {
        u->wet=enabled?u->fade_samples:0;
        /* A restored board can have the momentary button saved high. */
        if (u->profile.power[TOTAL]) e->pressed=pressed;
        if (count) u->started=1;
    }
    if (!enabled && e->status==LEARNING)
        e->status=u->profile.power[TOTAL]?READY:EMPTY;
    if (enabled && pressed && !e->pressed && e->status!=LEARNING) {
        learn_begin(&e->learn,&u->plan);
        e->status=LEARNING;
    }
    e->pressed=pressed;
    if (!enabled && !u->wet) {
        dry(u,0,count);
        meters(u);
        return;
    }
    const float listen=control(u,LISTEN,0,0,1)>.5f?1.f:0.f;
    if (!u->profile.power[TOTAL] && e->status!=LEARNING && !listen && !e->listen) {
        /* The uncalibrated normal output is already exactly dry. */
        u->wet=enabled?u->fade_samples:0;
        dry(u,0,count);
        meters(u);
        return;
    }
    const float sensitivity=control(u,SENSITIVITY,0,-6,12);
    const float reduction=control(u,REDUCTION,18,0,36);
    const float release=control(u,RELEASE,120,10,500);
    const float hum=control(u,HUM,0,0,18);
    const float amount=hum>0?1.f-powf(10.f,-.05f*hum):0;
    thresholds(u,sensitivity);
    if (reduction!=e->reduction) {
        e->minimum=powf(10.f,-.05f*reduction);
        e->reduction=reduction;
    }
    if (release!=e->release) {
        e->decay=1.f-expf(-1000.f/(release*u->plan.rate));
        e->release=release;
    }
    for (uint32_t i=0;i<count;++i) {
        const float x=sanitize(u->port[IN][i]);
        float band[ENERGIES], v=x;
        for (int j=0;j<BANDS-1;++j) {
            float hi=highpass(&e->detect[j],v);
            band[j]=v-hi;
            v=hi;
        }
        band[BANDS-1]=v;
        band[TOTAL]=x;
        for (int b=0;b<ENERGIES;++b) e->sum[b]+=band[b]*band[b];
        if (++e->n==STEP) update(u);

        float out=x;
        if (u->profile.power[TOTAL]) {
            advance_gains(u,x);

            /* Optional mains suppression limited to learned lines. */
            for (int k=0;k<TONES;++k) {
                float mix=(u->profile.hum&(1u<<k))?amount:0;
                if (mix || e->notch[k].mix)
                    out=notch(&e->notch[k],out,mix,u->smooth);
            }
            /* The second HP keeps bass fundamentals out of the removed signal.
             * With all gains at unity the dry signal
             * is exact, with equal gains this is a scalar multiply. */
            const float src=out;
            out*=e->gain[0];
            for (int j=0;j<GROUPS-1;++j)
                out+=(e->gain[j+1]-e->gain[j])*highpass(&e->protect[j],highpass(&e->shelf[j],src));
        }
        e->listen+=u->smooth*(listen-e->listen);
        if (fabsf(listen-e->listen)<1e-5f) e->listen=listen;
        if (e->listen>0) out=(1.f-e->listen)*out+e->listen*(x-out);
        if (!enabled) {
            if (--u->wet==0) {
                sleep_filters(e);
                dry(u,i,count);
                meters(u);
                return;
            }
        } else if (u->wet<u->fade_samples) ++u->wet;
        if (u->wet<u->fade_samples) out=x+(out-x)*((float)u->wet/u->fade_samples);
        u->port[OUT][i]=out;

        if (e->status==LEARNING) {
            Profile profile;
            e->status=learn_tick(&e->learn,&u->plan,band,x,&profile);
            if (e->status==READY) {
                publish(u,&profile);
                thresholds(u,sensitivity);
                for (int j=0;j<GROUPS;++j) e->target[j]=1.f;
            }
        }
    }
    /* Keep IIR states out of the denormal range on a silent input. */
    for (int j=0;j<BANDS-1;++j)
        if (fabsf(e->detect[j].z)<1e-30f) e->detect[j].z=0;
    for (int j=0;j<GROUPS-1;++j)
        if (fabsf(e->shelf[j].z)<1e-30f) e->shelf[j].z=0;
    for (int j=0;j<GROUPS-1;++j)
        if (fabsf(e->protect[j].z)<1e-30f) e->protect[j].z=0;
    for (int k=0;k<TONES;++k) {
        Notch *s=&e->notch[k];
        if (fabsf(s->s1)+fabsf(s->s2)<1e-28f) s->s1=s->s2=0;
    }
    meters(u);
}

LV2_SYMBOL_EXPORT const LV2_Descriptor *lv2_descriptor(uint32_t index) {
    static const LV2_Descriptor descriptor={
        USVA_URI,create,connect_port,activate,run,NULL,free,extension
    };
    return index?NULL:&descriptor;
}
