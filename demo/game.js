"use strict";
const $ = id => document.getElementById(id);
const render = makeScene($('scene'), clickSquare);
const historyStack=[];
const initial=()=>({
  board:[1,2,3,0,0, 4,5,0,0,0, 6,0,0,0,-4, 0,0,0,-5,-6, 0,0,-3,-2,-1],
  side:1, die:0, selected:-1, won:false
});
let game=initial(), busy=false;
const faces=['','5','19','159','1379','13579','134679'];
const rotations=[null,[0,0],[0,90],[90,0],[-90,0],[0,-90],[0,180]];
for(let n=1;n<=6;n++){
  const face=document.createElement('div');
  face.className='face';
  const [x,y]=rotations[n];
  const orientation=`rotateX(${x}deg) rotateY(${y}deg)`;
  face.style.transform=orientation+' translateZ(.499em)';
  const core=document.createElement('div');
  core.className='core';
  core.style.transform=orientation+' translateZ(.454em)';
  $('cube').append(core);
  for(const k of faces[n]){
    const dot=document.createElement('b');
    dot.style.gridArea=`${Math.ceil(+k/3)} / ${(+k-1)%3+1}`;
    face.append(dot);
  }
  $('cube').append(face);
}
function candidates(){
  const {board,side,die}=game;
  if(!die||game.won) return [];
  const exact=board.indexOf(side*die);
  if(exact>=0) return [exact];
  const result=[];
  for(const step of [1,-1]){
    for(let n=die+step;n>=1&&n<=6;n+=step){
      const i=board.indexOf(n*side);
      if(i>=0){result.push(i);break;}
    }
  }
  return result;
}
function destinations(){
  const {selected:i,side:s}=game;
  if(i<0||game.won) return [];
  const x=i%5+s, y=Math.floor(i/5)+s;
  const horizontal=x>=0&&x<5, vertical=y>=0&&y<5;
  return [horizontal?i+s:-1,vertical?i+5*s:-1,horizontal&&vertical?i+6*s:-1].filter(n=>n>=0);
}
function pieces(){
  return game.board.flatMap((id,i)=>id?[{x:i%5-2,z:Math.floor(i/5)-2,id,h:0,square:i,scale:1}]:[]);
}
function pose(die,spins=0){
  const [x,y]=rotations[die||5];
  return `rotateX(${-22+spins*360}deg) rotateY(${-27+spins*720}deg) rotateZ(9deg) rotateY(${-y}deg) rotateX(${-x}deg)`;
}
function update(){
  const {won,side,selected,die,board}=game;
  const active=candidates();
  $('turn').textContent='第 '+String(historyStack.length+(won?0:1)).padStart(2,'0')+' 回合';
  $('side').textContent=(side===1?'红方':'蓝方')+(won?'获胜':'行棋');
  $('side').parentNode.classList.toggle('blue',side===-1);
  $('undo').disabled=busy||!historyStack.length;
  $('restart').disabled=busy;
  $('roll').disabled=busy||!!die&&!won;
  $('roll').querySelector('span').textContent=won?'再来一局':'掷骰子';
  $('cube').style.transform=pose(die);
  $('message').textContent=won?'对局结束':busy?'掷骰中…':!die?'掷骰决定本回合可走的棋子':
    selected<0?`掷出 ${die} 点 · 请选择 ${active.map(i=>Math.abs(board[i])).join(' 或 ')} 号`:
    `掷出 ${die} 点 · 已选 ${Math.abs(board[selected])} 号\n点击金色标记落子`;
  render({pieces:pieces(),targets:destinations(),active,chosen:selected,hover:-1});
}
const reduced=matchMedia('(prefers-reduced-motion: reduce)');
$('roll').onclick=async()=>{
  if(busy) return;
  if(game.won){restart();return;}
  busy=true;
  update();
  const n=1+Math.floor(Math.random()*6);
  await $('cube').animate([{transform:pose(0)},{transform:pose(n,1)}],
    {duration:reduced.matches?0:710,easing:'cubic-bezier(.27,.04,.21,1)'}).finished;
  game.die=n;
  const choices=candidates();
  if(choices.length===1) game.selected=choices[0];
  busy=false;
  update();
};
function clickSquare(square){
  if(busy||game.won||!game.die) return;
  // A legal landing takes priority even when it captures a second candidate.
  if(destinations().includes(square)) move(square);
  else if(candidates().includes(square)){
    game.selected=game.selected===square&&candidates().length>1?-1:square;
    update();
  }
}
function move(to){
  busy=true;
  $('undo').disabled=$('restart').disabled=true;
  const {board,side,selected:from}=game;
  const all=pieces(), moving=all.find(p=>p.square===from), captured=all.find(p=>p.square===to);
  const x=moving.x,z=moving.z,start=performance.now();
  function animate(now){
    const t=reduced.matches?1:Math.min(1,Math.max(0,(now-start)/380));
    const a=t*t*(3-2*t);
    moving.x=x+(to%5-2-x)*a;
    moving.z=z+(Math.floor(to/5)-2-z)*a;
    moving.h=.52*Math.sin(Math.PI*t);
    if(captured) captured.scale=Math.max(0,1-a*1.7);
    render({pieces:all.filter(p=>p.scale>0),targets:[],active:[],chosen:-1,hover:-1});
    if(t<1){requestAnimationFrame(animate);return;}
    historyStack.push({...game,board:board.slice()});
    board[to]=board[from];
    board[from]=0;
    game.won=to===(side===1?24:0)||!board.some(p=>p*side<0);
    if(!game.won){game.side=-side;game.die=0;}
    game.selected=-1;
    busy=false;
    update();
  }
  requestAnimationFrame(animate);
}
function restart(){
  historyStack.length=0;
  game=initial();
  update();
}
$('restart').onclick=restart;
$('undo').onclick=()=>{game=historyStack.pop();update();};
$('help').onclick=()=>document.querySelector('dialog').showModal();
$('full').onclick=()=>document.fullscreenElement?document.exitFullscreen():document.documentElement.requestFullscreen();
document.addEventListener('fullscreenchange',()=> $('full').title=document.fullscreenElement?'退出全屏':'全屏');
update();
