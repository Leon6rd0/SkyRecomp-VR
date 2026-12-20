// cc -std=c11 -Iruntime/vr tools/test_vr_visibility.c -lm -o /tmp/test_visibility
#include "vr_visibility.h"
#include <assert.h>
#include <stdio.h>

static void mesh(float (*v)[9], float x, float y, float z) {
    for (int i=0; i<3; ++i) {
        v[i][0] = x + i;
        v[i][1] = y + (i==1);
        v[i][2] = z;
    }
}

static uint32_t seed = 73;
static float rnd(void) {
    seed = 1664525u * seed + 1013904223u;
    return (float)(seed >> 8) / 8388608.f - 1;
}

// Double precision, applying the view and projection separately.
static unsigned reference(const float *p, const float *v) {
    double a[4] = {0,0,0,1}, r[4] = {0};
    for (int i=0; i<3; ++i) {
        a[i] = p[19+i*4];
        for (int k=0; k<3; ++k) a[i] += (double)p[16+4*i+k]*v[k];
    }
    for (int i=0; i<4; ++i)
        for (int k=0; k<4; ++k) r[i] += p[i*4+k]*a[k];
    return (r[0]>r[3]) | ((-r[0]>r[3])<<1) | ((r[1]>r[3])<<2) | ((-r[1]>r[3])<<3) | ((r[3]<0)<<4);
}

int main(void) {
    float p[28]={0}, v[6][9]={{0}};
    p[0]=p[5]=p[11]=p[16]=p[21]=p[26]=1;
    p[14]=-1;
#define OUT(n) vr_mesh_outside(p,v,sizeof v,n)
    mesh(v, -20,0,-10);
    assert(OUT(3));
    mesh(v+3,20,0,-10);
    assert(!OUT(6)); // outside on opposite sides
    mesh(v,0,0,30);
    assert(OUT(3));
    mesh(v,0,25,-10);
    assert(OUT(3));
    v[0][1] = NAN;
    assert(!OUT(3));
    mesh(v,0,-25,-10);
    assert(OUT(3) && !OUT(9) && !OUT(0) && !OUT(2));
    mesh(v,14,0,-10);
    p[19] = 3;
    assert(OUT(3));
    p[19] = -6;
    assert(!OUT(3)); // visible to just one eye
    p[19] = 0;
    v[2][0] = 9;
    assert(!OUT(3)); // partial triangle
    v[2][0] = 10.01f;
    assert(!OUT(3)); // conservative guard band
    // Exercise every prefix and every position, sampled or not, on
    // both sides of the large-mesh threshold and in a longer stream.
    const unsigned counts[] = {12, 15, 18, 21, 255, 258, 261, 264, 267, 1023};
    float batch[1023][9] = {{0}};
    for (unsigned j=0; j<sizeof batch / sizeof batch[0]; ++j) {
        batch[j][0]=14;
        batch[j][2]=-10;
        batch[j][3]=NAN; // non-position data is irrelevant
    }
    for (unsigned i=0; i<sizeof counts / sizeof counts[0]; ++i) {
        unsigned n = counts[i];
        uint64_t size = n * sizeof batch[0];
        assert(vr_mesh_outside(p, batch, size, n));
        assert(!vr_mesh_outside(p, batch, size-1, n));
        p[19] = -6;
        assert(!vr_mesh_outside(p, batch, size, n));
        p[19] = 0;
        for (unsigned j=0; j<n; j++) {
            batch[j][0] = 10.01f;
            assert(!vr_mesh_outside(p, batch, size, n));
            p[19] = 3;
            assert(vr_mesh_outside(p, batch, size, n));
            p[19] = -1; // only vertex j is visible to this eye
            assert(!vr_mesh_outside(p, batch, size, n));
            p[19] = 0;
            batch[j][0] = 12.1f; // exactly on the guard band
            assert(!vr_mesh_outside(p, batch, size, n));
            batch[j][0] = -14;
            assert(!vr_mesh_outside(p, batch, size, n));
            batch[j][0] = NAN;
            assert(!vr_mesh_outside(p, batch, size, n));
            batch[j][0] = INFINITY;
            assert(!vr_mesh_outside(p, batch, size, n));
            batch[j][0] = 14;
        }
    }
    unsigned rejected = 0;
    for (int i=0; i<50000; ++i) {
        for (int k=0; k<28; ++k) p[k]=rnd()*2;
        for (int k=19; k<=27; k+=4) p[k]=rnd()*20000;
        unsigned common = 31;
        for (int j=0; j<6; ++j) {
            for (int k=0; k<3; ++k) v[j][k]=rnd()*10000;
            common &= reference(p,v[j]);
        }
        if (OUT(6)) { assert(common); ++rejected; }
        unsigned n = 12 + (i % 21) * 3;
        if (i % 64 == 0) n = 255 + (i / 64 % 5) * 3;
        common = 31;
        for (unsigned j=0; j<n; ++j) {
            for (int k=0; k<3; ++k) batch[j][k]=rnd()*10000;
            common &= reference(p,batch[j]);
        }
        bool b = vr_mesh_outside(p,batch,sizeof batch,n);
        assert(b == vr_mesh_outside_impl(false,p,batch,sizeof batch,n));
        if (b) assert(common);
    }
    assert(rejected > 1000);
    puts("PASS independent eyes, clip boundaries and 50000 scalar and batched reference comparisons");
}
