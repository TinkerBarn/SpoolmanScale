#pragma once

// Served from flash independently of the page, just like /app.css.
static const char U1_CSS[] PROGMEM = R"CSS(
.u1{display:grid;gap:14px;min-width:0}
.u1 [hidden]{display:none!important}
.u1 .card{min-width:0}
.u1 .deck{padding:0;overflow:hidden}
.u1 .mast{display:flex;align-items:center;justify-content:space-between;gap:12px;padding:20px 20px 16px;
  background:linear-gradient(110deg,var(--accent-dim),var(--surface) 72%);border-bottom:1px solid var(--line-soft)}
.u1 .mast h2,.u1 .section-title{color:var(--ink);font:650 21px/1.2 var(--sans);text-transform:none;letter-spacing:-.025em;margin:0}
.u1 .kicker{display:block;color:var(--ink-soft);font:600 11px/1.4 var(--mono);letter-spacing:.06em;margin-bottom:4px}
.u1 .badge{display:inline-flex;align-items:center;gap:7px;max-width:48%;border:1px solid var(--line);border-radius:24px;
  padding:6px 10px;color:var(--ink-2);background:var(--surface);font-size:12px}
.u1 .badge:before{content:'';flex:none;width:7px;height:7px;border-radius:50%;background:var(--ink-soft)}
.u1 .badge.ready:before{background:var(--accent)}
.u1 .badge.locked:before{background:var(--warn)}
.u1 .heads{display:grid;grid-template-columns:repeat(4,minmax(0,1fr));gap:9px;padding:14px}
.u1 button{touch-action:manipulation}
.u1 .headcard,.u1 .spool{font:inherit;text-transform:none;letter-spacing:normal;color:var(--ink);
  background:var(--surface-2);border:1px solid var(--line);box-shadow:none;text-align:left}
.u1 .headcard{padding:12px;min-width:0;border-radius:12px;display:grid;gap:4px;position:relative;cursor:pointer}
.u1 .headcard[aria-pressed=true],.u1 .spool[aria-pressed=true]{border-color:var(--accent);box-shadow:inset 0 0 0 1px var(--accent)}
.u1 .headcard:hover,.u1 .spool:hover{border-color:var(--accent-line);background:var(--quiet-hover)}
.u1 .headcard:focus-visible,.u1 .spool:focus-visible{outline:2px solid var(--accent);outline-offset:2px}
.u1 .dock{display:flex;align-items:flex-start;justify-content:space-between;gap:4px}
.u1 .headno{font:650 13px/1.3 var(--mono);color:var(--ink-2)}
.u1 .nozzle{display:block;position:relative;width:28px;height:29px;margin:0 2px 3px 0;color:var(--ink-soft);
  background:repeating-linear-gradient(to bottom,currentColor 0 2px,transparent 2px 5px) center 7px/19px 14px no-repeat}
.u1 .nozzle:before,.u1 .nozzle:after{content:'';display:block;position:absolute;left:50%;transform:translateX(-50%)}
.u1 .nozzle:before{top:0;width:8px;height:7px;background:currentColor;border-radius:2px 2px 0 0}
.u1 .nozzle:after{top:22px;border-width:7px 6px 0;border-style:solid;border-color:currentColor transparent transparent}
.u1 .headcard[aria-pressed=true] .nozzle{color:var(--accent)}
.u1 .line{display:flex;align-items:center;gap:7px;min-width:0}
.u1 .primary,.u1 .secondary,.u1 .named{white-space:nowrap;overflow:hidden;text-overflow:ellipsis}
.u1 .primary{font-weight:650;font-size:15px}
.u1 .secondary,.u1 .sub{font-size:12px;color:var(--ink-soft)}
.u1 .secondary{min-height:1.35em}
.u1 .swatch{flex:none;display:inline-block;width:13px;height:13px;border-radius:50%;border:1px solid var(--ink-soft);
  background:linear-gradient(var(--fil,transparent),var(--fil,transparent)),repeating-linear-gradient(135deg,var(--surface) 0 3px,var(--line) 3px 5px)}
.u1 .library{padding:18px 20px}
.u1 .library header,.u1 .pages,.u1 .commit,.u1 .settingsbar{display:flex;align-items:center;justify-content:space-between;gap:12px}
.u1 .library header{margin-bottom:14px}
.u1 .count{font:500 12px var(--mono);color:var(--ink-soft)}
.u1 .filters,.u1 .network{display:grid;grid-template-columns:2fr 1fr 1fr;gap:10px}
.u1 .filters label,.u1 .network label{display:grid;gap:4px;min-width:0;font-size:12px;color:var(--ink-2)}
.u1 input[type=search]{appearance:none;background:var(--ground);border:1px solid var(--line);border-radius:9px;color:var(--ink);font:14px var(--sans);padding:9px 12px}
.u1 input:not([type=checkbox]),.u1 select{min-width:0;width:100%;margin:0}
.u1 .inventory{display:grid;grid-template-columns:repeat(2,minmax(0,1fr));gap:7px;margin:12px 0}
.u1 .spool{min-height:48px;display:flex;align-items:center;gap:10px;padding:7px 10px;border-radius:9px;min-width:0}
.u1 .reel{position:relative;width:28px;height:28px;border:1px solid var(--ink-soft)}
.u1 .reel:after{content:'';position:absolute;inset:30%;border-radius:50%;border:1px solid var(--ink-soft);background:var(--surface)}
.u1 .words{min-width:0;display:grid;gap:2px}
.u1 .id{margin-left:auto;white-space:nowrap;font:11px var(--mono);color:var(--ink-soft)}
.u1 .pages{justify-content:flex-end;color:var(--ink-soft);font:12px var(--mono)}
.u1 .pages button{min-width:42px}
.u1 .commit{margin-top:14px;border-top:1px solid var(--line-soft);padding-top:14px;flex-wrap:wrap}
.u1 .chosen{display:flex;align-items:center;gap:8px;min-width:0;color:var(--ink-2);font-size:13px;overflow-wrap:anywhere}
.u1 .notice:not(:empty){display:block;margin:10px 0 0;color:var(--ink-2);font-size:13px}
.u1 summary{cursor:pointer;color:var(--ink);font-weight:600}
.u1 .network{grid-template-columns:3fr 1fr;margin:12px 0}
.u1 .help{color:var(--ink-soft);margin:12px 0;font-size:13px}
@media(max-width:620px){.u1 .heads,.u1 .filters{grid-template-columns:repeat(2,minmax(0,1fr))}.u1 .filters label:first-child{grid-column:span 2}
  .u1 .headcard{padding:10px}.u1 .mast,.u1 .library{padding:14px}.u1 .heads{padding:10px}.u1 .inventory{grid-template-columns:1fr}}
@media(max-width:380px){.u1 .badge{font-size:11px;max-width:45%}.u1 .mast h2{font-size:18px}.u1 .commit button{width:100%}}
 .u1 .net{color:var(--ink);font-variant-numeric:tabular-nums;white-space:nowrap}
 .u1 .stock{display:flex;flex-direction:column;align-items:flex-end;margin-left:auto;gap:.22rem}
 )CSS";

