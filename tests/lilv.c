/* A real Turtle round trip. Create the second instance from a serialized state. */
#include <lilv/lilv.h>
#include <assert.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>
static char *uris[256];
static unsigned count=1;
static LV2_URID map_uri(void *ctx,const char *s) {
    (void)ctx;
    for (unsigned i=1;i<count;i++) if (!strcmp(uris[i],s)) return i;
    assert(count<256);
    uris[count]=strdup(s);
    return count++;
}
static const char *unmap_uri(void *ctx,LV2_URID i) {
    (void)ctx;
    return i<count?uris[i]:NULL;
}
int main(void) {
    LilvWorld *w=lilv_world_new();
    lilv_world_load_all(w);
    LilvNode *uri=lilv_new_uri(w,"urn:plugarikehitys:usva");
    const LilvPlugin *p=lilv_plugins_get_by_uri(lilv_world_get_all_plugins(w),uri);
    assert(p && lilv_plugin_verify(p) && lilv_plugin_get_num_ports(p)==14);
    LV2_URID_Map map={NULL,map_uri};
    LV2_URID_Unmap unmap={NULL,unmap_uri};
    LV2_Feature feature={LV2_URID__map,&map};
    const LV2_Feature *features[]={&feature,NULL};
    float buf[128]={0},port[14]={[3]=18,[5]=120,[13]=1};
    char *text=NULL;
    for (int pass=0;pass<2;pass++) {
        LilvInstance *inst=lilv_plugin_instantiate(p,48000,features);
        assert(inst);
        for (int i=0;i<14;i++) lilv_instance_connect_port(inst,i,i<2?buf:&port[i]);
        if (pass) {
            LilvState *read=lilv_state_new_from_string(w,&map,text);
            assert(read && lilv_state_get_num_properties(read)==10);
            lilv_state_restore(read,inst,NULL,NULL,0,features);
            lilv_state_free(read);
        }
        lilv_instance_activate(inst);
        if (!pass) {
            for (int b=0;b<750;b++) {
                port[2]=b==0;
                for (int j=0;j<128;j++) buf[j]=.001*sin(M_PI*(128*b+j)/480.);
                lilv_instance_run(inst,128);
            }
            LilvState *saved=lilv_state_new_from_instance(p,inst,&map,NULL,NULL,NULL,NULL,NULL,NULL,0,features);
            assert(saved);
            text=lilv_state_to_string(w,&map,&unmap,saved,"urn:usva:test",NULL);
            assert(text);
            lilv_state_free(saved);
        } else {
            /* A saved Dwarf pedalboard may restore a pressed LEARN switch. */
            port[2]=1;
            for (int j=8;j<13;j++) port[j]=-1;
            lilv_instance_run(inst,0);
            lilv_instance_run(inst,128);
            assert(port[8]==2);
            port[2]=0;
            lilv_instance_run(inst,128);
            port[2]=1;
            lilv_instance_run(inst,128);
            assert(port[8]==1 && port[9]>0);
            port[13]=0;
            for (int j=0;j<4;j++) lilv_instance_run(inst,128);
            assert(port[8]==2 && port[9]==0);
            port[13]=1;
            lilv_instance_run(inst,128);
        }
        assert(port[8]==2 && fabs(port[10]+63.0103)<.01 && port[11]==50 && port[12]==0);
        lilv_instance_deactivate(inst);
        lilv_instance_free(inst);
    }
    lilv_free(text);
    lilv_node_free(uri);
    lilv_world_free(w);
    for (unsigned i=1;i<count;i++) free(uris[i]);
    puts("Lilv discovery, Turtle serialization and restore in a new instance OK");
}
