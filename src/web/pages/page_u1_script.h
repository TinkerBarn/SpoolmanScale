#pragma once

static const char U1_JS[] PROGMEM = R"JS(
(() => {
  'use strict';
  const by = id => document.getElementById('u1-' + id);
  const t = JSON.parse(by('labels').textContent);
  const el = (tag, cls, value) => {
    const node = document.createElement(tag);
    if (cls) node.className = cls;
    if (value) node.textContent = value;
    return node;
  };
  const pageSize = 6;
  let spools = [], matches = [], page = 0, selected = null, head = null;
  let status = {}, pollBusy = false, sending = false, loadSerial = 0;
  let settingsLoaded = false, pending = null, assignSerial = 0;
  const checked = response => {
    if (!response.ok) throw Error(String(response.status));
    return response;
  };
  const post = (url, data) => fetch('/api/u1/' + url, {
    method:'POST', headers:{'Content-Type':'application/json'}, body:JSON.stringify(data)
  }).then(checked).catch(error => { throw error; });
  const swatch = (value, reel) => {
    const dot = el('span', reel ? 'swatch reel' : 'swatch');
    dot.setAttribute('aria-hidden', 'true');
    const color = String(value || '').replace(/^#/, '');
    if (/^[0-9a-f]{6}([0-9a-f]{2})?$/i.test(color)) dot.style.setProperty('--fil','#' + color);
    return dot;
  };
  const number = new Intl.NumberFormat(document.documentElement.lang || undefined,{maximumFractionDigits:0});
  const grams = value => Number.isFinite(value)
    ? number.format(value) + ' g'
    : t.unknown;
  const summary = spool => ['#' + spool.id, spool.vendor, spool.name, spool.material].filter(Boolean).join(' · ');
  function updateChoice() {
    const target = by('chosen');
    target.replaceChildren();
    if (selected) target.append(swatch(selected.color, false), document.createTextNode(summary(selected) + ' · ' + grams(selected.remaining_weight)));
    if (!selected) target.append(document.createTextNode(t.pick));
    if (head !== null) target.append(document.createTextNode(' → ' + t.channel + ' ' + (head + 1)));
    by('assign').disabled = !selected || head === null || !status.configured || !status.valid ||
      status.state === 'printing' || sending || status.assignment === 1;
  }
  function makeHead(channel) {
    const index = channel.channel;
    const button = el('button','headcard');
    button.type = 'button';
    button.setAttribute('aria-pressed',String(head === index));
    const top = el('span','dock');
    const icon = el('span','nozzle');
    icon.setAttribute('aria-hidden','true');
    top.append(el('span','headno',t.channel + ' ' + (index + 1)),icon);
    const line = el('span','line');
    const known = status.configured && status.valid;
    const material = known ? (channel.loaded ? channel.material || t.loaded : t.empty) : t.unknown;
    line.append(swatch(known && channel.loaded ? channel.color : '',false),el('span','primary',material));
    const variant = channel.variant === 'NONE' ? '' : channel.variant;
    button.append(top,line,el('span','secondary',known && channel.loaded ? [channel.vendor,variant].filter(Boolean).join(' · ') : ''));
    if (known && channel.spool_id) {
      button.append(el('span','net',t.remaining + ': ' + grams(channel.remaining_weight)));
    }
    button.addEventListener('click',() => {
      head = index;
      for (const [i,b] of Array.from(by('heads').children).entries()) b.setAttribute('aria-pressed',String(i === head));
      updateChoice();
    });
    return button;
  }
  let drawn = '';
  function drawStatus() {
    const known = status.configured && status.valid, idle = known && status.state !== 'printing';
    const badge = by('status');
    badge.className = 'badge' + (idle ? ' ready' : known ? ' locked' : '');
    badge.textContent = status.configured === false ? t.off : !known ? t.offline :
      idle ? t.ready : status.state === 'printing' ? t.printing : status.state === 'unknown' ? t.unknown : status.state;
    const channels = Array.from({length:4},(_,i) => (status.channels || [])[i] || {channel:i});
    const signature = JSON.stringify([known,channels]);
    if (drawn !== signature) {
      const focused = Array.from(by('heads').children).indexOf(document.activeElement);
      by('heads').replaceChildren(...channels.map(makeHead));
      if (focused >= 0) by('heads').children[focused].focus({preventScroll:true});
      drawn = signature;
    }
    by('lock').textContent = status.configured && !idle ? t.locked : '';
    updateChoice();
  }
  function result(code) {
    if (code === 1) return t.busy;
    if (code === 200) return t.done;
    if (code === 201) return t.resent;
    if (code === -6) return t.rejected;
    if (code === -11) return t.inventoryMismatch;
    if (code === -10) return t.sensor;
    if (code === -9) return '';
    if (code === -1) return t.offline;
    if (code === -4) return t.spoolUnavailable;
    if (code === -5) return t.locked;
    if (code === -7 || code === -8) return t.readback;
    return code ? t.fail + ' (' + code + ')' : '';
  }
  async function poll() {
    if (pollBusy || sending) return;
    pollBusy = true;
    const serial = assignSerial;
    try {
      const next = await fetch('/api/u1/state',{cache:'no-store'}).then(checked).then(r => r.json()).catch(e => {throw e;});
      if (serial !== assignSerial) return;
      status = next;
      if (status.assignment === -9) {
        const request = pending;
        pending = null;
        if (request && status.assignment_spool === request.spool_id &&
            status.assignment_channel === request.channel &&
            confirm(t.overwrite + '\n' + t.channel + ' ' + (request.channel+1) + ' · #' + request.spool_id)) {
          queueAssignment(Object.assign(request,{confirmation:status.confirmation}));
        } else {
          by('result').textContent = '';
        }
      } else if (status.assignment && status.assignment !== 1) {
        pending = null;
        by('result').textContent = result(status.assignment);
      }
    } catch { status = {configured:status.configured,valid:false}; }
    finally {pollBusy = false;drawStatus();}
  }
  function makeSpool(spool) {
    const button = el('button','spool');
    button.type = 'button';
    button.setAttribute('aria-pressed',String(selected && selected.id === spool.id || false));
    const words = el('span','words');
    words.append(el('strong','named',spool.name || spool.material || '#' + spool.id),
      el('span','sub named',[spool.vendor,spool.material].filter(Boolean).join(' · ')));
    button.title = summary(spool);
    const stock = el('span','stock');
    const amount = el('strong','net',grams(spool.remaining_weight));
    amount.title = t.remaining;
    stock.append(amount,el('span','id','#' + spool.id));
    button.append(swatch(spool.color,true),words,stock);
    button.addEventListener('click',() => {
      selected = spool;
      for (const b of by('list').children) b.setAttribute('aria-pressed',String(b === button));
      updateChoice();
    });
    return button;
  }
  function drawPage() {
    const pages = Math.ceil(matches.length/pageSize);
    by('list').replaceChildren(...matches.slice(page*pageSize,(page+1)*pageSize).map(makeSpool));
    by('list-msg').textContent = matches.length ? '' : t.emptyList;
    by('count').textContent = t.count.replace('%d',String(matches.length));
    by('pages').hidden = pages <= 1;
    by('prev').disabled = page === 0;
    by('next').disabled = page+1 >= pages;
    by('page').textContent = (page+1) + ' / ' + pages;
  }
  const fold = word => String(word || '').toLocaleLowerCase().normalize('NFD').replace(/[\u0300-\u036f]/g,'');
  function filter() {
    const tokens = fold(by('search').value).split(/\s+/).filter(Boolean);
    matches = spools.filter(s => (!by('vendor').value || s.vendor === by('vendor').value) &&
      (!by('material').value || s.material === by('material').value) &&
      tokens.every(term => s.search.includes(term)));
    page = 0;
    drawPage();
  }
  function facet(key) {
    const field = by(key), old = field.value;
    const names = [...new Set(spools.map(s => s[key]).filter(Boolean))].sort((a,b) => a.localeCompare(b));
    field.replaceChildren(new Option(t.all,''),...names.map(n => new Option(n,n)));
    if (names.includes(old)) field.value = old;
  }
  function loadSpools(attempt, serial) {
    fetch('/api/u1/spools',{cache:'no-store'}).then(checked).then(r => {
      if (serial !== loadSerial) return null;
      if (r.status !== 202) return r.json();
      if (attempt >= 45) throw Error('timeout');
      setTimeout(() => loadSpools(attempt+1,serial),700);
      return null;
    }).then(list => {
      if (!list || serial !== loadSerial) return;
      spools = list.map(s => Object.assign(s,{search:fold(summary(s))}));
      selected = selected && spools.find(s => s.id === selected.id) || null;
      facet('vendor');facet('material');filter();updateChoice();
    }).catch(() => {
      if (serial !== loadSerial) return;
      by('list-msg').textContent = t.inventoryError;
      by('retry').hidden = false;
    });
  }
  function reload() {
    by('retry').hidden = true;
    by('list-msg').textContent = t.loading;
    loadSpools(0,++loadSerial);
  }
  by('prev').addEventListener('click',() => {if (page > 0) {page--;drawPage();}});
  by('next').addEventListener('click',() => {if ((page+1)*pageSize < matches.length) {page++;drawPage();}});
  by('search').addEventListener('input',filter);
  for (const key of ['vendor','material']) by(key).addEventListener('change',filter);
  by('retry').addEventListener('click',reload);
  by('assign').addEventListener('click',() => {
    if (by('assign').disabled) return;
    queueAssignment({spool_id:selected.id,channel:head});
  });
  function queueAssignment(request) {
    assignSerial++;
    sending = true;updateChoice();
    by('result').textContent = t.busy;
    post('assign',request).then(() => {pending=request;status.assignment=1;})
      .catch(() => {pending=null;by('result').textContent=t.fail;})
      .finally(() => {sending=false;updateChoice();poll();});
  }
  const refreshHost = () => {by('host').required = by('on').checked;};
  by('on').addEventListener('change',refreshHost);
  fetch('/api/u1/settings',{cache:'no-store'}).then(checked).then(r=>r.json()).then(data => {
    by('on').checked=data.enabled;by('host').value=data.host || '';by('port').value=data.port || 7125;
    by('settings').open=!data.enabled || !data.host;refreshHost();settingsLoaded=true;by('save').disabled=false;
  }).catch(() => {by('settings').open=true;by('msg').textContent=t.settingsRead;});
  by('form').addEventListener('submit',event => {
    event.preventDefault();
    if (!settingsLoaded) return;
    by('save').disabled=true;
    const data={enabled:by('on').checked,host:by('host').value.trim(),port:Number(by('port').value)};
    post('settings',data).then(() => {
      by('msg').textContent=t.saved;status={configured:data.enabled,valid:false};drawStatus();poll();
    }).catch(()=>{by('msg').textContent=t.settingsWrite;}).finally(()=>{by('save').disabled=false;});
  });
  reload();poll();setInterval(poll,3000);
})();
)JS";

