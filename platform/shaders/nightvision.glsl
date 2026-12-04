// The light amplification visor as night vision (F4 Light visor: style,
// c.doomLook.w: 1 green, 2 natural colour, 3 green with hazards in colour,
// 4 hybrid (colour and green half and half), 5 digital sensor), in place of
// DOOM's full bright:
// the world keeps its own light, fog and shadows and is amplified, the dark
// lifted a long way and the lit a little, so what was dark stays the darker
// and the room keeps its shape. In green it is one phosphor colour, the
// brightest burning toward white. Its static (c.doomLook.z: 1 everywhere,
// 2 in the dark): whole Doom pixels lighter or darker about 17 times a
// second, strongest where the amplifier works hardest.
float nightGrainHash(ivec2 p,uint seed) {
    uint h=uint(p.x)*0x8da6b343u^uint(p.y)*0xd8163841u^seed*0xcb1ab31fu;
    h^=h>>15;h*=0x2c1b3c6du;h^=h>>12;h*=0x297a2d39u;h^=h>>15;
    return float(h&255u)/255.0-0.5;
}
// Highlights rolled off: above a knee the brightest channel eases toward full
// instead of clipping, the others scaled with it so the hue holds.
vec3 nightHighlights(vec3 color) {
    float peak=max(color.r,max(color.g,color.b));
    const float knee=0.6;
    if(peak<=knee) return color;
    float eased=knee+(1.0-knee)*(1.0-exp(-(peak-knee)/(1.0-knee)));
    return color*(eased/peak);
}
// The gentle lift of the last pass: the dark raised, the bright left as it is
// (its slope 1 at full), so a lamp's detail isn't squeezed together.
float nightLift(float v) {v=saturate(v);return v*(1.0+1.2*(1.0-v)*(1.0-v));}
// pixel: the Doom pixel for the grain; grained: whether to grain at all.
vec3 nightVision(vec3 color,ivec2 pixel,bool grained) {
    float luma=dot(saturate(color),vec3(0.299,0.587,0.114));
    // The world's light is amplified where it is lit (world.frag, c.nightVision.x);
    // here only a gentle lift, for what is not lit that way (sky, particles).
    float lifted=nightLift(luma);
    if(grained&&c.doomLook.z>0.0) {
        float amount=c.doomLook.z>1.5?mix(0.2,1.0,1.0-smoothstep(0.02,0.25,luma)):1.0;
        lifted=saturate(lifted+0.08*amount*nightGrainHash(pixel,0x51ed270bu+uint(floor(c.fog.w*17.5))));
    }
    float style=floor(c.doomLook.w);
    // In colour: the same lift on the brightest channel, the hue kept, never clipping.
    float peak=max(color.r,max(color.g,color.b));
    float raised=nightLift(peak);
    if(grained&&c.doomLook.z>0.0) raised=saturate(raised+lifted-nightLift(luma));   // its grain
    vec3 colour=saturate(color*(raised/max(peak,0.004)));
    vec3 phosphor=mix(vec3(0.30,1.0,0.40)*lifted,vec3(lifted),0.6*pow(lifted,4.0));
    if(style==2.0) return colour;
    // Green, hazards in colour: the phosphor, with reds and oranges (blood, fire,
    // lamps, eyes) kept in their own colour, as smart goggles would flag them.
    if(style==3.0) {
        // Only strong reds and oranges: browns and the room's tan stay green.
        float hazard=smoothstep(0.45,0.7,(color.r-max(color.g*0.85,color.b))/max(peak,0.05))*smoothstep(0.02,0.08,peak);
        return mix(phosphor,colour,hazard);
    }
    // Hybrid: the colour picture and the phosphor half and half.
    if(style==4.0) return mix(colour,phosphor,0.5);
    // Digital sensor: natural colour, the shadows cooler and greyer with a colour
    // speckle in whole Doom pixels, as a low-light camera's.
    if(style==5.0) {
        float shade=1.0-smoothstep(0.04,0.4,lifted);
        vec3 cool=vec3(dot(colour,vec3(0.299,0.587,0.114)))*vec3(0.78,0.96,1.12);
        vec3 out3=mix(colour,cool,0.65*shade);
        if(grained) {
            uint seed=0x2f6b0a51u+uint(floor(c.fog.w*17.5));
            out3+=shade*0.07*vec3(nightGrainHash(pixel,seed),nightGrainHash(pixel,seed+7u),nightGrainHash(pixel,seed+13u));
        }
        return saturate(out3);
    }
    return phosphor;
}
