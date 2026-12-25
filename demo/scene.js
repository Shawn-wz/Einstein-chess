"use strict";

// Each mesh is made of horizontal contours. The shader uses the local
// coordinates for the gemstone optics and world coordinates for shadows.
function makeScene(canvas, pick) {
  const gl = canvas.getContext("webgl2", {antialias:true, alpha:false});
  if (!gl) {
    document.querySelector("#board").textContent = "请在开启硬件加速、支持 WebGL 2 的浏览器中打开。";
    throw Error("WebGL 2 unavailable");
  }
  const program = gl.createProgram();
  for (const [type, code] of [[gl.VERTEX_SHADER, vertexSource],[gl.FRAGMENT_SHADER, fragmentSource]]) {
    const shader = gl.createShader(type);
    gl.shaderSource(shader,code);
    gl.compileShader(shader);
    if (!gl.getShaderParameter(shader,gl.COMPILE_STATUS)) throw Error(gl.getShaderInfoLog(shader));
    gl.attachShader(program,shader);
  }
  gl.linkProgram(program);
  if (!gl.getProgramParameter(program,gl.LINK_STATUS)) throw Error(gl.getProgramInfoLog(program));
  gl.useProgram(program);
  const uniforms = new Map();
  function u(name) {
    if(!uniforms.has(name)) uniforms.set(name,gl.getUniformLocation(program,name));
    return uniforms.get(name);
  }
  gl.enable(gl.DEPTH_TEST);

  const labels = document.createElement('canvas');
  labels.width = 1536;
  labels.height = 256;
  const ctx = labels.getContext("2d");
  ctx.fillStyle = "white";
  ctx.font = 'bold 212px "Times New Roman", serif';
  ctx.textAlign = "center";
  for(let i=0;i<6;i++) {
    const s = String(i+1), m = ctx.measureText(s);
    ctx.fillText(s,i*256+128,128+(m.actualBoundingBoxAscent-m.actualBoundingBoxDescent)/2);
  }
  gl.bindTexture(gl.TEXTURE_2D,gl.createTexture());
  gl.texImage2D(gl.TEXTURE_2D,0,gl.RGBA,gl.RGBA,gl.UNSIGNED_BYTE,labels);
  gl.generateMipmap(gl.TEXTURE_2D);
  gl.activeTexture(gl.TEXTURE1);
  gl.bindTexture(gl.TEXTURE_2D,gl.createTexture());
  const grain = new Uint8Array(256*256);
  let seed=431;
  for(let i=0;i<grain.length;i++) {
    seed = (Math.imul(seed,1664525)+1013904223)>>>0;
    grain[i]=seed>>>24;
  }
  gl.texImage2D(gl.TEXTURE_2D,0,gl.R8,256,256,0,gl.RED,gl.UNSIGNED_BYTE,grain);
  gl.texParameteri(gl.TEXTURE_2D,gl.TEXTURE_MIN_FILTER,gl.LINEAR);
  gl.uniform1i(u("grain"),1);

  const {sin,cos,PI} = Math;
  function contour(radius,y,steps,phase=0) {
    return Array.from({length:steps},(_,i)=>{
      const a=(i+phase)*2*PI/steps;
      return [cos(a)*radius,y,sin(a)*radius];
    });
  }
  function mesh(steps,layers) {
    const data=[];
    let previous;
    for (const [r,y,material,phase] of layers) {
      const loop=steps===4 ? [[r,y,r],[-r,y,r],[-r,y,-r],[r,y,-r]] : contour(r,y,steps,phase);
      if(previous) for(let i=0;i<steps;i++) {
        const j=(i+1)%steps;
        for(const v of [previous[i],loop[i],loop[j],previous[i],loop[j],previous[j]]) data.push(...v,material);
      }
      previous=loop;
    }
    const vao=gl.createVertexArray();
    gl.bindVertexArray(vao);
    gl.bindBuffer(gl.ARRAY_BUFFER,gl.createBuffer());
    gl.bufferData(gl.ARRAY_BUFFER,new Float32Array(data),gl.STATIC_DRAW);
    for(let i=0;i<2;i++){
      gl.vertexAttribPointer(i,i===0?3:1,gl.FLOAT,false,16,i*12);
      gl.enableVertexAttribArray(i);
    }
    return (x=0,y=0,z=0,num=0,status=0,scale=1)=>{
      gl.uniform3f(u("origin"),x,y,z);
      gl.uniform3f(u("params"),num,status,scale);
      gl.bindVertexArray(vao);
      gl.drawArrays(gl.TRIANGLES,0,data.length/4);
    };
  }
  // 0 table, 1 black marble, 2 brass, 3 marble tiles, 4 crystal, 5 crown.
  const table=mesh(4,[[60,-.42],[0,-.42,0]]);
  const plinth=mesh(4,[
    [2.69,-.42],[2.79,-.35,1],[2.79,-.30,1],[2.8,-.284,2],[2.8,-.26,2],
    [2.77,-.24,2],[2.77,-.135,1],[2.805,-.109,1],[2.805,-.058,1],
    [2.765,-.018,1],[2.74,-.018,2],[2.55,-.018,1],[2.525,-.018,2],[0,-.018,1]
  ]);
  const tile=mesh(4,[[.497,-.018],[.497,-.011,3],[.487,0,3],[0,0,3]]);
  const crystal=mesh(24,[
    [.314,0],[.364,.029,4],[.379,.051,2],[.379,.064,2],[.368,.073,2],
    [.393,.104,4,.5],[.401,.131,4,.5],[.401,.217,4],[.397,.242,4],
    [.385,.26,4],[.316,.333,4,.5],[.293,.348,4],[0,.348,5]
  ]);
  const home=[-.205,.89,1];
  let [az,alt,zoom]=home, view, state, frame=0;
  function camera(){
    const box=document.getElementById('board').getBoundingClientRect();
    const cx=box.x+box.width/2, cy=box.y+box.height/2-12;
    const d=14, size=2.805;
    const right=[cos(az),0,-sin(az)], up=[-sin(az)*sin(alt),cos(alt),-cos(az)*sin(alt)];
    const dir=[sin(az)*cos(alt),sin(alt),cos(az)*cos(alt)];
    let w=0,t=-Infinity,b=Infinity;
    for(const x of [-size,size]) for(const z of [-size,size]) for(const y of [-.42,.35]) {
      const depth=d-x*dir[0]-y*dir[1]-z*dir[2];
      const py=(x*up[0]+y*up[1]+z*up[2])/depth;
      w=Math.max(w,Math.abs((x*right[0]+z*right[2])/depth));
      t=Math.max(t,py); b=Math.min(b,py);
    }
    const f=Math.min(box.width/(2*w),box.height/(t-b))*zoom;
    const centerY=cy+(t+b)*f/2;
    gl.uniform3fv(u("eye"),dir.map(v=>v*d));
    gl.uniform3fv(u("right"),right);
    gl.uniform3fv(u("up"),up);
    gl.uniform4f(u("lens"),2*f/innerWidth,2*f/innerHeight,2*cx/innerWidth-1,1-2*centerY/innerHeight);
    view={cx,centerY,d,dir,right,up,f};
  }
  function draw(){
    frame=0;
    if(!state) return;
    camera();
    const {pieces,targets,active,chosen,hover}=state;
    gl.clear(gl.DEPTH_BUFFER_BIT | gl.COLOR_BUFFER_BIT);
    const positions=new Float32Array(48);
    pieces.forEach(({x,z,id,h},i)=>positions.set([x,z,id,h],4*i));
    gl.uniform4fv(u("pieces[0]"),positions);
    table();
    plinth();
    for(let i=0;i<25;i++){
      let status=chosen===i?3:targets.includes(i)?1:active.includes(i)?2:0;
      if(status && hover===i) status+=4;
      tile(i%5-2,0,Math.floor(i/5)-2,i,status);
    }
    for(const p of pieces) if(p.scale>0) crystal(p.x,p.h,p.z,p.id,0,p.scale);
  }
  function refresh(next){
    if(next) state=next;
    if(!frame) frame=requestAnimationFrame(draw);
  }
  function resize(){
    const scale=Math.min(2,devicePixelRatio*1.35,2600/innerWidth);
    canvas.width=Math.round(innerWidth*scale);
    canvas.height=Math.round(innerHeight*scale);
    gl.viewport(0,0,canvas.width,canvas.height);
    refresh();
  }
  resize();
  addEventListener("resize",resize);
  function hit(e){
    if(!view) return -1;
    const {cx,centerY,d,dir,right,up,f}=view;
    const ray=dir.map((v,i)=>-v+((e.clientX-cx)*right[i]+(centerY-e.clientY)*up[i])/f);
    function point(y){
      const t=(y-d*dir[1])/ray[1];
      return [d*dir[0]+t*ray[0],d*dir[2]+t*ray[2]];
    }
    // Test from the top down when pieces overlap in a low-angle view.
    for(const h of [.34,.28,.22,.16,.1,.045]){
      const [x,z]=point(h);
      for(const p of state.pieces){
        if(Math.hypot(p.x-x,p.z-z)<(h>.3?.327:.4)) return p.square;
      }
    }
    const [x,z]=point(0).map(v=>Math.floor(v+2.5));
    return x>=0&&x<5&&z>=0&&z<5?z*5+x:-1;
  }
  let drag;
  const top=document.getElementById("top");
  function updateView(a,e,s){
    az=a; alt=Math.min(PI/2,Math.max(.39,e)); zoom=Math.min(1.7,Math.max(.7,s));
    const flat=alt===PI/2;
    top.querySelector("span").textContent=flat?"斜视":"俯视";
    top.querySelector("use").setAttribute("href",flat?"#persp":"#grid");
    refresh();
  }
  top.onclick=()=>alt===PI/2?updateView(...home):updateView(0,PI/2,1);
  document.getElementById("reset").onclick=()=>updateView(...home);
  canvas.onwheel=e=>updateView(az,alt,zoom*Math.exp(-e.deltaY*.001));
  canvas.onpointerdown=e=>{
    if(!e.isPrimary || e.button!==0) return;
    canvas.setPointerCapture(e.pointerId);
    drag={x:e.clientX,y:e.clientY,az,alt};
  };
  canvas.onpointermove=e=>{
    if(!e.isPrimary || !state) return;
    if(drag){
      const dx=e.clientX-drag.x,dy=e.clientY-drag.y;
      if(drag.moved || Math.hypot(dx,dy)>4){
        drag.moved=true;
        updateView(drag.az-dx*.006,drag.alt+dy*.006,zoom);
      }
    } else {
      const h=hit(e);
      if(h!==state.hover){
        state.hover=h;
        canvas.style.cursor=state.targets.includes(h)||state.active.includes(h)?"pointer":"";
        refresh();
      }
    }
  };
  canvas.onpointercancel=()=>drag=null;
  canvas.onpointerup=e=>{
    if(!e.isPrimary || !drag) return;
    if(!drag.moved) pick(hit(e));
    drag=null;
  };
  return refresh;
}
