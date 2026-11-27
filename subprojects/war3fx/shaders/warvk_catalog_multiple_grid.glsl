// The final 64 columns retain the Stage T solar cosines and spacing.
// The extra 40 include the antisolar pole, with enough padding for 8 lanes.
float catalogSolarMu(int x) { return clamp(-0.25 + float(x-40)*(1.25/63.0),-1.0,1.0); }
vec2 catalogMultipleUv(float h,float mu) {
    float column=40.0+(mu+0.25)*(63.0/1.25);
    return vec2((clamp(column,0.0,103.0)+0.5)/104.0,gridUv(h,mu,vec2(64,32)).y);
}

// A point sun makes a finite march cell switch from shadow to full light
// when the planet limb crosses its centre. Integrate the geometric disc in
// elevation near the limb. Each strip has its exact projected disc area.
float discAreaBelow(float y) {
    y=clamp(y,-1.,1.);
    return .5+(asin(y)+y*sqrt(max(0.,1.-y*y)))/skyPi;
}
vec4 catalogIncidentBeam(Bands b,float h,float mu,bool horizontal) {
    float limb=-sqrt(max(0.,(h-groundH())*(2.*earth+h+groundH())))/(earth+h);
    if(horizontal)limb=max(0.,limb);
    float radius=max(cinema.sun.w,1.e-6);
    float span=radius*sqrt(max(1.e-10,1.-mu*mu));
    float edge=(limb-mu)/span;
    if(edge>=1.)return vec4(0);
    vec4 centre=directT(b,h,mu)*(horizontal?max(0.,mu):1.);
    if(edge<=-4.)return centre;
    float low=clamp(edge,-1.,1.);
    vec4 beam=vec4(0);
    for(int i=0;i<4;i++){
        float a=mix(low,1.,float(i)*.25),c=mix(low,1.,float(i+1)*.25);
        float m=clamp(mu+span*(a+c)*.5,-1.,1.);
        beam+=(discAreaBelow(c)-discAreaBelow(a))*directT(b,h,m)*(horizontal?max(0.,m):1.);
    }
    return mix(beam,centre,smoothstep(1.,4.,-edge));
}
