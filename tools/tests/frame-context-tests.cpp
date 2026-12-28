// The body origin under alternating eyes. The same stationary head and tracked
// wrists must describe one arm pose; only its render camera may change eyes.
#include "game/bioshock1r/frame_context.h"
#include <cmath>
#include <cstdio>
using namespace bvr::b1r;
static int checks=0,failed=0;
static float dist(FVector a,FVector b) {
    float x=a.x-b.x,y=a.y-b.y,z=a.z-b.z;return sqrtf(x*x+y*y+z*z);
}
static void check(bool ok,const char* what,float got,float want) {
    ++checks;if(!ok){++failed;printf("FAIL %s: %.7f expected %.7f\n",what,got,want);}
}
static FVector head(const FrameContext& c) {return {c.camX,c.camY,c.camZ};}
int main() {
    float maxBodyError=0,maxWristDelta=0,minBadShoulderShift=1000;
    int poses=0;
    const FVector origins[]={{0,0,0},{-31000,2100,8260},{64000,-65000,15000}};
    for(const auto& origin:origins)
    for(int pitch=-12000;pitch<=12000;pitch+=6000)
    for(int yaw=0;yaw<65536;yaw+=8192)
    for(int roll=-16384;roll<=16384;roll+=8192) {
        FRotator rot{pitch,yaw,roll};
        float f[3],r[3],u[3];ue_rot_basis(rot,f,r,u);
        FrameContext contexts[2];
        FVector rawEye[2];
        for(int e=0;e<2;++e) {
            int sign=e?1:-1;
            FVector eyed{origin.x+r[0]*3.2f*sign,origin.y+r[1]*3.2f*sign,origin.z+r[2]*3.2f*sign};
            FVector delta{eyed.x-origin.x,eyed.y-origin.y,eyed.z-origin.z};
            // A later common camera translation must remain in the body origin.
            rawEye[e]={eyed.x+4,eyed.y-7,eyed.z+2};
            FrameContext& c=contexts[e];
            set_frame_head_position(c,rawEye[e],delta);
            c.baseX=origin.x;c.baseY=origin.y;c.baseZ=origin.z;
            c.camPitch=pitch;c.camYaw=yaw;c.camRoll=roll;
            c.driveYawOffsetRad=static_cast<float>(yaw)/kRotUnitsPerRadian;
            c.worldScale=100;
        }
        float err=dist(head(contexts[0]),head(contexts[1]));
        if(err>maxBodyError)maxBodyError=err;
        check(err<.001f,"one head/shoulder origin for both eyes",err,0);
        FVector want{origin.x+4,origin.y-7,origin.z+2};
        check(dist(head(contexts[0]),want)<.001f,"body retains non-eye camera translation",dist(head(contexts[0]),want),0);
        const float qp[4]={0,0,0,1},lp[3]={-.2f,-.2f,-.5f},rp[3]={.2f,-.2f,-.5f};
        const float* positions[2]={lp,rp};
        for(const auto* pos:positions) {
            auto a=xr_pose_to_game(contexts[0],pos,qp),b=xr_pose_to_game(contexts[1],pos,qp);
            float wd=dist(a.loc,b.loc);if(wd>maxWristDelta)maxWristDelta=wd;
            check(wd<.001f,"controller wrist stays fixed between eyes",wd,0);
        }
        // Negative control: the old publish used the eyed camera as the head.
        // The same solver's shoulder therefore moved an IPD despite stable wrists.
        float bad=dist(rawEye[0],rawEye[1]);
        if(bad<minBadShoulderShift)minBadShoulderShift=bad;
        check(bad>6.38f,"old eye-centred body is detected",bad,6.4f);
        FrameContext mono;
        set_frame_head_position(mono,origin,FVector{});
        check(dist(head(mono),origin)==0,"mono/SR context has no shift removed",dist(head(mono),origin),0);
        ++poses;
    }
    // mirror_trim_deg: the hands' own geometric grip calibrations are mirror images (the
    // headset log, 2026-10-19: R 68.5 -80.9 87.7, L 68.5 80.9 92.3), so mirroring the right's
    // must give the left's - as a rotation, which the raw angles show is not plain negation.
    {
        float p, y, r;
        mirror_trim_deg(68.5f, -80.9f, 87.7f, &p, &y, &r);
        float a[4], b[4];
        xr_local_trim_quat(p / kRadToDeg, y / kRadToDeg, r / kRadToDeg, a);
        xr_local_trim_quat(68.5f / kRadToDeg, 80.9f / kRadToDeg, 92.3f / kRadToDeg, b);
        const float d = fabsf(a[0] * b[0] + a[1] * b[1] + a[2] * b[2] + a[3] * b[3]);
        check(d > 0.999f, "the right hand's grip calibration mirrors to the left's", d, 1.0f);
        float p2, y2, r2;
        mirror_trim_deg(p, y, r, &p2, &y2, &r2);
        xr_local_trim_quat(p2 / kRadToDeg, y2 / kRadToDeg, r2 / kRadToDeg, a);
        xr_local_trim_quat(68.5f / kRadToDeg, -80.9f / kRadToDeg, 87.7f / kRadToDeg, b);
        const float d2 = fabsf(a[0] * b[0] + a[1] * b[1] + a[2] * b[2] + a[3] * b[3]);
        check(d2 > 0.9999f, "mirroring a trim twice gives it back", d2, 1.0f);
    }
    // The aim ray starts where the hand is drawn: the head anchor (the Height slider) moves both, and turns neither.
    {
        FrameContext c;
        c.anchorX=3;c.anchorY=-5;c.anchorZ=73;
        const float pos[3]={-.2f,-.3f,-.4f},q[4]={0,0,0,1};
        const auto hand=model_pose_from_xr(c,pos,q,10,20,0),ray=ray_pose_from_xr(c,pos,q,10,20);
        const float d=dist(ray.loc,FVector{hand.loc.x+3,hand.loc.y-5,hand.loc.z+73});
        check(d<.001f,"the aim ray's origin carries the head anchor",d,0);
        check(ray.rot.pitch==hand.rot.pitch&&ray.rot.yaw==hand.rot.yaw,"the head anchor does not turn the ray",0,0);
    }
    // The right stick's Y: the head's in play, the menu's while one is up, the head's again in a scene.
    check(head_owns_pitch(true,false,false),"in play the stick does not pitch the view",0,1);
    check(!head_owns_pitch(true,true,false),"the journal scrolls with the right stick",1,0);
    check(head_owns_pitch(true,true,true),"a bathysphere ride's pause movie is no menu",0,1);
    check(!head_owns_pitch(false,false,false),"no head drive, no claim",1,0);
    // A scripted scene's arms: the game's place plus the head's offset, however often the camera runs in a tick.
    {
        FrameContext c;
        c.baseX=100;c.baseY=200;c.baseZ=300;
        c.camX=130;c.camY=190;c.camZ=325; // the head 30, -10, 25 off the scene's camera
        SceneArms arms;
        const FVector game{95,205,280};
        FVector at=arms.place(game,c);
        check(dist(at,FVector{125,195,305})<.001f,"the arms move with the head",dist(at,FVector{125,195,305}),0);
        for(int i=0;i<3;++i) at=arms.place(at,c);
        check(dist(at,FVector{125,195,305})<.001f,"not shifted twice in a tick",dist(at,FVector{125,195,305}),0);
        c.camX=100;c.camY=200;c.camZ=300;
        at=arms.place(at,c);
        check(dist(at,game)<.001f,"the head back at the camera: the game's own place",dist(at,game),0);
        const FVector next{96,204,281};
        c.camX=130;
        at=arms.place(next,c);
        check(dist(at,FVector{126,204,281})<.001f,"the game's next place is taken up",dist(at,FVector{126,204,281}),0);
        const FVector pull{-10,2,0};
        for(int i=0;i<3;++i) at=arms.place(i?at:next,c,pull);
        check(dist(at,FVector{116,206,281})<.001f,"brought back to the body once",dist(at,FVector{116,206,281}),0);
        at=arms.place(at,c);
        check(dist(at,FVector{126,204,281})<.001f,"and let go again",dist(at,FVector{126,204,281}),0);
        check(dist(at,next)>20,"without the shift the arms stay behind (control)",dist(at,next),30);
    }
    // No controller tracked: the hands keep their place before the view, wherever the head turns and leans.
    {
        FrameContext c;
        c.baseX=100;c.baseY=200;c.baseZ=300;
        const float ahead=20,aside=6,above=-9; // the game's offset, along its own view
        auto before=[](const FVector& eye,const FRotator& r,float a,float s,float t) {
            float f[3],rt[3],up[3];ue_rot_basis(r,f,rt,up);
            return FVector{eye.x+f[0]*a+rt[0]*s+up[0]*t,eye.y+f[1]*a+rt[1]*s+up[1]*t,eye.z+f[2]*a+rt[2]*s+up[2]*t};
        };
        HeadHands hands;
        float worst=0,left=0;
        for(int pitch=-12000;pitch<=12000;pitch+=4000)
        for(int yaw=0;yaw<65536;yaw+=8192)
        for(int roll=-4000;roll<=4000;roll+=4000) {
            const FRotator level{0,yaw,0}; // the game's view: the head's yaw only
            const GamePose game{before(FVector{100,200,300},level,ahead,aside,above),level};
            c.camPitch=pitch;c.camYaw=yaw+500;c.camRoll=roll;
            c.camX=112;c.camY=195;c.camZ=280;
            const FRotator head{c.camPitch,c.camYaw,c.camRoll};
            const FVector want=before(FVector{112,195,280},head,ahead,aside,above);
            GamePose at=hands.place(game,c);
            for(int i=0;i<2;++i) at=hands.place(at,c); // the camera runs again in the tick
            const float e=dist(at.loc,want)+static_cast<float>(abs(at.rot.pitch-pitch)+abs(at.rot.yaw-head.yaw)+abs(at.rot.roll-roll));
            if(e>worst) worst=e;
            if(dist(game.loc,want)>left) left=dist(game.loc,want);
        }
        check(worst<.01f,"the hands stay before the head's view",worst,0);
        check(left>20,"where the game leaves them they do not (control)",left,20);
    }
    // The camera stands the head anchor away from the pose map's place: what is drawn at the camera is at the head.
    FrameContext a;
    a.baseX=-24310;a.baseY=2995;a.baseZ=7740;a.worldScale=100;
    a.anchorX=3;a.anchorY=-5;a.anchorZ=28;
    a.recenterPx=.2f;a.recenterPy=1.6f;a.recenterPz=-.3f;
    float at[3];
    game_point_to_xr(a,seen_point(a,FVector{a.baseX+3,a.baseY-5,a.baseZ+28}),at);
    const float off=sqrtf((at[0]-.2f)*(at[0]-.2f)+(at[1]-1.6f)*(at[1]-1.6f)+(at[2]+.3f)*(at[2]+.3f));
    check(off<.001f,"a point at the anchored camera is at the head",off,0);
    // Only the free hand's controller is off: the hand keeps its place before the head, whichever way that looks.
    struct Xr { float px,py,pz,qx,qy,qz,qw; };
    const Xr level{1,2,3,0,0,0,1}, left90{1,2,3,0,.70710678f,0,.70710678f}, down90{1,2,3,-.70710678f,0,0,.70710678f};
    Xr r=resting_hand(level,0);
    check(fabsf(r.px-.78f)+fabsf(r.py-1.78f)+fabsf(r.pz-2.58f)<.001f,"left hand: left, below, ahead",r.px,r.py);
    r=resting_hand(level,1);check(fabsf(r.px-1.22f)<.001f,"right hand: on the right",r.px,1.22f);
    r=resting_hand(left90,0);
    check(fabsf(r.px-.58f)+fabsf(r.py-1.78f)+fabsf(r.pz-3.22f)<.001f,"head turned left: the hand with it",r.px,r.pz);
    r=resting_hand(down90,0);
    check(fabsf(r.py-1.58f)+fabsf(r.pz-3.22f)<.001f,"head looking down: the hand below it",r.py,r.pz);
    {
        HeadHands hands; FrameContext c; GamePose game{};
        game.loc=FVector{10,0,0};
        const float z=hands.place(game,c).loc.z;
        c.camZ=50;
        check(hands.place(game,c,true).loc.z==z,"under the headset's menu the hands stand still",hands.wrote.loc.z,z);
        check(fabsf(hands.place(game,c).loc.z-50)<.001f,"and follow the head after it",hands.wrote.loc.z,50);
    }
    // The headset's menu opens (the controllers are lost, the world is held): the hand stays. Without the menu it does not.
    HeldPose<float> held;
    float p=5;
    check(held.step(true,false,1000,p)&&p==5,"tracked: the live pose",p,5);
    p=0;check(!held.step(false,false,1010,p),"lost in play: no pose",p,0);
    p=0;check(held.step(false,true,1020,p)&&p==5,"lost, then the menu is known: the last pose",p,5);
    p=0;check(held.step(false,true,90000,p)&&p==5,"as long as the menu is up",p,5);
    p=7;check(held.step(true,false,90010,p)&&p==7,"back: the live pose",p,7);
    p=0;held.step(false,false,91000,p);
    check(!held.step(false,true,91010,p),"away before the menu: not held",p,0);
    printf("frame-context: %d checks over %d poses, %d failed (body %.6f uu, wrists %.6f, old shoulders >= %.3f)\n",
        checks,poses,failed,maxBodyError,maxWristDelta,minBadShoulderShift);
    return failed?1:0;
}
