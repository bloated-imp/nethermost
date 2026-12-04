/* The bloody chainsaw (F4 Nethermost, Bloody chainsaw, with Weapons 2.0): the
   chainsaw takes the blood of what it cuts. Each hit on something that bleeds
   adds to how bloody it is, in that monster's blood; fresh, the blood is wet
   and catches the light, then dries darker and matte, and after a while wears
   off slowly (Bloody chainsaw: lasts). A new level or dying cleans it.

   Where the blood goes is worked out once per chainsaw frame (sawBloodMap):
   each pixel gets the bloodiness at which blood first reaches it, from blotches
   of noise laid over the frame, most on the blade and teeth, then the bar and
   housing, spatters on the hands and gloves, little on the cloth; drips run
   down from the blotches. The pattern sits where the frame sits on the screen,
   so the saw's two idle frames, and its two sawing frames, carry the same
   blood. The relit weapon's texture holds it as a third part (weaponImage);
   world.frag lays the blood over the paint. While it is fresh a drop falls off
   the blade now and then (sawBloodDrops). */
#include "internal.h"

namespace doom3d {

namespace {
float amount=0;            // how bloody, 0 to 1 (about 800 damage dealt)
float peak=0;              // how bloody it was at its last hit, for wearing off
float lastHit=-1e9f;       // level seconds of the last hit
float lastSeen=0;          // level seconds at the last update
int tint=BLOOD_RED;
unsigned seenLevel=~0u;

// Value noise in [0,1], smooth between whole coordinates.
float hash(int x,int y,unsigned seed) {
    unsigned h=(unsigned)x*0x8da6b343u^(unsigned)y*0xd8163841u^seed*0xcb1ab31fu;
    h^=h>>13;h*=0x5bd1e995u;h^=h>>15;
    return (h&0xffffff)/16777215.0f;
}
float noise(float x,float y,unsigned seed) {
    int ix=(int)std::floor(x),iy=(int)std::floor(y);float fx=x-ix,fy=y-iy;
    fx=fx*fx*(3-2*fx);fy=fy*fy*(3-2*fy);
    float a=hash(ix,iy,seed),b=hash(ix+1,iy,seed),c=hash(ix,iy+1,seed),d=hash(ix+1,iy+1,seed);
    return a+(b-a)*fx+(c-a)*fy+(a-b-c+d)*fx*fy;
}
std::map<int,std::vector<byte>> maps;   // per lump: the bloodiness each pixel takes blood at (255 never)
struct Drop {float x,y,speed,across,born,size;};
std::vector<Drop> drops;
int bursts=0;   // hits not yet thrown off the tip as spray
}

bool bloodyChainsaw() {return settings.bloodyChainsaw&&settings.weapons2&&settings.weaponLighting;}

// A hit by the displayed player's chainsaw on something that bleeds this tint (bloodHit).
// distance: how far the monster's sprite stands from the eye; its pixels, a
// world unit each, are drawn that size on the screen (sawBloodDrops).
static float sprayDistance=48;
void sawBloodHit(int bleeds,float distance,int damage) {
    if(!bloodyChainsaw()||bleeds==BLOOD_NONE)return;
    // By the damage it deals: about ten monsters of mixed kinds soak it.
    amount=std::min(1.0f,amount+damage/800.0f);peak=amount;
    lastHit=gameSeconds();
    tint=bleeds;
    bursts=std::min(bursts+1,3);
    sprayDistance=std::max(distance,8.0f);
}

namespace {
// The blade and its chain, which run round: no blood stays on them. It stands
// up out of the rest of the frame: in the idle frames (C, D) all of it, in the
// sawing ones (A, B) only its end, pointing ahead past the top handle (the
// steel bar across the middle is the front handle). The columns that reach the
// frame's top rows, down to where the frame turns wide.
std::vector<byte> bladeOf(const Image &art,const byte *palette,bool sawing) {
    int w=art.width,h=art.height;
    std::vector<byte> blade((size_t)w*h,0);
    auto opaque=[&](int x,int y){return x>=0&&y>=0&&x<w&&y<h&&art.pixels[2*((size_t)y*w+x)+1];};
    int wide=h;
    for(int y=0;y<h&&wide==h;++y) {int run=0;for(int x=0;x<w;++x)run+=opaque(x,y);if(run>w/3)wide=y;}
    int topRows=sawing?std::max(2,wide/2):h/4;
    for(int x=0;x<w;++x) {
        bool reaches=false;for(int y=0;y<topRows&&!reaches;++y)reaches=opaque(x,y);
        if(reaches)for(int y=0;y<wide;++y)if(opaque(x,y))blade[(size_t)y*w+x]=1;
    }
    (void)palette;
    return blade;
}
// How far a frame's artwork sits from its pair's first (the saw shakes): the
// shift that lines the most of their pixels up, in its pixels.
std::pair<int,int> shiftTo(const Image &art,const Image &base,int range=4) {
    // Start from where the two frames sit on the screen (their offsets).
    int gx=base.left-art.left,gy=base.top-art.top;
    int best=-1;std::pair<int,int> shift={gx,gy};
    for(int dy=gy-range;dy<=gy+range;++dy)for(int dx=gx-range;dx<=gx+range;++dx) {
        int match=0;
        for(int y=0;y<art.height;++y)for(int x=0;x<art.width;++x) {
            int bx=x+dx,by=y+dy;
            if(bx<0||by<0||bx>=base.width||by>=base.height)continue;
            size_t i=2*((size_t)y*art.width+x),j=2*((size_t)by*base.width+bx);
            if(art.pixels[i+1]&&base.pixels[j+1]&&art.pixels[i]==base.pixels[j])++match;
        }
        if(match>best){best=match;shift={dx,dy};}
    }
    return shift;
}
}

// Where blood goes on a chainsaw frame: per pixel the bloodiness it takes blood
// at (1 first, 254 last, 255 never). Worked out on the first idle frame (C) and
// carried to the others along the shift that lines up their artwork, so the
// blood shakes with the saw and the hands and handle carry the same splatter
// idle and sawing; the sawing frames' blade (bladeOf) stays clean.
const std::vector<byte> &sawBloodMap(int lump) {
    auto found=maps.find(lump);if(found!=maps.end())return found->second;
    const Image &art=lumpImage(lump,false);
    const byte *palette=(const byte*)W_CacheLumpName((char*)"PLAYPAL",PU_CACHE);
    int w=art.width,h=art.height;
    char letter=lumpinfo[lump].name[4];
    bool sawing=letter=='A'||letter=='B';
    int base=W_CheckNumForName((char*)"SAWGC0");
    if(base>=0&&base!=lump) {
        const auto &first=sawBloodMap(base);
        const Image &baseArt=lumpImage(base,false);
        auto shift=shiftTo(art,baseArt,sawing?24:4);
        auto ownBlade=bladeOf(art,palette,sawing);
        std::vector<byte> carried((size_t)w*h,255);
        for(int y=0;y<h;++y)for(int x=0;x<w;++x) {
            int bx=x+shift.first,by=y+shift.second;
            if(!art.pixels[2*((size_t)y*w+x)+1]||ownBlade[(size_t)y*w+x]||bx<0||by<0||bx>=baseArt.width||by>=baseArt.height)continue;
            carried[(size_t)y*w+x]=first[(size_t)by*baseArt.width+bx];
        }
        return maps.emplace(lump,std::move(carried)).first->second;
    }
    unsigned seed=sawing?0x51u:0xc3u;
    auto opaque=[&](int x,int y){return x>=0&&y>=0&&x<w&&y<h&&art.pixels[2*((size_t)y*w+x)+1];};
    auto blade=bladeOf(art,palette,sawing);
    // How readily blood stays on each pixel: metal most, skin and gloves less,
    // cloth little; the blade none, and the parts near it most.
    std::vector<float> holds((size_t)w*h,0);
    std::vector<std::pair<int,int>> bladePixels;
    for(int y=0;y<h;y+=2)for(int x=0;x<w;x+=2)if(blade[(size_t)y*w+x])bladePixels.push_back({x,y});
    for(int y=0;y<h;++y)for(int x=0;x<w;++x) {
        size_t i=(size_t)y*w+x;
        if(!opaque(x,y)||blade[i])continue;
        const byte *c=palette+art.pixels[2*i]*3;
        float top=std::max({c[0],c[1],c[2]})/255.0f,low=std::min({c[0],c[1],c[2]})/255.0f;
        float saturation=top>0?(top-low)/top:0;
        bool skin=c[0]>c[1]&&c[1]>c[2]&&saturation>0.25f&&top>0.25f;
        float hold=saturation<0.2f?1.0f:skin?0.75f:0.45f;
        if(!bladePixels.empty()) {
            int nearest=w*w+h*h;
            for(auto &b:bladePixels)nearest=std::min(nearest,(b.first-x)*(b.first-x)+(b.second-y)*(b.second-y));
            hold*=0.2f+0.95f*std::exp(-std::sqrt((float)nearest)/11.0f);
        }
        holds[i]=hold;
    }
    // Splatter: drops thrown off the blade, each landing as a speck or a small
    // drop with a short tail pointing away from the blade; most tiny, a few
    // larger. Each lands at its own bloodiness (sooner nearer the blade), so the
    // splatter builds up drop by drop; a drop's middle lies a little thicker.
    std::vector<float> strength((size_t)w*h,0);
    std::mt19937 dice(seed*977u+(unsigned)w*31u+(unsigned)h);
    std::uniform_real_distribution<float> unit(0,1);
    float total=0;for(float v:holds)total+=v;
    int count=(int)(total*1.6f);
    for(int n=0,tries=0;n<count&&tries<count*60;++tries) {
        int x=(int)(unit(dice)*w),y=(int)(unit(dice)*h);
        float hold=holds[(size_t)std::min(y,h-1)*w+std::min(x,w-1)];
        if(hold<=0||unit(dice)>hold)continue;
        ++n;
        float size=unit(dice);size=size*size*size*size;     // almost all specks
        float radius=0.4f+1.2f*size;
        float dx=0,dy=1,distance=20;
        if(!bladePixels.empty()) {
            int best=w*w+h*h;std::pair<int,int> nearest=bladePixels[0];
            for(auto &b:bladePixels){int d=(b.first-x)*(b.first-x)+(b.second-y)*(b.second-y);if(d<best){best=d;nearest=b;}}
            distance=std::sqrt((float)best);
            if(best>0){dx=(x-nearest.first)/distance;dy=(y-nearest.second)/distance;}
        }
        float tail=size>0.1f?(1.0f+2.5f*unit(dice))*(0.6f+size):0.0f;
        float order=std::min(1.0f,unit(dice)*(0.55f+distance/40.0f));
        int reach=(int)std::ceil(radius+tail)+1;
        for(int j=-reach;j<=reach;++j)for(int k=-reach;k<=reach;++k) {
            int px=x+k,py=y+j;
            if(px<0||py<0||px>=w||py>=h||holds[(size_t)py*w+px]<=0)continue;
            float rx=(float)k,ry=(float)j,along=rx*dx+ry*dy,across=-rx*dy+ry*dx,r=std::sqrt(rx*rx+ry*ry);
            float here=-1;
            if(r<=radius)here=1-order+0.06f*(1-r/std::max(radius,0.5f));
            else if(tail>0&&along>0&&along<=radius+tail&&std::abs(across)<=std::max(0.5f,radius*0.7f*(1-along/(radius+tail))))here=1-order-0.03f;
            if(here>0)strength[(size_t)py*w+px]=std::max(strength[(size_t)py*w+px],std::min(here,1.0f));
        }
    }
    std::vector<byte> thresholds((size_t)w*h,255);
    for(size_t i=0;i<thresholds.size();++i)
        if(strength[i]>0.02f)thresholds[i]=(byte)std::clamp((int)std::lround((1-strength[i])*254),1,254);
    return maps.emplace(lump,std::move(thresholds)).first->second;
}

// The tip of the blade in a sawing frame (where the cut is): the top of its
// end standing up past the handle, in the frame's pixels.
static std::pair<float,float> sawTip(int lump) {
    static std::map<int,std::pair<float,float>> tips;
    auto found=tips.find(lump);if(found!=tips.end())return found->second;
    const Image &art=lumpImage(lump,false);
    const byte *palette=(const byte*)W_CacheLumpName((char*)"PLAYPAL",PU_CACHE);
    auto blade=bladeOf(art,palette,true);
    int top=-1;float sum=0;int n=0;
    for(int y=0;y<art.height&&n==0;++y)for(int x=0;x<art.width;++x)if(blade[(size_t)y*art.width+x]){top=y;sum+=x+0.5f;++n;}
    std::pair<float,float> tip=n?std::make_pair(sum/n,(float)top+1):std::make_pair(art.width*0.75f,2.0f);
    return tips[lump]=tip;
}

// This frame's bloodiness for the shader (world.frag, c.sawBlood: how bloody,
// how wet, 0, whether the held weapon is the chainsaw drawn with its blood
// part; c.sawBloodColor: the fresh blood's color).
void sawBloodUniform(float blood[4],float color[4]) {
    float now=gameSeconds();
    const player_t &me=players[displayplayer];
    if(r_levelserial!=seenLevel||now<lastSeen-1||me.playerstate==PST_DEAD||!bloodyChainsaw()) {
        if(r_levelserial!=seenLevel||now<lastSeen-1||me.playerstate==PST_DEAD)amount=0;
        seenLevel=r_levelserial;lastHit=-1e9f;drops.clear();bursts=0;
    }
    float dt=std::clamp(now-lastSeen,0.0f,0.25f);lastSeen=now;
    float since=now-lastHit;
    // Dried, it wears off over Bloody chainsaw: lasts.
    if(since>20)amount=std::max(0.0f,amount-dt*std::max(peak,0.05f)/(std::max(0.25f,settings.sawBloodMinutes)*60));
    float wet=since<0?0:std::exp(-since/10.0f);
    blood[0]=bloodyChainsaw()?amount:0;blood[1]=wet;blood[2]=0;
    blood[3]=settings.weaponLighting&&heldWeaponIs("SAWG")?1.0f:0.0f;
    auto fresh=bloodColor(0.45f,tint);   // the blood the game spills
    color[0]=fresh[0];color[1]=fresh[1];color[2]=fresh[2];color[3]=0;
}

// While the blood is fresh a drop falls off the blade now and then, from where
// blood is on it, down off the screen.
void sawBloodDrops(std::vector<SpriteDraw> &draws,int lump,float x,float y,float light,float projectionX,float projectionY) {
    static float last=0;
    float now=gameSeconds(),dt=std::clamp(now-last,0.0f,0.1f);last=now;
    float since=now-lastHit,wet=since<0?0:std::exp(-since/10.0f);
    auto map=maps.find(lump);
    if(bloodyChainsaw()&&map!=maps.end()&&amount>0.05f&&wet>0.35f) {
        static std::mt19937 dice{std::random_device{}()};
        std::uniform_real_distribution<float> unit(0,1);
        if(unit(dice)<dt*1.2f*amount*wet) {
            const Image &art=lumpImage(lump,false);
            for(int tries=0;tries<40;++tries) {
                int px=(int)(unit(dice)*art.width),py=(int)(unit(dice)*art.height);
                size_t i=(size_t)py*art.width+px;
                // From blood with nothing under it: the drop leaves at an edge.
                if(map->second[i]<255&&map->second[i]<=amount*254&&(py+1>=art.height||!art.pixels[2*(i+art.width)+1])) {
                    drops.push_back({x+px,y+py,20,0,now,0});break;
                }
            }
        }
    }
    // A hit throws blood off the tip: droplets fly out, up and to the sides,
    // and fall away (with the world's own spray at the monster, blood.cpp).
    bool sawingFrame=!strncmp(lumpinfo[lump].name,"SAWGA",5)||!strncmp(lumpinfo[lump].name,"SAWGB",5);
    if(bursts>0&&sawingFrame) {
        static std::mt19937 spray{std::random_device{}()};
        std::uniform_real_distribution<float> unit(-1,1);
        std::pair<float,float> tip=sawTip(lump);
        // Each a little way along its flight already, so they don't start as one
        // blot. Some fly hard, up and out; most arc away, a few just fall.
        for(;bursts>0;--bursts)for(int n=0;n<33;++n) {
            float force=0.4f+0.6f*(unit(spray)+1);
            Drop drop={x+tip.first+6*unit(spray),y+tip.second+5*unit(spray),(-322-357*(unit(spray)+1))*force,713*unit(spray)*force,now,(float)(n%3)};
            float ahead=0.03f+0.045f*(unit(spray)+1);
            drop.x+=drop.across*ahead;drop.y+=drop.speed*ahead;
            drops.push_back(drop);
        }
    }
    for(auto &drop:drops){drop.speed+=2116*dt;drop.y+=drop.speed*dt;drop.x+=drop.across*dt;drop.across*=1-2.1f*dt;}
    drops.erase(std::remove_if(drops.begin(),drops.end(),[&](const Drop &d){return d.y>210||now-d.born>1.5f||now<d.born;}),drops.end());
    if(drops.empty())return;
    // The droplets: squares of blood as big as a monster's pixels up close
    // (about 3 screen pixels to one), in the reds of the game's own blood
    // sprite (or its tint): two single pixels, a darker one, and a 2 by 2.
    static std::map<int,std::array<Image,4>> clumps;
    auto made=clumps.find(tint);
    if(made==clumps.end()) {
        // The shades the game's own spray and floor pools take (spray.cpp, blood.cpp).
        const auto &shades=bloodPalette(tint);
        auto shade=[&](float at){return shades.empty()?(byte)184:shades[std::clamp((int)std::lround(at*(shades.size()-1)),0,(int)shades.size()-1)];};
        byte bright=shade(0.7f),dark=shade(0.52f),deep=shade(0.35f);
        std::array<Image,4> made4;
        byte one[2]={bright,255},two[2]={dark,255},three[2]={deep,255};
        byte four[8]={bright,255,dark,255,dark,255,deep,255};
        made4[0]=upload(1,1,one);made4[1]=upload(1,1,two);made4[2]=upload(1,1,three);made4[3]=upload(2,2,four);
        made=clumps.emplace(tint,std::move(made4)).first;
    }
    // The sawed monster's own pixel size on the screen (of 320 by 200), kept as they fly.
    float pixelWide=std::clamp(160*projectionX/sprayDistance,1.0f,10.0f),pixelTall=std::clamp(100*projectionY/sprayDistance,1.0f,10.0f);
    for(int k=0;k<4;++k) {
        std::vector<Vertex> quads;
        const Image &clump=made->second[k];
        for(const Drop &drop:drops)if((int)drop.size==k&&k<3)
            screenQuad(quads,drop.x/160-1,1-drop.y/100,clump.width*pixelWide/160.0f,clump.height*pixelTall/100.0f,0,0,(float)clump.width,(float)clump.height,light,MODE_SCREEN|MODE_SPRITE);
        if(!quads.empty())draws.push_back({&clump,std::move(quads)});
    }
}

} // namespace doom3d
