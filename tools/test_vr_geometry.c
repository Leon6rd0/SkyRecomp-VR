// cc -std=c11 -O2 tools/test_vr_geometry.c -lm -o /tmp/test_vr_geometry
#include <assert.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "../runtime/nvn/vulkan/mesh_index.h"
#include "../runtime/vr/vr_occlusion.h"

static uint32_t state = 713;
static uint32_t rnd(void) {
    state = state * 1664525u + 1013904223u;
    return state;
}

// Exercise the unaligned vector path, its first block, and every tail length.
static void test_mesh_bytes(void) {
    uint8_t a[4100], b[4100];
    for (unsigned i = 0; i < 4096; ++i) a[1+i] = b[3+i] = (uint8_t)rnd();
    for (unsigned n = 0; n <= 4096; ++n) {
        assert(mesh_same_bytes(a+1, b+3, n));
        if (n) {
            b[3+n-1] ^= 1;
            assert(!mesh_same_bytes(a+1, b+3, n));
            b[3+n-1] ^= 1;
        }
    }
    for (unsigned i = 0; i < 4096; ++i) {
        b[3+i] ^= 128;
        assert(!mesh_same_bytes(a+1, b+3, 4096));
        b[3+i] ^= 128;
    }
}

static void test_mesh(void) {
    #define HEADER "#version 460\n#extension GL_KHR_shader_subgroup_basic : require\n" \
                   "#extension GL_KHR_shader_subgroup_shuffle_relative : require\n"
    assert(mesh_index_shader_safe(HEADER "void main() {}"));
    assert(!mesh_index_shader_safe(NULL));
    assert(!mesh_index_shader_safe(HEADER));
    assert(!mesh_index_shader_safe(HEADER "void main() { int i = gl_VertexIndex; }"));
    assert(!mesh_index_shader_safe(HEADER "void main() { int i = gl_BaseVertex; }"));
    assert(!mesh_index_shader_safe(HEADER "void main() { uint i = gl_SubgroupSize; }"));
    assert(!mesh_index_shader_safe(HEADER "void main() { subgroupBarrier(); }"));
    assert(!mesh_index_shader_safe(HEADER "int f(){return subgroupShuffle(1,0);} void main() {}"));
    #undef HEADER
    static uint16_t table[MESH_INDEX_BUCKETS], index[MESH_INDEX_MAX];
    static uint8_t data[40*MESH_INDEX_MAX];
    assert(!mesh_index_build(data, 32, 3, index, table));
    assert(!mesh_index_build(data, 36, 4, index, table));
    assert(!mesh_index_build(data, 40, MESH_INDEX_MAX+3, index, table));
    for (unsigned stride=36; stride<=40; stride+=4) {
        // Coincident positions, a different final attribute, and an exact duplicate.
        memset(data, 0, sizeof data);
        data[2*stride-1]=1;
        assert(mesh_index_build(data, stride, 3, index, table)==1);
        assert(index[0]==0 && index[1]==1 && index[2]==0);
        for (unsigned i=0; i<MESH_INDEX_MAX; ++i) {
            uint8_t *p=data+i*stride;
            if (i && (rnd() & 1)) memcpy(p, data + (rnd()%i)*stride, stride);
            else for (unsigned k=0; k<stride; ++k) p[k]=(uint8_t)(rnd()>>24);
        }
        assert(mesh_index_build(data, stride, MESH_INDEX_MAX, index, table)>0);
        for (unsigned i=0; i<MESH_INDEX_MAX; ++i) {
            assert(index[i]<=i);
            assert(!memcmp(data+index[i]*stride, data+i*stride, stride));
        }
    }
}

typedef struct { float x, y, z, padding[6]; } Vertex;
static const float eye[28]={
    1,0,0,0, 0,1,0,0, 0,0,0,5, 0,0,1,0,
    1,0,0,0, 0,1,0,0, 0,0,1,0
};

static void test_cover(void) {
    Vertex wall[3]={{-200,-200,256,{0}}, {0,200,256,{0}}, {200,-200,256,{0}}};
    Vertex object[3]={{-20,20,512,{0}}, {20,35,512,{0}}, {0,-20,512,{0}}};
    OcList l={0};
    OcHints h={0};
    const uint8_t *v=(const void *)object;
    assert(!oc_hidden(&l,eye,v,sizeof object,3));
    oc_add(&l,&h,eye,(const void *)wall,sizeof wall,3,true);
    assert(l.count==1 && oc_hidden(&l,eye,v,sizeof object,3));
    assert(!oc_hidden(&l,eye,v,sizeof object-1,3));
    assert(!oc_hidden(&l,eye,v,sizeof object,2));
    float other[28];
    memcpy(other,eye,sizeof eye);
    other[19]=300;
    assert(!oc_hidden(&l,other,v,sizeof object,3));
    for (int j=0; j<3; ++j) {
        Vertex keep=object[j];
        object[j].z=256;
        assert(!oc_hidden(&l,eye,v,sizeof object,3));
        object[j].z=180;
        assert(!oc_hidden(&l,eye,v,sizeof object,3));
        object[j].z=-1;
        assert(!oc_hidden(&l,eye,v,sizeof object,3));
        object[j].z=NAN;
        assert(!oc_hidden(&l,eye,v,sizeof object,3));
        object[j]=keep;
        object[j].x=460;
        assert(!oc_hidden(&l,eye,v,sizeof object,3));
        object[j]=keep;
    }
    unsigned hidden=0;
    for (int trial=0; trial<50000; ++trial) {
        for (int i=0; i<3; ++i) {
            object[i].x=(int)(rnd()%481)-240;
            object[i].y=(int)(rnd()%481)-240;
            object[i].z=135+(int)(rnd()%650);
        }
        if (!oc_hidden(&l,eye,v,sizeof object,3)) continue;
        ++hidden;
        // Independent analytic inequalities for the clockwise wall.
        for (int i=0; i<3; ++i) {
            double x=object[i].x, y=object[i].y, w=object[i].z;
            assert(w>256 && y*256>-200*w && (2*fabs(x)+y)*256<200*w);
        }
    }
    assert(hidden>1000);
    l.count=0;
    wall[0].z=0;
    oc_add(&l,&h,eye,(const void *)wall,sizeof wall,3,true);
    assert(!l.count); // old hint is no proof
    wall[0].z=256;
    Vertex tmp=wall[0]; wall[0]=wall[1]; wall[1]=tmp;
    for(int i=0;i<66;++i) oc_add(&l,&h,eye,(const void *)wall,sizeof wall,3,true);
    assert(!l.count);
    h=(OcHints){0};
    oc_add(&l,&h,eye,(const void *)wall,sizeof wall,3,false);
    assert(l.count==1);
}

int main(void) {
    test_mesh_bytes();
    test_mesh();
    test_cover();
    puts("PASS exact vertex reuse and 50000 reversed-Z coverage comparisons");
    return 0;
}
