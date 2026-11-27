// Incident light and material response used for the protected stock colour
// and the D2 comparison. Requires the film sky uniforms and material sampler.
vec3 legacyEnvironment(vec3 world, vec3 N, vec3 V, vec3 baseColor,
                       float metal, float rough, vec3 sun) {
    vec3 L=cinema.sun.xyz;
    // Integrate a small cosine-weighted hemisphere for diffuse IBL. At summit
    // altitude, a bright cloud deck also reflects light onto the underside of
    // a sphere or leaf. Estimate its diffuse return before the cloud raymarch.
    vec3 zenith=textureLod(sampler2D(skyView,linearSampler),domeUv(vec3(0,0,1)),0).rgb;
    vec3 hemisphere=zenith*.25;
    for(int i=0;i<4;i++) {
        float az=float(i)*(.5*skyPi);
        vec3 incoming=vec3(.8660254*cos(az),.8660254*sin(az),.5);
        hemisphere+=.1875*textureLod(sampler2D(skyView,linearSampler),domeUv(incoming),0).rgb;
    }
    float aboveDeck=smoothstep(cinema.cloudLayer.x,cinema.cloudLayer.y,world.z);
    float deck=cinema.cloudPhase.w*aboveDeck*cinema.cloudLayer.z;
    float lowSun=1.0-smoothstep(0.0,0.24,max(0.0,L.z));
    // Warm alpenglow bounce rising off the sunlit sea of clouds onto summit stone & flower undersides!
    vec3 cloudGlowTint=mix(vec3(.92,.89,.86),mix(vec3(1.0,.52,.26),cinema.cloudTint.rgb,0.45),lowSun);
    vec3 bounce=deck*cinema.cloudShadow.w*(hemisphere+sun*max(0.06,L.z)*0.32)*cloudGlowTint;
    vec3 upper=textureLod(sampler2D(skyView,linearSampler),domeUv(normalize(N+vec3(0,0,.51))),0.0).rgb;
    // Richer cool-twilight sky dome fill + subtle twilight shadow floor so carved normal-map relief
    // stays crisp & readable on backlit granite monoliths and stone archways!
    vec3 twilightFill=mix(vec3(0.025,0.035,0.068),vec3(0.055,0.048,0.075),0.5+0.5*N.z);
    vec3 diffuse=mix(hemisphere,upper,.48)*1.55+twilightFill+bounce*(.60-.40*N.z);
    vec3 R=reflect(-V,N);
    vec3 mirror=textureLod(sampler2D(skyView,linearSampler),domeUv(R),0.0).rgb;
    // A mirror-smooth surface (still water) also shows the discs and the stars:
    // the sky-view LUT holds the sky's glow only.
    if(rough<0.06 && R.z>0.0) {
        vec3 discTr=textureLod(sampler2D(transmittance,linearSampler),opticalUv(observerHeight(),cinema.sun.z),0.0).rgb;
        mirror+=celestial(R,discTr,1.0/max(cinema.viewport.z,cinema.viewport.w));
    }
    mirror+=bounce*(1.0-smoothstep(-.18,.08,R.z));
    vec3 spec=mix(mirror,diffuse,rough*rough);
    vec3 F=fresnel(mix(vec3(.04),baseColor,metal),max(0.0,dot(N,V)));
#ifdef D2_SPECULAR
    return F*spec;
#else
    return baseColor*(1.0-metal)*(1.0-F)*diffuse+F*spec;
#endif
}
