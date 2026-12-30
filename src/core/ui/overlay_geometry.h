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
// An adapter's own panel size: a horizontal span in degrees and the canvas's aspect (width / height).
inline QuadGeometry panel_geometry(float hudDepth,float spanDeg,float aspect) {
    if(!(spanDeg>0 && spanDeg<180) || !(aspect>0)) return {};
    const float tanH=std::tan(spanDeg*.5f*3.14159265f/180);
    return quad_geometry(hudDepth,tanH,tanH/aspect);
}
// Where an opening panel stands: turned by the head's yaw plus the dragged offset. A curved panel's
// centre is the head; a flat one is `depth` ahead of it.
struct PanelPlacement { float x,y,z,yaw; };
inline PanelPlacement panel_placement(const float head[3],float headYaw,float offsetYaw,float offsetUp,
                                      float depth,bool curved) {
    const float yaw=headYaw+offsetYaw, ahead=curved?0.0f:depth;
    return {head[0]-std::sin(yaw)*ahead,head[1]+offsetUp,head[2]-std::cos(yaw)*ahead,yaw};
}
// What a later opening keeps of the dragged offset. The yaw is relative to where the head looks at that
// moment, so without a limit a panel can open out of view while it holds the sticks and face buttons.
// 40 degrees of turn and 30 of height keep part of a 55 degree panel in front of the player.
inline void reopen_offset(float depth,float& offsetYaw,float& offsetUp) {
    const float maxYaw=.698132f, maxUp=depth*.57735f;
    offsetYaw=std::remainder(offsetYaw,6.2831853f);
    offsetYaw=offsetYaw>maxYaw?maxYaw:offsetYaw<-maxYaw?-maxYaw:offsetYaw;
    offsetUp=offsetUp>maxUp?maxUp:offsetUp<-maxUp?-maxUp:offsetUp;
}
// The canvas fitted whole and centred in a target of another shape.
struct Fit { float scale,x,y; };
inline Fit letterbox(float canvasW,float canvasH,float targetW,float targetH) {
    if(!(canvasW>0 && canvasH>0 && targetW>0 && targetH>0)) return {0,0,0};
    const float sx=targetW/canvasW, sy=targetH/canvasH, scale=sx<sy?sx:sy;
    return {scale,(targetW-canvasW*scale)*.5f,(targetH-canvasH*scale)*.5f};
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
// How far along a ray, in the panel's own frame, the F10 panel is: the beam's length. radius > 0 is the curved
// panel around the origin, else a flat one in the z = 0 plane. 0 = the ray misses it.
inline float panel_hit_distance(const float origin[3],const float direction[3],float radius,float width,float height) {
    float t=0;
    if(radius>0) {
        const float a=direction[0]*direction[0]+direction[2]*direction[2];
        const float b=2*(origin[0]*direction[0]+origin[2]*direction[2]);
        const float disc=b*b-4*a*(origin[0]*origin[0]+origin[2]*origin[2]-radius*radius);
        if(a<1e-8f || !(disc>=0)) return 0;
        t=(-b+std::sqrt(disc))/(2*a);
    } else if(direction[2]<-1e-5f) t=-origin[2]/direction[2];
    if(!std::isfinite(t) || t<=0) return 0;
    const float x=origin[0]+direction[0]*t, y=origin[1]+direction[1]*t, z=origin[2]+direction[2]*t;
    const float across=radius>0 ? std::atan2(x,-z)*radius : x; // width is the arc on a curved panel
    return std::fabs(across)<=width*.5f && std::fabs(y)<=height*.5f ? t : 0;
}
} // namespace bvr::overlay
