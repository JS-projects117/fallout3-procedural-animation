import fs from 'node:fs';
const frames=JSON.parse(fs.readFileSync('../../out/cmu-samples.json'));const start=54,end=185;const selected=frames.slice(start,end);const duration=frames[end].time-frames[start].time;const displacement=Math.hypot(...[0,2].map(i=>frames[end].root[i]-frames[start].root[i]));
// Remove the small cycle seam drift, spread over the cycle; preserve measured
// poses and phase. Store a periodic sample table, not a generated oscillator.
const names=Object.keys(selected[0].points);const samples=selected.map((f,i)=>Object.fromEntries(names.map(n=>[n,f.points[n].map((v,k)=>v-(frames[end].points[n][k]-frames[start].points[n][k])*i/selected.length)])));
fs.writeFileSync('reference/cmu-walk-cycle.json',JSON.stringify({source:'CMU 07_01, Bruce Hahne BVH conversion',url:'https://github.com/una-dinosauria/cmu-mocap/blob/master/data/007/07_01.bvh',startFrame:55,endFrame:186,duration,displacement,speed:displacement/duration,samples}));console.log({duration,displacement,speed:displacement/duration,samples:samples.length});
