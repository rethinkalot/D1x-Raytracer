#pragma once
#include <cmath>

// Column-vector rigid transforms in OpenVR's right-handed, metre-based space.
// Kept independent of the engine so tracking/eye math can be tested without a headset.
namespace VRMath {
struct Pose { float m[3][4]; };
// LH eye-space point to the same asymmetric NDC used by primary world rays.
inline bool ProjectEye(float x,float y,float z,float left,float right,float top,float bottom,float& nx,float& ny) {
    if(z<=0.001f || !std::isfinite(z)) return false;
    nx=(2*x/z-right-left)/(right-left);
    ny=(2*y/z+bottom+top)/(bottom-top);
    return std::isfinite(nx) && std::isfinite(ny);
}
inline Pose Identity() { return {{{1,0,0,0},{0,1,0,0},{0,0,1,0}}}; }
inline Pose Multiply(const Pose& a, const Pose& b) {
    Pose r = {};
    for (int i=0;i<3;++i) {
        for (int j=0;j<3;++j)
            for (int k=0;k<3;++k) r.m[i][j] += a.m[i][k]*b.m[k][j];
        r.m[i][3]=a.m[i][3];
        for (int k=0;k<3;++k) r.m[i][3] += a.m[i][k]*b.m[k][3];
    }
    return r;
}
inline Pose Inverse(const Pose& p) {
    Pose r={};
    for(int i=0;i<3;++i) {
        for(int j=0;j<3;++j) r.m[i][j]=p.m[j][i];
        for(int j=0;j<3;++j) r.m[i][3]-=r.m[i][j]*p.m[j][3];
    }
    return r;
}
inline bool Finite(const Pose& p) {
    for (const auto& row:p.m) for(float x:row) if(!std::isfinite(x)) return false;
    return true;
}
inline Pose ToLeftHanded(const Pose& p) {
    Pose r=p;
    const float sign[3]={1,1,-1};
    for(int i=0;i<3;++i) {
        for(int j=0;j<3;++j) r.m[i][j]=sign[i]*p.m[i][j]*sign[j];
        r.m[i][3]=sign[i]*p.m[i][3];
    }
    return r;
}
// Seated recenter: keep the headset's position and heading (yaw about +Y)
// but discard pitch and roll, so the world horizon stays level no matter how
// the head was tilted when the origin was captured. OpenVR space: +Y up, -Z forward.
inline Pose YawOnly(const Pose& p) {
    // Heading from the -Z (forward) axis projected onto the floor plane.
    float zx=p.m[0][2], zz=p.m[2][2];
    float len=std::sqrt(zx*zx+zz*zz);
    if(len<1e-4f) {
        // Looking straight up/down: derive heading from the right (+X) axis.
        const float rx=p.m[0][0], rz=p.m[2][0];
        const float rlen=std::sqrt(rx*rx+rz*rz);
        if(rlen<1e-4f || !std::isfinite(rlen)) { Pose r=Identity(); for(int i=0;i<3;++i) r.m[i][3]=p.m[i][3]; return r; }
        zx=-rz/rlen; zz=rx/rlen;   // Z = X x Y
    } else { zx/=len; zz/=len; }
    // Columns: X=(zz,0,-zx), Y=(0,1,0), Z=(zx,0,zz) -- a pure rotation about +Y.
    return {{{ zz,0,zx,p.m[0][3]},
             {  0,1, 0,p.m[1][3]},
             {-zx,0,zz,p.m[2][3]}}};
}
// A bad/lost tracking sample must not create a non-finite or extreme camera.
inline Pose RelativeEye(const Pose& origin, const Pose& head, const Pose& eye) {
    return ToLeftHanded(Multiply(Multiply(Inverse(origin),head),eye));
}
}
