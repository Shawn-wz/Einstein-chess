"use strict";
const vertexSource = `#version 300 es
layout(location=0) in vec3 position;
layout(location=1) in float kind;
uniform vec3 eye, right, up, origin, params;
uniform vec4 lens;
out vec3 world, local;
flat out int mat;
void main(){
  mat=int(kind);
  local=position;
  world=origin+local*params.z;
  vec3 delta=world-eye;
  float z=-dot(delta,normalize(eye));
  vec2 xy=vec2(dot(delta,right),dot(delta,up));
  gl_Position=vec4(lens.xy*xy+lens.zw*z,1.002*z-.2,z);
}`;

const fragmentSource = `#version 300 es
precision highp float;
uniform vec3 eye, params, right, up;
uniform vec4 pieces[12]; // x, z, signed piece number, elevation
uniform int marks; // last move, suggested move, friendly capture, goal
uniform sampler2D grain, labels;
in vec3 world,local;
flat in int mat;
out vec4 color;
const vec3 lightDir=vec3(-.539,.728,-.424);
const vec3 gold=vec3(1.,.765,.419);
float sat(float x){return clamp(x,0.,1.);}
float sq(float x){return x*x;}
float noise(vec2 uv){return textureLod(grain,uv/256.,0.).r-.5;}
float fbm(vec2 p){
  mat2 m=mat2(1.68,1.27,-1.27,1.68);
  float f=0.;
  float amp=.63;
  for(int i=0;i<6;i++){
    f+=amp*noise(p);
    amp*=.55;
    p=m*p+7.76;
  }
  return f;
}
float line(float d,float w){
  float a=max(.0001,fwidth(d)*.55);
  return 1.-smoothstep(w-a,w+a,abs(d));
}
float box(vec2 p){return max(abs(p.x),abs(p.y));}
float spot(vec3 d,vec3 axis,float power){
  return pow(sat(dot(d,normalize(axis))),power);
}
// Soft boxes, a skylight and two narrow strips reflected by the facets.
float studio(vec3 r){
  float window=smoothstep(.94,.985,dot(normalize(vec3(-.45,.6,-.68)),r));
  window*=.38+.62*smoothstep(.006,.04,abs(r.x+.49));
  return .08+.18*max(0.,r.y)+1.9*window
    +3.*spot(r,vec3(-.65,.28,.72),65.)
    +1.5*spot(r,vec3(.8,.34,.45),84.)
    +1.7*spot(r,vec3(.68,.11,-.64),54.)
    +.63*spot(r,vec3(.3,-.95,.08),9.)
    +.9*exp(-90.*abs(r.y+.13));
}
vec3 brass(vec3 n,vec3 r){
  return gold*(.31+.4*sat(dot(n,lightDir))+.52*studio(r)
    +.24*sin(world.x*3.+world.z*2.)+.09*noise(world.xz*190.)) + .2*studio(r);
}
vec3 table(vec2 p){
  float dist=length(p*vec2(.83,1.));
  float light=exp(-.048*dot(p+vec2(2.5,3.),p+vec2(2.5,3.)));
  float f=fbm(p*1.7)+.4*noise(p*230.);
  float streak=dot(p,vec2(.83,-.52));
  light*=.8+.32*sin(streak*2.1)+.14*sin(streak*4.5);
  vec3 c=vec3(.033,.066,.091)+vec3(.084,.155,.178)*light;
  c*=1.+f*.49;
  // Ground contact and the offset shadow of the slab.
  vec2 q=max(abs(p-.17)-2.73,0.);
  c*=.13+.87*smoothstep(0.,.67,length(q));
  c*=.66+.34*smoothstep(0.,1.6,dist-3.);
  return c;
}
float stoneGrain(vec2 p){
  vec2 uv=mat2(1.1,.32,-.51,1.36)*p;
  float clouds=fbm(uv*2.);
  float folded=fbm(uv*.82+clouds*.36);
  float band=abs(folded+.28*clouds+.11*fbm(uv*9.)+.016*noise(uv*160.));
  return .33*clouds+.22*folded-.065*exp(-sq(band*14.))
    -.17*exp(-band*95.)+.038*noise(p*245.)+.042*fbm(p*64.);
}
vec3 slab(vec3 n,vec3 r){
  vec2 uv=world.xz+world.y*vec2(1.,-2.);
  float vein=stoneGrain(uv*1.3);
  vec3 c=vec3(.096,.136,.151)-vein*vec3(.37,.39,.38);
  c*=.56+.55*dot(n,lightDir);
  c+=studio(r)*.13;
  if(n.y>.99){
    vec2 p=abs(world.xz);
    float k=max(p.x,p.y), d=min(p.x,p.y);
    vec2 v=p-2.645;
    float star=abs(v.x)+abs(v.y);
    float inlay=max(line(k-2.706,.004),line(k-2.583,.004));
    if(d>2.52) inlay=max(line(star-.076,.007),line(star,.031));
    else if(d<2.5){
      float x=abs(fract(d)-.5);
      inlay=max(inlay,line(x+abs(k-2.645),.027));
    }
    c=mix(c,brass(n,r),inlay);
  }
  return c;
}
vec3 tile(vec3 n,vec3 r){
  vec2 p=world.xz;
  bool white=(int(params.x)%2==0);
  float g=stoneGrain(p+vec2(params.x*3.173,params.x*7.11));
  vec3 c=white?vec3(.875,.828,.735)+g:vec3(.359,.422,.438)-g*1.21;
  float illum=.91-.052*p.x-.045*p.y;
  c*=illum*(.57+.58*dot(n,lightDir));
  c+=.061*studio(r)+vec3(.095,.104,.12)*spot(r,vec3(-.23,.64,-.71),11.);
  c*=1.-.235*smoothstep(2.42,2.51,box(p));
  float shade=1.;
  vec3 glow=vec3(0.);
  for(int i=0;i<12;i++){
    vec4 chip=pieces[i];
    if(chip.z==0.) break;
    vec2 delta=p-chip.xy;
    float h=chip.w;
    float d=length(delta);
    vec2 shadow=delta-vec2(.75,.55)*(.215+h);
    float ds=length(shadow);
    shade*=1.-.63*(1.-smoothstep(.29,.51+h*.3,d))/(1.+h*6.);
    shade*=1.-.58*(1.-smoothstep(.26,.54+h*.3,ds))/(1.+h);
    vec3 tint=chip.z>0.?vec3(1.,.055,.06):vec3(.04,.44,1.);
    float a=atan(shadow.y,shadow.x);
    float edge=ds+.006*cos(a*12.)+.012*sin(a*5.);
    float pool=exp(-sq((edge-.275)*24.))*(.27+.085*sin(a*24.))+.22*exp(-sq((ds-.19)*13.));
    glow+=tint*(pool+.19*exp(-sq(d*2.25)))/(1.+h*2.);
  }
  c=c*shade+glow;
  float status=mod(params.y,4.);
  if(status>0.){
    float d=length(local.xz);
    float k=box(local.xz);
    float edge=status==1.?k-.446:d-.443;
    c+=gold*.36*exp(-abs(edge)*27.);
    if(params.y>3.) c+=gold*.17;
    c=mix(c,vec3(.55,.305,.08),line(edge,.02));
    c=mix(c,vec3(1.,.91,.51),line(edge,.012));
    if(status==2.) c=mix(c,c*.55,step(0.,sin(14.*atan(local.z,local.x)))*line(edge,.022));
    if(status==1.){
      float diamond=abs(local.x)+abs(local.z);
      c=mix(c,vec3(.52,.26,.045),line(diamond,.135));
      c=mix(c,vec3(1.,.87,.51),line(diamond,.098));
    }
  }
  if((marks & 8)!=0){
    vec2 q=local.xz*(params.x==0.?1.:-1.)+vec2(.30,.30);
    float arrow=max(line(length(q),.035),line(abs(q.x)+abs(q.y)-.112,.014));
    vec3 goal=params.x==0.?vec3(.04,.36,.79):vec3(.78,.06,.11);
    c=mix(c,goal,.75*arrow);
  }
  if((marks & 1)!=0){
    c=mix(c,vec3(.99,.65,.16),.18);
    c=mix(c,vec3(.87,.49,.09),line(length(local.xz+vec2(.403)),.044));
  }
  if((marks & 2)!=0){
    c=mix(c,vec3(.05,.28,.23),line(box(local.xz)-.437,.04));
    c=mix(c,vec3(.38,1.,.81),line(box(local.xz)-.437,.024));
  }
  if((marks & 4)!=0){
    vec2 q=local.xz-vec2(.364,.364);
    c=mix(c,vec3(.65,.10,.026),line(length(q),.102));
    c=mix(c,vec3(1.,.93,.65),max(line(box(vec2(q.x,q.y+.022)*vec2(2.7,1.)),.041),
      line(length(q-vec2(0.,.043)),.018)));
  }
  return c;
}

// Follow refracted light to a cylindrical inner wall or the polished base.
// The quantized wall normals match the 24 outer facets.
vec3 gem(vec3 n,vec3 v,vec3 r){
  bool red=params.x>0.;
  vec3 base=red?vec3(.32,.002,.041):vec3(.004,.045,.26);
  vec3 bright=red?vec3(1.,.052,.108):vec3(.008,.48,1.);
  vec3 fire=red?vec3(1.,.43,.32):vec3(.28,.89,1.);
  vec3 p=local;
  float radius=length(p.xz);
  vec3 ray=refract(-v,n,1./1.58);
  float energy=.0, depth=0., sparkle=0.;
  for(int i=0;i<3;i++){
    float a=dot(ray.xz,ray.xz)+.0001;
    float b=dot(ray.xz,p.xz);
    float wall=(sqrt(max(0.,b*b+a*(.16-dot(p.xz,p.xz))))-b)/a;
    float cap=((ray.y>0.?.349:0.)-p.y)/ray.y;
    float t=min(wall,cap);
    p+=ray*t;
    depth+=t;
    float angle=round(atan(p.z,p.x)*3.8197186)*.2617994;
    vec3 normal=wall<cap ? normalize(vec3(cos(angle),p.y>.23?.85:(p.y<.11?-.76:0.),sin(angle)))
                         : vec3(0.,sign(ray.y),0.);
    float incidence=abs(dot(ray,normal));
    float light=studio(ray);
    float caustic=abs(dot(ray,normalize(vec3(.54,.58,.61))));
    sparkle+=exp(-sq((caustic-.61)*14.))*exp(-depth*1.2);
    if(p.y<.001) light+=.35+.54*exp(-sq((length(p.xz)-.302)*42.));
    energy+=light*(.29+.53*incidence)*exp(-depth*1.25);
    ray=reflect(ray,normal);
    p+=ray*.001;
  }
  float fres=pow(1.-sat(dot(n,v)),4.);
  float glint=studio(r);
  vec3 c=base*(.32+energy)+bright*energy*.84;
  c+=fire*sparkle*.47;
  c+=vec3(1.,.98,.94)*(.095+fres*.87)*glint;
  c+=bright*.37*exp(-sq((local.y-.109)*42.));
  c+=.48*glint*glint*smoothstep(.22,.95,1.-n.y);
  vec2 axis=normalize(local.xz);
  float spec=dot(axis,right.xz);
  float rim=exp(-sq((local.y-.246)*145.))+.67*exp(-sq((local.y-.115)*160.));
  c+=rim*(.12+1.3*pow(abs(spec),8.)+.54*glint);
  float cut=dot(normalize(n.xz+.0001),right.xz);
  float beam=exp(-sq((cut+.68)*11.))+.74*exp(-sq((cut-.91)*18.));
  c+=beam*(.18+1.5*exp(-sq((local.y-.317)*28.)));
  c+=fire*exp(-sq((local.y-.08)*115.))*1.1;
  if(mat==5){
    vec2 uv=vec2(dot(local.xz,right.xz),dot(local.xz,vec2(-right.z,right.x)));
    vec2 atlas=(uv/.54+.5+vec2(abs(params.x)-1.,0.))/vec2(6.,1.);
    float mask=texture(labels,atlas).a;
    c=mix(base*.84+bright*.21,min(c,bright*1.15+base*.65),.54+.4*smoothstep(.12,.303,radius));
    c+=bright*(.085+.11*sin(7.*uv.x-5.*uv.y));
    c+=vec3(.25,.26,.29)*smoothstep(.15,.17,-uv.y-uv.x*.42);
    c+=(.35+.84*beam)*line(radius-.286,.006);
    c+=.89*exp(-sq((uv.x+.168)*19.)-sq((uv.y+.224)*54.));
    c=mix(c,vec3(1.,.884,.635),line(radius-.263,.004)*.88);
    c*=1.-texture(labels,atlas-vec2(.002,.023)).a*.68;
    c=mix(c,vec3(1.,.978,.89),mask);
  }
  return c;
}
void main(){
  vec3 v=normalize(eye-world);
  vec3 n=normalize(cross(dFdx(world),dFdy(world)));
  vec3 r=reflect(-v,n);
  vec3 c;
  if(mat==0) c=table(world.xz);
  else if(mat==1) c=slab(n,r);
  else if(mat==2) c=brass(n,r);
  else if(mat==3) c=tile(n,r);
  else c=gem(n,v,r);
  float vignette=length(vec2(dot(v,right),dot(v,up)));
  c*=1.-.42*smoothstep(.24,.59,vignette);
  color=vec4(c+.009*noise(gl_FragCoord.xy),1.);
}`;
