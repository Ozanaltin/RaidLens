// SPDX-License-Identifier: GPL-2.0-or-later
// One reusable memory DC per surface. No browser, animation thread or GPU context.
#pragma once
struct Surface {
    HDC dc{}; HBITMAP image{}; HGDIOBJ prior{}; int w=0,h=0;
    Surface()=default;
    Surface(const Surface&)=delete;
    ~Surface(){reset();}
    void reset(){
        if(dc&&prior)SelectObject(dc,prior);
        if(image)DeleteObject(image);
        if(dc)DeleteDC(dc);
        dc=nullptr;image=nullptr;prior=nullptr;w=h=0;
    }
    bool fit(HDC target,int x,int y){
        if(x<1||y<1||1LL*x*y>16000000)return false;
        if(dc&&w==x&&h==y)return true;
        reset();
        dc=CreateCompatibleDC(target);
        if(dc)image=CreateCompatibleBitmap(target,x,y);
        if(image)prior=SelectObject(dc,image);
        if(!prior || prior==HGDI_ERROR){prior=nullptr;reset();return false;}
        w=x;h=y;return true;
    }
};
inline int mix(int a,int b,float t){
    t=std::clamp(t,0.f,1.f);
    auto c=[&](int s){int x=(a>>s)&255,y=(b>>s)&255;return int(x+(y-x)*t+.5f)<<s;};
    return c(16)|c(8)|c(0);
}
inline void rule(HDC d,int x,int y,int w,int h,int col){
    RECT r{x,y,x+w,y+h};SetDCBrushColor(d,ink(col));FillRect(d,&r,(HBRUSH)GetStockObject(DC_BRUSH));
}
inline void logo(HDC dc,int x,int y,int size,int col){
    Graphics g(dc);g.SetSmoothingMode(SmoothingModeAntiAlias);
    g.TranslateTransform(float(x),float(y));g.ScaleTransform(size/24.f,size/24.f);
    auto poly=[&](std::initializer_list<PointF> ps,int c){SolidBrush a(color(c));g.FillPolygon(&a,ps.begin(),int(ps.size()));};
        PointF exterior[]={{12,0.6f},{22.4f,6.3f},{22.4f,17.7f},{12,23.4f},{1.6f,17.7f},{1.6f,6.3f}};
        PointF core[]={{15.9f,9.7f},{15.9f,14.3f},{12,16.6f},{8.1f,14.3f},{8.1f,9.7f},{12,7.4f}};
        float tones[]={.28f,.04f,-.16f,-.37f,-.19f,.50f};
        for(int i=0;i<6;i++){int j=(i+1)%6;
            poly({exterior[i],exterior[j],core[j],core[i]},mix(col,tones[i]>0?0xffffff:0x270660,fabsf(tones[i])));}
}
struct Artwork {
    Surface sky;
    bool initialized=false;
    static float hash(int i,int j){
        unsigned t=(unsigned)i*0x718bcd3du^(unsigned)j*0x945be8a5u;
        t=(t^(t>>16))*0x7feb352d;t=(t^(t>>15))*0x846ca68b;
        return float((t^(t>>16))&65535)/65535;
    }
    static float noise(float x,float y){
        int i=int(floorf(x)),j=int(floorf(y));float u=x-i,v=y-j;
        u=u*u*(3-2*u);v=v*v*(3-2*v);
        return (hash(i,j)*(1-u)+hash(i+1,j)*u)*(1-v)+(hash(i,j+1)*(1-u)+hash(i+1,j+1)*u)*v;
    }
    static float fract(float x,float y){
        return noise(x,y)*.50f+noise(x*2.04f,y*2.04f)*.27f+noise(x*4.3f,y*4.3f)*.15f+noise(x*9.7f,y*9.7f)*.08f;
    }
    void generate(){
        // Small, fixed-resolution procedural texture. Only produced on a layout change.
        const int w=sky.w,h=sky.h;
        std::vector<unsigned> pixels(w*h);
        float mx=255.f,my=82.f;
        for(int i=0;i<w;i++){
            float x=i*.5f;
            for(int j=0;j<h;j++){
                float y=j*.5f,dx=x-mx,dy=y-my,r=sqrtf(dx*dx+dy*dy);
                float k=fract(x*.017f+11,y*.033f+x*.016f);
                int c=mix(0x0f1622,0x085657,(1-r/139)*(.51f+k));
                c=mix(c,0x2ab8a7,std::max(0.f,(k-.48f)*.77f)*(1.f-std::min(1.f,r/160)));
                c=mix(c,0x091421,(63-r)*.09f);
                float grain=hash(i,j)-.5f;
                pixels[j*w+i]=mix(c,grain<0?0:0xffffff,fabsf(grain)*.043f);
            }
        }
        BITMAPINFO bi{};bi.bmiHeader={sizeof(BITMAPINFOHEADER),w,-h,1,32,BI_RGB};
        SetDIBitsToDevice(sky.dc,0,0,w,h,0,0,0,h,pixels.data(),&bi,DIB_RGB_COLORS);
        Graphics g(sky.dc);g.ScaleTransform(2,2);g.SetSmoothingMode(SmoothingModeAntiAlias);
        auto shape=[&](std::initializer_list<PointF> ps,int col){SolidBrush b(color(col));g.FillPolygon(&b,ps.begin(),int(ps.size()));};
        auto star=[&](float x,float y,float r,int col){
            shape({{x-r,y},{x-r*.16f,y-r*.15f},{x,y-r*1.5f},{x+r*.18f,y-r*.14f},
                   {x+r,y},{x+r*.17f,y+r*.15f},{x,y+r*1.5f},{x-r*.16f,y+r*.14f}},col);};
        for(int n=1;n<=175;n++){
            float x=hash(n,40)*340,y=hash(61,n)*164,r=.18f+hash(51,n)*.55f;
            if(hypotf(x-mx,y-my)<56)continue;
            if(x<165&&y>10)continue;
            SolidBrush c(color(mix(0x377984,0xfff8eb,hash(n,62))));
            if(n%19)g.FillEllipse(&c,x,y,r,r);
            else star(x,y,1+hash(n,86)*2,0xa3f9ed);
        }
    }
    void draw(HDC target,int x,int y,int w,int h,int radius){
        if(w<=2||h<=2)return;
        if(!sky.fit(target,664,328))return;
        if(!initialized){generate();initialized=true;}
        int saved=SaveDC(target);
        POINT p{x,y};LPtoDP(target,&p,1);
        auto mask=CreateRoundRectRgn(p.x,p.y,p.x+w+1,p.y+h+1,2*radius,2*radius);
        if(mask){ExtSelectClipRgn(target,mask,RGN_AND);DeleteObject(mask);}
        SetStretchBltMode(target,HALFTONE);SetBrushOrgEx(target,0,0,nullptr);
        int dest=std::min(w,int(h*2.35f));
        if(dest<w)rule(target,x,y,w-dest,h,0x0f1622);
        StretchBlt(target,x+w-dest,y,dest,h,sky.dc,0,0,sky.w,sky.h,SRCCOPY);
        RestoreDC(target,saved);
    }
};
