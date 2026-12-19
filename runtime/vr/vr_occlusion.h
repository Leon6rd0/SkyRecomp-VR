// Conservative software occlusion for fully opaque triangles in an active
// reversed-Z pass. This is a hint cache for *where to look*, never visibility
// history. All three vertices of every occluder are checked again on this draw.
#pragma once
#include <stdint.h>
#include <stdbool.h>
#include <string.h>
#include <math.h>

typedef struct { float x, y, z; } OcPoint;
typedef struct { float a, b, c; } OcEdge;
typedef struct { OcEdge edge[3]; float near_limit; } OcTriangle;
enum { OC_MAX = 48, OC_HINTS = 8 };
typedef struct { OcTriangle items[OC_MAX]; unsigned count; } OcList;
typedef struct { uint16_t tri[OC_HINTS]; uint16_t n, phase; } OcHints;

// Replicate the verified position transform. Work before the shared Y flip
// and optional Z remap. Reject near-plane crossings and ill-conditioned input.
static inline bool oc_project(const float m[28], const uint8_t *v, OcPoint *p) {
    float a[3], b[3], mag[3], t[4];
    memcpy(a, v, sizeof a);
    for (unsigned k = 0; k < 3; k++) {
        const float *r = m + 16 + k*4;
        b[k] = a[0]*r[0] + a[1]*r[1] + a[2]*r[2] + r[3];
        mag[k] = fabsf(a[0]*r[0]) + fabsf(a[1]*r[1]) + fabsf(a[2]*r[2]) + fabsf(r[3]);
    }
    for (unsigned k = 0; k < 4; k++) {
        const float *r = m + k*4;
        t[k] = b[0]*r[0] + b[1]*r[1] + b[2]*r[2] + r[3];
    }
    if (!(t[3] > 128 && t[3] < 100000)) return false;
    // Avoid relying on cancellation of large model-space translations.
    // Bound the absolute product before trusting the depth and edge margins.
    for (unsigned k = 0; k < 4; k++) {
        const float *r = m + k*4;
        float bound = mag[0]*fabsf(r[0]) + mag[1]*fabsf(r[1]) + mag[2]*fabsf(r[2]) + fabsf(r[3]);
        if (!(bound < t[3]*(k == 2 ? 1.0f : 48.0f))) return false;
    }
    float inv = 1.0f/t[3];
    p->x = t[0]*inv;
    p->y = t[1]*inv;
    p->z = t[2]*inv;
    return fabsf(p->x) < 6 && fabsf(p->y) < 6 && p->z > .0001f && p->z < .08f;
}

static inline bool oc_inside(const OcTriangle *t, OcPoint p) {
    if (!(p.z < t->near_limit)) return false;
    for (int i = 0; i < 3; ++i) {
        OcEdge e = t->edge[i];
        if (!(p.x*e.a + p.y*e.b > e.c)) return false;
    }
    return true;
}

// Positive w makes projection convex. If all points lie strictly inside the
// same triangle and behind its farthest vertex, so does every covered sample.
static inline bool oc_hidden(const OcList *l, const float *m, const uint8_t *v, uint64_t bytes, unsigned n) {
    if (!l->count || !n || n % 3 || n > bytes/36 || !m || !v) return false;
    OcPoint first;
    if (!oc_project(m,v,&first)) return false;
    for (unsigned i = 0; i < l->count; ++i) {
        const OcTriangle *t = l->items+i;
        if (!oc_inside(t, first)) continue;
        OcPoint last;
        if (!oc_project(m,v+(n-1)*36ull,&last) || !oc_inside(t,last)) return false;
        for (unsigned j = 1; j+1 < n; ++j) {
            OcPoint p;
            if (!oc_project(m,v+j*36ull,&p) || !oc_inside(t,p)) return false;
        }
        return true;
    }
    return false;
}

static inline bool oc_triangle(OcTriangle *t, const float *m, const uint8_t *v, bool cull_back) {
    OcPoint p[3];
    for (unsigned i = 0; i < 3; ++i)
        if (!oc_project(m,v+36*i,&p[i])) return false;
    const float area = (p[1].x-p[0].x)*(p[2].y-p[0].y) - (p[2].x-p[0].x)*(p[1].y-p[0].y);
    if (!(fabsf(area) > .055f) || (cull_back && area >= 0)) return false;
    float sign = area > 0 ? 1 : -1;
    t->near_limit = fminf(fminf(p[0].z,p[1].z),p[2].z) - .0001f;
    for (int i = 0; i < 3; ++i) {
        const OcPoint a = p[i], b = p[(i+1)%3];
        const float dx = sign*(b.x-a.x), dy = sign*(b.y-a.y);
        // Erode every edge by several pixels, including clipping error.
        t->edge[i] = (OcEdge){-dy, dx, dx*a.y - dy*a.x + .005f*(fabsf(dx)+fabsf(dy))};
        if (t->edge[i].c >= fabsf(dx)+fabsf(dy)) return false;
    }
    return true;
}

// Amortize discovery. Every frame also tests a small rotating subset, even
// when the geometry previously had no useful triangles.
static inline void oc_add(OcList *l, OcHints *h, const float *m, const uint8_t *v, uint64_t bytes,
                          unsigned n, bool cull_back) {
    if (!m || !v || !n || n % 3 || n > 32766 || n > bytes/36) return;
    unsigned next = 0;
    const unsigned offset = h->phase++ & 63;
    for (unsigned j = 0; j < h->n && l->count < OC_MAX; j++) {
        unsigned tri = h->tri[j];
        if (tri < n/3 && (tri & 63) != offset && oc_triangle(l->items+l->count, m,v+108*tri,cull_back)) {
            l->count++;
            h->tri[next++] = (uint16_t)tri;
        }
    }
    for (unsigned j = offset; j < n/3 && next < OC_HINTS && l->count < OC_MAX; j+=64) {
        if (oc_triangle(l->items+l->count,m,v+108*j,cull_back)) {
            l->count++;
            h->tri[next++] = (uint16_t)j;
        }
    }
    h->n = (uint16_t)next;
}
