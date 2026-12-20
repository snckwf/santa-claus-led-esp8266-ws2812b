/*
  Babbo Natale luminoso 50 cm - pagina web di controllo (ultima modifica 20/12/2026)
  Servita dall'ESP8266 su http://<IP>/ e http://babbo-natale.local/
  Pagina unica, nessuna risorsa esterna (funziona anche senza internet).
  Usa: GET /api/stato (ogni 2 s) e POST /api/set (JSON con i campi da cambiare).
*/
#pragma once
#include <pgmspace.h>

static const char PAGINA_HTML[] PROGMEM = R"rawliteral(<!DOCTYPE html>
<html lang="it">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<meta name="theme-color" content="#14321f">
<title>Babbo Natale</title>
<style>
:root{--rosso:#b3202a;--rosso2:#8e1720;--verde:#14321f;--verde2:#1d4a2e;--bianco:#fbf8f3;--grigio:#6b6b6b;--bordo:#e4ddd2}
*{box-sizing:border-box}
body{margin:0;font-family:system-ui,-apple-system,"Segoe UI",Roboto,sans-serif;background:var(--verde);color:#222;
 -webkit-tap-highlight-color:transparent}
header{background:var(--rosso);color:#fff;padding:14px 16px 18px;text-align:center;position:relative}
header::after{content:"";position:absolute;left:0;right:0;bottom:-8px;height:16px;
 background:radial-gradient(circle at 8px 0,#fff 7px,transparent 7.5px) 0 0/16px 16px repeat-x}
h1{margin:0;font-size:1.45rem;letter-spacing:.5px}
.sotto{font-size:.85rem;opacity:.9;margin-top:2px}
main{max-width:520px;margin:0 auto;padding:22px 12px 24px}
.card{background:var(--bianco);border-radius:14px;padding:14px 16px;margin-bottom:12px;box-shadow:0 2px 6px rgba(0,0,0,.25)}
.card h2{margin:0 0 10px;font-size:.8rem;text-transform:uppercase;letter-spacing:1px;color:var(--verde2)}
.riga{display:flex;align-items:center;justify-content:space-between;gap:12px;min-height:44px}
.riga+.riga{border-top:1px solid var(--bordo)}
.riga label{font-size:1rem}
.grande{font-size:1.15rem;font-weight:600}
/* interruttore */
.sw{position:relative;width:56px;height:32px;flex:none}
.sw input{opacity:0;width:0;height:0}
.sw span{position:absolute;inset:0;background:#c9c2b6;border-radius:32px;transition:.2s;cursor:pointer}
.sw span::before{content:"";position:absolute;width:26px;height:26px;left:3px;top:3px;background:#fff;border-radius:50%;
 transition:.2s;box-shadow:0 1px 3px rgba(0,0,0,.3)}
.sw input:checked+span{background:var(--rosso)}
.sw input:checked+span::before{transform:translateX(24px)}
.sw.verde input:checked+span{background:var(--verde2)}
input[type=color]{width:64px;height:40px;border:2px solid var(--bordo);border-radius:10px;padding:2px;background:#fff;cursor:pointer}
input[type=range]{width:100%;accent-color:var(--rosso);height:32px}
select{font-size:1rem;padding:8px 10px;border-radius:10px;border:2px solid var(--bordo);background:#fff;min-width:190px}
.val{font-variant-numeric:tabular-nums;font-weight:600;min-width:56px;text-align:right}
.nota{font-size:.78rem;color:var(--grigio);margin-top:2px}
.info{display:grid;grid-template-columns:auto 1fr;gap:6px 14px;font-size:.92rem}
.info div:nth-child(odd){color:var(--grigio)}
.info div:nth-child(even){font-variant-numeric:tabular-nums;text-align:right}
.ok{color:#1f7a3a;font-weight:600}.ko{color:var(--rosso);font-weight:600}
#conn{position:fixed;left:50%;bottom:12px;transform:translateX(-50%);background:var(--rosso2);color:#fff;padding:8px 14px;
 border-radius:20px;font-size:.85rem;display:none;box-shadow:0 2px 8px rgba(0,0,0,.4)}
footer{text-align:center;color:#cfe0d3;font-size:.75rem;padding:4px 0 20px}
</style>
</head>
<body>
<header>
 <h1>Babbo Natale</h1>
 <div class="sotto">Luci di controllo &middot; <span id="host">babbo-natale</span></div>
</header>
<main>
 <div class="card">
  <div class="riga"><span class="grande">In corso</span><span class="grande" id="corrente">--</span></div>
  <div class="nota" id="ciclonota">Sempre acceso</div>
 </div>

 <div class="card">
  <h2>Luce</h2>
  <div class="riga"><label for="colore">Colore</label><input type="color" id="colore" value="#ff2814"></div>
  <div class="riga" style="flex-wrap:wrap">
   <label for="lum">Luminosit&agrave;</label><span class="val" id="lumv">-- %</span>
   <input type="range" id="lum" min="1" max="100" step="1" value="100">
   <div class="nota" id="limite">100 % = 80 % del bianco pieno (limite di corrente)</div>
  </div>
  <div class="riga"><label for="effetto">Effetto</label><select id="effetto"></select></div>
 </div>

 <div class="card">
  <h2>Zone</h2>
  <div id="zone"></div>
 </div>

 <div class="card">
  <h2>Stato</h2>
  <div class="info">
   <div>Home Assistant (MQTT)</div><div id="mqtt">--</div>
   <div>Segnale WiFi</div><div id="rssi">--</div>
   <div>Acceso da</div><div id="uptime">--</div>
   <div>Indirizzo IP</div><div id="ip">--</div>
   <div>Firmware</div><div id="ver">--</div>
  </div>
 </div>
</main>
<footer>Aggiornamento automatico ogni 2 s &middot; rete di casa, nessun login</footer>
<div id="conn">Babbo Natale non raggiungibile&hellip;</div>

<script>
const $=id=>document.getElementById(id);
const fermo={};              // controlli che l'utente sta toccando: il polling non li sovrascrive
let effettiPronti=false, zonePronte=false, ultimoInvio=0, timerInvio=null, daInviare={};

function tocca(id){fermo[id]=Date.now()+2500;}
function libero(id){return !fermo[id]||Date.now()>fermo[id];}

function durata(s){
 const g=Math.floor(s/86400),h=Math.floor(s%86400/3600),m=Math.floor(s%3600/60);
 return (g?g+' g ':'')+String(h).padStart(2,'0')+':'+String(m).padStart(2,'0')+':'+String(s%60).padStart(2,'0');
}
function segnale(r){
 const q=r>=-55?'ottimo':r>=-67?'buono':r>=-75?'discreto':'debole';
 return r+' dBm ('+q+')';
}

function aggiorna(s){
 $('conn').style.display='none';
 $('corrente').textContent=s.effetto;
 $('ciclonota').textContent=s.ciclo
  ?'Sempre acceso · Ciclo automatico: prossimo effetto tra '+s.prossimo_cambio_s+' s'
  :'Sempre acceso · effetto fisso (pulsante: effetto successivo)';
 if(libero('colore')) $('colore').value=s.colore;
 if(libero('lum')){ $('lum').value=s.luminosita; $('lumv').textContent=s.luminosita+' %'; }
 if(!effettiPronti){
  const sel=$('effetto'); sel.innerHTML='';
  s.effetti.forEach(e=>{const o=document.createElement('option');o.value=o.textContent=e;sel.appendChild(o);});
  effettiPronti=true;
 }
 if(libero('effetto')) $('effetto').value=s.modalita;
 if(!zonePronte){
  const box=$('zone'); box.innerHTML='';
  s.zone.forEach(z=>{
   const r=document.createElement('div'); r.className='riga';
   r.innerHTML='<label for="'+z.id+'">'+z.nome.replace('Zona ','').replace(/^./,c=>c.toUpperCase())+'</label>'+
    '<label class="sw verde"><input type="checkbox" id="'+z.id+'"><span></span></label>';
   box.appendChild(r);
   $(z.id).addEventListener('change',e=>{tocca(z.id);const zz={};zz[z.id]=e.target.checked;invia({zone:zz},true);});
  });
  zonePronte=true;
 }
 s.zone.forEach(z=>{ if(libero(z.id)) $(z.id).checked=z.on; });
 $('limite').textContent='100 % = '+s.limite+' % del bianco pieno (limite di corrente)';
 $('mqtt').innerHTML=s.mqtt?'<span class="ok">connesso</span>':'<span class="ko">non connesso</span>';
 $('rssi').textContent=segnale(s.rssi);
 $('uptime').textContent=durata(s.uptime);
 $('ip').textContent=s.ip;
 $('ver').textContent=s.versione;
 $('host').textContent=s.host+'.local';
}

async function leggi(){
 try{
  const r=await fetch('/api/stato',{cache:'no-store'});
  if(!r.ok) throw 0;
  aggiorna(await r.json());
 }catch(e){ $('conn').style.display='block'; }
}

// invio: i cambi continui (slider, colore) partono al massimo ogni 250 ms, l'ultimo sempre
function invia(campi,subito){
 Object.assign(daInviare,campi);
 const attesa=subito?0:Math.max(0,250-(Date.now()-ultimoInvio));
 clearTimeout(timerInvio);
 timerInvio=setTimeout(spedisci,attesa);
}
async function spedisci(){
 const corpo=daInviare; daInviare={}; ultimoInvio=Date.now();
 try{
  const r=await fetch('/api/set',{method:'POST',headers:{'Content-Type':'application/json'},body:JSON.stringify(corpo)});
  if(!r.ok) throw 0;
  aggiorna(await r.json());
 }catch(e){ $('conn').style.display='block'; }
}

$('colore').addEventListener('input',e=>{tocca('colore');invia({colore:e.target.value});});
$('colore').addEventListener('change',e=>{tocca('colore');invia({colore:e.target.value},true);});
$('lum').addEventListener('input',e=>{tocca('lum');$('lumv').textContent=e.target.value+' %';invia({luminosita:+e.target.value});});
$('lum').addEventListener('change',e=>{tocca('lum');invia({luminosita:+e.target.value},true);});
$('effetto').addEventListener('change',e=>{tocca('effetto');invia({effetto:e.target.value},true);});

leggi();
setInterval(()=>{ if(!document.hidden) leggi(); },2000);
document.addEventListener('visibilitychange',()=>{ if(!document.hidden) leggi(); });
</script>
</body>
</html>)rawliteral";
