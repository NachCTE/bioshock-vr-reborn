#pragma once
#include <cmath>
#include <cstdint>
namespace bvr::overlay {
// Shared by composition and controller intersection. XR head coordinates:
// +X right, +Y up, -Z forward. Dimensions are meters.
struct QuadGeometry { float depth=0, width=0, height=0; };
// The panel sits just in front of the HUD: in the HUD's own plane the two can flicker.
inline QuadGeometry quad_geometry(float hudDepth,float tanH,float tanV) {
    const float depth=hudDepth*.98f;
    if(!std::isfinite(depth) || !std::isfinite(tanH) || !std::isfinite(tanV) ||
       depth<=0 || tanH<=0 || tanV<=0) return {};
    return {depth,2*depth*tanH,2*depth*tanV};
}
inline bool quad_pixel(const float origin[3],const float direction[3],const QuadGeometry& q,
                       uint32_t w,uint32_t h,float* px,float* py) {
    if(q.depth<=0 || q.width<=0 || q.height<=0 || !w || !h || direction[2]>=-1e-5f) return false;
    const float t=(-q.depth-origin[2])/direction[2];
    if(!std::isfinite(t) || t<=0) return false;
    const float x=origin[0]+direction[0]*t, y=origin[1]+direction[1]*t;
    *px=(x/q.width+.5f)*w; *py=(.5f-y/q.height)*h;
    return std::isfinite(*px) && std::isfinite(*py);
}

// The curved panel (XR_KHR_composition_layer_cylinder): a vertical cylinder section around the
// head, centred on its local -Z, seen from inside. Height = radius * centralAngle / aspectRatio.
struct CylinderGeometry { float radius=0, centralAngle=0, aspectRatio=0; };
// The arc that covers the same horizontal view as a flat panel of this width at this depth.
inline float cylinder_central_angle(float width,float depth) {
    return depth>0 ? 2*std::atan(width*.5f/depth) : 0.0f;
}
// origin/direction in the cylinder's own frame (its centre at 0). The far hit, so a ray from
// inside the cylinder lands on the wall it points at.
inline bool cylinder_pixel(const float origin[3],const float direction[3],const CylinderGeometry& c,
                           uint32_t w,uint32_t h,float* px,float* py) {
    if(c.radius<=0 || c.centralAngle<=0 || c.aspectRatio<=0 || !w || !h) return false;
    const float a=direction[0]*direction[0]+direction[2]*direction[2];
    if(a<1e-8f) return false;
    const float b=2*(origin[0]*direction[0]+origin[2]*direction[2]);
    const float k=origin[0]*origin[0]+origin[2]*origin[2]-c.radius*c.radius;
    const float disc=b*b-4*a*k;
    if(!(disc>=0)) return false;
    const float t=(-b+std::sqrt(disc))/(2*a);
    if(!std::isfinite(t) || t<=0) return false;
    const float x=origin[0]+direction[0]*t, y=origin[1]+direction[1]*t, z=origin[2]+direction[2]*t;
    const float height=c.radius*c.centralAngle/c.aspectRatio;
    *px=(.5f+std::atan2(x,-z)/c.centralAngle)*w; *py=(.5f-y/height)*h;
    return std::isfinite(*px) && std::isfinite(*py);
}
} // namespace bvr::overlay
