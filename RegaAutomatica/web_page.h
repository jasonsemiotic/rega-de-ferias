// Painel web servido pelo ESP8266 (http://rega.local ou pelo IP)
#pragma once

static const char INDEX_HTML[] PROGMEM = R"rawliteral(<!DOCTYPE html>
<html lang="pt-BR"><head><meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>Rega Automática</title>
<style>
body{font-family:system-ui,-apple-system,sans-serif;margin:0;background:#f2f5f1;color:#1d2b1f}
header{background:#2f6b3a;color:#fff;padding:12px 16px;display:flex;flex-wrap:wrap;gap:8px;align-items:center;justify-content:space-between}
header h1{margin:0;font-size:1.25em}
#info{font-size:.8em;opacity:.9}
main{max-width:960px;margin:auto;padding:12px}
.cards{display:grid;gap:12px;grid-template-columns:repeat(auto-fit,minmax(270px,1fr))}
.card{background:#fff;border-radius:10px;padding:14px;box-shadow:0 1px 3px #0002}
.card h2{margin:0 0 6px;font-size:1.1em}
.big{font-size:2.1em;font-weight:600}
.bar{height:20px;background:#e4e9e3;border-radius:6px;position:relative;overflow:hidden;margin:6px 0}
.fill{height:100%;background:#3a8fd6;transition:width .6s}
.mk{position:absolute;top:0;bottom:0;width:3px}
.mk.d{background:#d9822b}.mk.t{background:#2f6b3a}
.st{display:inline-block;padding:2px 9px;border-radius:10px;background:#e4e9e3;font-size:.85em}
.st.WATERING{background:#3a8fd6;color:#fff}.st.SOAKING{background:#a9d0ef}
.st.WAIT_PUMP{background:#f3d28b}.st.FAULT{background:#c0392b;color:#fff}
.small{font-size:.82em;color:#556}
.fault{color:#c0392b;font-weight:600;font-size:.9em}
button{padding:7px 11px;border:0;border-radius:6px;background:#2f6b3a;color:#fff;cursor:pointer;margin:2px 1px;font-size:.9em}
button.g{background:#6c7a6e}button.r{background:#c0392b}
input,select{padding:5px;border:1px solid #bbb;border-radius:5px;width:78px;font-size:.9em}
input[type=text]{width:130px}input[type=checkbox]{width:auto}
table{border-collapse:collapse;width:100%;font-size:.9em}
td,th{padding:5px;border-bottom:1px solid #e4e9e3;text-align:left;vertical-align:middle}
section{background:#fff;border-radius:10px;padding:14px;margin-top:14px;box-shadow:0 1px 3px #0002;overflow-x:auto}
section h2{margin-top:0;font-size:1.1em}
#ev div{font-size:.82em;border-bottom:1px solid #eee;padding:3px 0}
.warn{background:#fdecea;color:#8b1e12;padding:8px 12px;border-radius:8px;margin-bottom:10px;display:none}
</style></head><body>
<header><div><h1>🌱 Rega Automática</h1><div id="info">carregando…</div></div>
<div><button id="autoBtn" onclick="toggleAuto()">…</button><button class="r" onclick="api('/api/stop')">⏹ Parar tudo</button></div></header>
<main>
<div id="warn" class="warn"></div>
<div class="cards" id="cards"></div>

<section id="water"><h2>💧 Reservatório</h2>
<div id="wtxt" class="small"></div>
<div class="bar"><div class="fill" id="wf"></div></div>
<button onclick="refill(true)">Reabasteci (cheio)</button>
<button class="g" onclick="refill(false)">Informar litros…</button>
</section>

<section><h2>Configurações</h2>
<form id="cfg" onsubmit="saveCfg(event)">
<table id="cfgt"></table>
<p>
<label><input type="checkbox" name="readMode" value="1" id="readMode"> <b>Modo leitura</b>: sem rega automática, envia as leituras de hora em hora no Telegram</label><br><br>
<label><input type="checkbox" name="useReservoir" value="1" id="useRes"> Usar boia do reservatório (ADS A3)</label><br><br>
Não regar entre <input type="number" name="quietStart" id="qs" min="0" max="23"> h e
<input type="number" name="quietEnd" id="qe" min="0" max="23"> h
<span class="small">(valores iguais = sem restrição; precisa de Wi-Fi para saber a hora)</span>
</p>
<p>
Capacidade do reservatório <input type="number" name="reservoirLiters" id="rl" min="0" max="5000"> L
<span class="small">(0 = sem contador; ao mudar, considera cheio)</span><br><br>
Avisar no Telegram abaixo de <input type="number" name="waterAlertPct" id="wa" min="0" max="90"> %<br><br>
Relatório diário no Telegram às <input type="number" name="reportHour" id="rh" min="0" max="24"> h
<span class="small">(24 = desligado)</span>
</p>
<button type="submit">💾 Salvar</button>
<button type="button" class="g" onclick="fillForm(true)">Desfazer alterações</button>
</form>
<p class="small">Vazão: com a mangueira montada, coloque a saída num copo medidor, clique "Teste de vazão" (a bomba liga por 10 s) e informe os mL medidos. Repita 2–3 vezes; a última medida é a que vale.
Calibração: com o sensor <b>no ar/terra bem seca</b> clique "Seco"; com o sensor <b>num copo d'água</b> (até a linha) clique "Molhado".</p>
</section>

<section><h2>📄 Leituras gravadas</h2>
<p class="small">A placa grava uma linha por hora (umidade e leitura bruta de cada vaso), além de cada rega. Abra no Excel ou no Google Planilhas.</p>
<p><a href="/leituras.csv"><button type="button">⬇ Baixar leituras (CSV)</button></a>
<a href="/leituras-antigas.csv"><button type="button" class="g">Leituras antigas</button></a>
<button type="button" class="r" onclick="if(confirm('Apagar todas as leituras gravadas?'))api('/api/clearlog')">Apagar leituras</button>
<span class="small" id="logsz"></span></p>
</section>

<section><h2>Últimos eventos</h2><div id="ev"></div></section>
</main>
<script>
const N={IDLE:'Aguardando',WAIT_PUMP:'Na fila da bomba',WATERING:'Regando',SOAKING:'Absorvendo água',FAULT:'FALHA'};
let S=null,built=false,filled=false;
const $=id=>document.getElementById(id);
async function api(p,params){
  const r=await fetch(p,{method:'POST',body:new URLSearchParams(params||{})});
  const t=await r.text(); if(!r.ok) alert(t); refresh(); return t;}
function fmt(s){s=+s;if(s<60)return s+' s';return Math.floor(s/60)+' min '+(s%60)+' s';}
function build(){
  let h='';
  S.pots.forEach((p,i)=>{h+=`<div class="card"><h2 id="n${i}"></h2>
  <div><span class="big" id="pc${i}"></span> <span class="st" id="st${i}"></span></div>
  <div class="bar"><div class="fill" id="f${i}"></div><div class="mk d" id="md${i}" title="começa a regar"></div><div class="mk t" id="mt${i}" title="meta"></div></div>
  <div class="small" id="d${i}"></div><div class="fault" id="mo${i}"></div><div class="fault" id="fa${i}"></div>
  <div style="margin-top:8px"><input type="number" id="sec${i}" value="10" min="1" max="120"> s
  <button onclick="api('/api/water',{pot:${i},sec:$('sec${i}').value})">💧 Regar agora</button></div>
  <div><button class="g" onclick="flowTest(${i})">🧪 Teste de vazão</button><button class="g" onclick="flowSet(${i})">Informar mL medidos</button></div>
  <div><button class="g" onclick="hand(${i})">✋ Reguei à mão…</button></div>
  <div><button class="g" onclick="cal(${i},'dry')">Calibrar seco</button><button class="g" onclick="cal(${i},'wet')">Calibrar molhado</button>
  <button class="g" onclick="if(confirm('Apagar o aprendizado deste vaso? (use ao trocar a planta)'))api('/api/forget',{pot:${i}})">Apagar aprendizado</button>
  <button class="r" id="cf${i}" onclick="api('/api/clearfault',{pot:${i}})">Limpar falha</button></div></div>`;});
  $('cards').innerHTML=h; built=true;}
function flowTest(i){if(confirm(`A saída da mangueira do vaso ${i+1} está no copo medidor? A bomba vai ligar por ${S.flowTestSec} s.`))api('/api/flowtest',{pot:i});}
async function flowSet(i){const ml=prompt(`Quantos mL saíram em ${S.flowTestSec} s no vaso ${i+1}?`);if(!ml)return;
  const r=await fetch('/api/flow',{method:'POST',body:new URLSearchParams({pot:i,ml})});const t=await r.text();
  alert(r.ok?`Vazão salva: ${t} mL/min`:t);filled=false;refresh();}
async function hand(i){const ml=prompt(`Quantos mL você regou à mão no vaso ${i+1}?`);if(!ml)return;
  const r=await fetch('/api/handwater',{method:'POST',body:new URLSearchParams({pot:i,ml})});alert(r.ok?'Registrado!':await r.text());refresh();}
function cal(i,pt){if(confirm(pt=='dry'?'Sensor está no AR ou em terra bem SECA?':'Sensor está mergulhado na ÁGUA?'))api('/api/calibrate',{pot:i,point:pt});}
function render(){
  if(!built)build();
  $('info').textContent=`${S.time} · ${S.net} · ${S.telegram}`;
  const W=S.water;
  if(W.capacity>0){
    $('wtxt').innerHTML=`<span class="big">${(W.leftMl/1000).toFixed(1)} L</span> de ${W.capacity} L (${W.percent}%)`+
      (W.daysLeft>=0?` · dura ~<b>${W.daysLeft} dia(s)</b>`:'')+`<br>Hoje: ${(W.todayMl/1000).toFixed(1)} L`+
      (W.avgMl?` · média ${(W.avgMl/1000).toFixed(1)} L/dia`:'')+'<br>Estimativa pelo tempo de bomba × vazão. Confira de vez em quando.';
    $('wf').style.width=W.percent+'%'; $('wf').style.background=W.percent<=W.alertPct?'#c0392b':'#3a8fd6';
  } else $('wtxt').textContent='Contador desligado: informe a capacidade do reservatório nas configurações abaixo.';
  const ab=$('autoBtn'); ab.textContent=S.auto?'⏸ Pausar automático':'▶ Ligar automático'; ab.className=S.auto?'':'g';
  let w=[];
  if(!S.ads)w.push('ADS1115 não encontrado: verifique fios SDA/SCL/3,3V/GND.');
  if(!S.auto)w.push('Rega automática PAUSADA.');
  if(S.readMode)w.push('📊 MODO LEITURA ligado: sem rega automática; leituras de hora em hora no Telegram. Registre cada rega à mão com "Reguei à mão".');
  $('logsz').textContent=`(${(S.logBytes/1024).toFixed(1)} KB gravados)`;
  if(S.useReservoir&&!S.reservoirOk)w.push('Reservatório VAZIO: rega bloqueada.');
  if(S.quiet)w.push('Horário sem rega (configurado).');
  $('warn').style.display=w.length?'block':'none'; $('warn').innerHTML=w.join('<br>');
  S.pots.forEach((p,i)=>{
    $('n'+i).textContent=p.name+(p.enabled?'':' (auto desligado)');
    $('pc'+i).textContent=p.sensorOk?Math.round(p.percent)+'%':'--';
    const st=$('st'+i); st.className='st '+p.state;
    st.textContent=N[p.state]+(p.remaining?' · '+fmt(p.remaining):'');
    $('f'+i).style.width=(p.sensorOk?p.percent:0)+'%';
    $('md'+i).style.left=p.dry+'%'; $('mt'+i).style.left=p.target+'%';
    $('d'+i).innerHTML=`Rega abaixo de ${p.dry}% até ${p.target}% · pulso ${p.pulseMl} mL (${p.pulseSec} s)<br>
    Hoje: ${p.pulsesToday}/${p.maxPulses} pulsos · ~${p.mlToday} mL · leitura bruta ${p.raw}${p.sensorOk?'':' <b style="color:#c0392b">SENSOR COM PROBLEMA</b>'}`;
    $('d'+i).innerHTML+=`<br>Aprendido: ${p.learnDays?(p.learnAvg+' mL/dia em '+p.learnDays+' dia(s)'+(p.learnDays<3?' (usa a partir de 3)':'')):'ainda sem dias completos'} · hoje ${p.learnToday} mL${p.learnValid?'':' (não conta)'}`;
    $('mo'+i).textContent=p.mode=='SENSOR'?'':'⚠️ Modo reserva: '+p.modeText+` (crédito ${p.credit} mL)`;
    $('fa'+i).textContent=p.fault; $('cf'+i).style.display=p.state=='FAULT'?'':'none';
  });
  $('ev').innerHTML=S.events.map(e=>`<div><b>${e.t}</b> ${e.m}</div>`).join('');
  if(!filled)fillForm(false);}
function fillForm(force){
  if(filled&&!force)return;
  const f=[['name','Nome','text'],['enabled','Automático','checkbox'],['dry','Regar abaixo de (%)'],['target','Meta (%)'],
  ['pulseMl','Volume por pulso (mL)'],['flow','Vazão bomba (mL/min)'],['soak','Espera após pulso (min)'],['maxPulses','Máx. pulsos/dia'],
  ['rawDry','Leitura seco (bruta)'],['rawWet','Leitura molhado (bruta)'],
  ['estDaily','Consumo estimado (mL/dia)'],['forceBroken','Sensor danificado (forçar modo reserva)','checkbox']];
  let h='<tr><th></th>'+S.pots.map((p,i)=>`<th>Vaso ${i+1}</th>`).join('')+'</tr>';
  f.forEach(([k,l,t])=>{h+=`<tr><td>${l}</td>`+S.pots.map((p,i)=>{
    const n=`p${i}_${k}`;
    if(t=='checkbox')return `<td><input type="checkbox" name="${n}" value="1" ${p[k]?'checked':''}></td>`;
    return `<td><input type="${t||'number'}" name="${n}" value="${p[k]}" ${t?'maxlength="23"':''}></td>`;}).join('')+'</tr>';});
  $('cfgt').innerHTML=h; $('useRes').checked=!!S.useReservoir; $('readMode').checked=!!S.readMode; $('qs').value=S.quietStart; $('qe').value=S.quietEnd;
  $('rl').value=S.water.capacity; $('wa').value=S.water.alertPct; $('rh').value=S.reportHour; filled=true;}
function refill(full){let p={};if(!full){const l=prompt('Quantos litros há no reservatório agora?');if(l===null)return;p.liters=l;}api('/api/refill',p);}
async function saveCfg(e){e.preventDefault();
  const fd=new URLSearchParams(new FormData($('cfg')));
  const r=await fetch('/api/settings',{method:'POST',body:fd}); alert(r.ok?'Salvo!':await r.text()); filled=false; refresh();}
function toggleAuto(){api('/api/auto',{on:S.auto?0:1});}
async function refresh(){try{const r=await fetch('/api/status');S=await r.json();render();}catch(e){$('info').textContent='Sem conexão com a placa…';}}
refresh(); setInterval(refresh,3000);
</script></body></html>)rawliteral";
