import {defaultConfig,applyBasicControls,basicControls,validateConfig} from './vendor/locomotion/index.ts';
import {armControls,originalArmSettings} from './arm-tuning.js';

export const controls=[{name:'walkStepSpeed',label:{en:'Walk step speed'},description:{en:'Faster steps are shorter; slower steps are longer. Travel speed and playback stay unchanged.'},kind:'factor',min:.6,max:1.8,neutral:1,params:['stepFrequency','minStepFrequency','stepLength']},...basicControls.filter(c=>!['tempo','agility'].includes(c.name))];
export function resolveTuning(settings={}) {
  const basic=settings.basic||{},overrides=settings.overrides||{};
  for(const [key,value] of Object.entries(basic)) {
    const c=controls.find(c=>c.name===key);
    if(!c||!Number.isFinite(value)||value<c.min||value>c.max)throw new Error('Invalid tuning control: '+key);
  }
  const generated={...defaultConfig,...applyBasicControls(defaultConfig,basic)};
  const cadence=basic.walkStepSpeed??1;
  generated.stepFrequency*=cadence;generated.minStepFrequency*=cadence;generated.stepLength/=cadence;
  const config={...generated,...overrides};
  validateConfig(config);
  return config;
}
const title=s=>s.replace(/([a-z])([A-Z])/g,'$1 $2').replace(/^./,s=>s.toUpperCase());
function group(key) {
  if(/^(jump|landing|maxLanding|gravity|crouch|touch|finger|ground|footProbe|maxStep|toeClearance|maxExtra)/.test(key))return 'Terrain / actions (limited preview support)';
  if(/arm|elbow|shoulder|forearm|hand/i.test(key))return 'Arms and hands';
  if(/pelvis|spine|chest|head|trunk|lean|lateral/i.test(key))return 'Hips, torso and head';
  if(/run/i.test(key))return 'Running';
  if(/step|knee|heel|ankle|duty|lift|plant|variation/i.test(key))return 'Steps and feet';
  return 'Movement and turning';
}
export function setupTuning(onApply,matchRecording) {
  let applied={basic:{},overrides:{}},draft=structuredClone(applied);
  const host=document.getElementById('tuning'),rows=new Map(),basicInputs=new Map(),armInputs=new Map();
  host.innerHTML=`<summary>Mesquida controller - adjust view A</summary><p>Sliders update automatically after a short pause. Changes affect panel A only. Original reference B and recorded motion C are locked. Moving a simple slider clears its conflicting advanced overrides. Reset all restores the original Mesquida tuning. Turn off Early foot release for an exact baseline comparison.</p>
  <div class="tuning-actions"><button id="tuning-apply">Apply settings</button><button id="tuning-reset">Reset all settings</button><button id="tuning-save">Save settings</button><button id="tuning-load">Load settings</button><input id="tuning-file" type="file" accept=".json,application/json" hidden><span id="tuning-status" role="status"></span></div>
  <details open><summary>Upper arms, forearms and wrists</summary><p>Forearms follow the upper-arm swing with the bend and lag below. These controls affect A only.</p><div class="tuning-actions"><button id="arms-reference">Match original reference B</button><button id="arms-recording">Approximate recorded clip C</button><span id="arms-source" role="status"></span></div><div id="arm-tuning" class="tuning-grid"></div></details>
  <details><summary>Walking and whole-body controls</summary><div id="basic-tuning" class="tuning-grid"></div></details><details><summary>Advanced — individual parameters</summary><p>These values override the simple controls when edited. Blank means automatic. Lengths are metres, angles degrees, frequencies Hz. Recorded travel speed and heading stay fixed; navigation, jumping, crouching, fingers and terrain options cannot be fully evaluated in this preview.</p><input id="tuning-search" type="search" placeholder="Find a parameter…" aria-label="Find tuning parameter"><div id="advanced-tuning"></div></details>`;
  const $=id=>document.getElementById(id),status=$('tuning-status');
  let pending;
  function dirty(){status.textContent='Updating…';clearTimeout(pending);pending=setTimeout(()=>apply(),300);}
  function clearConflicts(c){for(const key of c.params)delete draft.overrides[key];}
  for(const [key,name,min,max,step,unit,description] of armControls){
    const row=document.createElement('div');row.className='tuning-control';
    const label=document.createElement('label');label.textContent=name;
    const output=document.createElement('output'),input=document.createElement('input');
    input.type='range';input.min=min;input.max=max;input.step=step;input.setAttribute('aria-label',name);
    const update=()=>{const value=resolveTuning(draft)[key];input.value=value;output.textContent=unit==='factor'?Math.round(value*100)+'%':Number(value.toFixed(2))+(unit==='deg'?'°':' Hz');};
    input.oninput=()=>{draft.overrides[key]=+input.value;update();dirty();};
    const reset=document.createElement('button');reset.textContent='Reset';reset.setAttribute('aria-label','Reset '+name);
    reset.onclick=()=>{draft.overrides[key]=draft.armReference?.values?.[key]??originalArmSettings()[key];update();dirty();};
    const small=document.createElement('small');small.textContent=description;
    label.append(output,input);row.append(label,small,reset);$('arm-tuning').append(row);armInputs.set(key,update);
  }
  for(const c of controls) {
    const row=document.createElement('div');row.className='tuning-control';
    const label=document.createElement('label');label.textContent=c.label.en;
    const output=document.createElement('output'),input=document.createElement('input');
    input.type='range';input.min=c.min;input.max=c.max;input.step=c.kind==='degrees'?1:.05;
    input.setAttribute('aria-label',c.label.en);label.append(output,input);
    const desc=document.createElement('small');desc.textContent=c.description.en;
    const reset=document.createElement('button');reset.textContent='Reset';reset.setAttribute('aria-label','Reset '+c.label.en);
    const refresh=()=>{input.value=draft.basic[c.name]??c.neutral;output.textContent=c.kind==='degrees'?input.value+'°':Math.round(input.value*100)+'%';};
    input.oninput=()=>{draft.basic[c.name]=+input.value;clearConflicts(c);refresh();dirty();};
    reset.onclick=()=>{delete draft.basic[c.name];clearConflicts(c);refresh();dirty();};
    row.append(label,desc,reset);$('basic-tuning').append(row);basicInputs.set(c.name,refresh);refresh();
  }
  const groups=new Map();
  for(const [key,value] of Object.entries(defaultConfig)) {
    const category=group(key);
    if(!groups.has(category)){
      const detail=document.createElement('details'),summary=document.createElement('summary'),grid=document.createElement('div');
      summary.textContent=category;grid.className='tuning-grid';detail.append(summary,grid);$('advanced-tuning').append(detail);groups.set(category,{detail,grid});
    }
    const row=document.createElement('div');row.className='tuning-control';
    const label=document.createElement('label');label.textContent=title(key);
    const input=document.createElement('input');input.type='number';input.step='any';input.setAttribute('aria-label',title(key));
    const code=document.createElement('small');code.textContent=key;
    const reset=document.createElement('button');reset.textContent='Auto';reset.setAttribute('aria-label','Reset '+title(key)+' to automatic');
    input.oninput=()=>{if(input.value==='')delete draft.overrides[key];else draft.overrides[key]=Number(input.value);dirty();};
    reset.onclick=()=>{delete draft.overrides[key];refresh();dirty();};
    label.append(input);row.append(label,code,reset);groups.get(category).grid.append(row);rows.set(key,{row,input});
  }
  function refresh(){
    for(const fn of basicInputs.values())fn();
    for(const fn of armInputs.values())fn();
    $('arms-source').textContent=draft.armReference?.label||'Current settings';
    const effective=resolveTuning({basic:draft.basic});
    for(const [key,{input}] of rows){input.value=draft.overrides[key]??'';input.placeholder=effective[key]===null?'Auto (hip width)':String(Number(effective[key].toFixed(5)));}
  }
  function apply(next=draft){
    clearTimeout(pending);
    try{
      resolveTuning(next);applied=structuredClone(next);draft=structuredClone(next);refresh();
      try{localStorage.setItem('fallout-gait-tuning-v1',JSON.stringify(applied));}catch{}
      status.textContent='Applied';onApply();
    }catch(e){status.textContent=e.message;}
  }
  $('tuning-apply').onclick=()=>apply();
  $('tuning-reset').onclick=()=>apply({basic:{},overrides:{}});
  function matchArms(source,notify=true){
    try{
      const match=source==='reference'?{values:originalArmSettings(),label:'Starting point: original Mesquida reference B'}:matchRecording(draft);
      draft.overrides={...draft.overrides,...match.values};draft.armReference=match;
      if(notify)apply();else{resolveTuning(draft);applied=structuredClone(draft);refresh();try{localStorage.setItem('fallout-gait-tuning-v1',JSON.stringify(applied));}catch{}}
    }catch(e){$('arms-source').textContent=e.message;}
  }
  $('arms-reference').onclick=()=>matchArms('reference');$('arms-recording').onclick=()=>matchArms('recording');
  $('tuning-save').onclick=()=>{
    try{resolveTuning(draft);const a=document.createElement('a');a.href=URL.createObjectURL(new Blob([JSON.stringify({version:1,...draft},null,2)],{type:'application/json'}));a.download='fallout-gait-settings.json';a.click();setTimeout(()=>URL.revokeObjectURL(a.href),1000);status.textContent='Saved current controls';}catch(e){status.textContent=e.message;}
  };
  $('tuning-load').onclick=()=>$('tuning-file').click();
  $('tuning-file').onchange=async e=>{
    try{const file=e.target.files[0];if(!file)return;const data=JSON.parse(await file.text());if(data.version!==1)throw new Error('Unsupported settings file');apply({basic:data.basic||{},overrides:data.overrides||{},armReference:data.armReference});}catch(err){status.textContent=err.message;}finally{e.target.value='';}
  };
  $('tuning-search').oninput=e=>{
    const term=e.target.value.toLowerCase();
    for(const [key,{row}] of rows)row.hidden=!title(key).toLowerCase().includes(term)&&!key.toLowerCase().includes(term);
    for(const {detail,grid} of groups.values()){detail.hidden=![...grid.children].some(r=>!r.hidden);if(term)detail.open=true;}
  };
  try{const saved=JSON.parse(localStorage.getItem('fallout-gait-tuning-v1'));if(saved){resolveTuning(saved);applied=saved;draft=structuredClone(saved);status.textContent='Restored saved settings';}}catch{}
  refresh();
  const get=()=>({settings:structuredClone(applied),config:resolveTuning(applied)});get.matchArms=matchArms;get.load=apply;return get;
}
