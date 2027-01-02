// ===================================================================================================================
// Quests and challenges, and the Hall of Echoes (2.5.0). obGames: {on, quests [...], contests [...], favour [...], hall
// [entries, newest first]} (src/Contests.cpp, src/Hall.cpp); cbGames: {on, open, codes} for the links in chat.
// ===================================================================================================================
S.games = null; let hallQ = { m: '', w: '', host: '', who: '' };
window.obGames = guard('obGames', a => { S.games = parse(a); changed('games'); });
window.cbGames = guard('cbGames', a => { const d = parse(a) || {}; OcHall.set(d.codes); OcGames.set(d); changed('people'); });
OcGames.init(k => goTo('games:' + k), c => goTo('games:' + c.key));   // 2.8.0: the cards under the hosts' posts; an entry is written on the page
OcHall.init(n => goTo('hall:' + n), f => pic(f));
const MEDIUM = { words: '\u270D\uFE0F', caption: '\uD83D\uDDEF\uFE0F', meme: '\uD83C\uDFAD', selfie: '\uD83E\uDD33', photo: '\uD83D\uDCF7', short: '\uD83C\uDFAC' };
const M_NAME = { words: 'Words', caption: 'Captions', meme: 'Memes', selfie: 'Selfies', photo: 'Photos', short: 'Shorts' };
const hostHead = (g, what) => `<div class="gmh" ${goP(g.host)}>${av(g.host, 46)}<div><small>${what}${g.kind === 'dragon' ? ', by a dragon' : ''}</small><b>${esc(g.host)}</b></div></div>`;
const said = g => g.said ? `<blockquote>${esc(g.said)}</blockquote>` : '';
const prize = g => g.points ? `<span class="gmp">${FL_SPARK}${g.points.toLocaleString('en-GB')}</span><span class="gmp">+${g.renown} renown</span>` : '';
const upTo = s => s.replace(/^until /, 'Until ').replace(/^for /, 'For ');
const people = (l, n) => l.slice(0, n).map(w => `<a class="lk" ${goP(w)}>${esc(w)}</a>`).join(', ');

const EITHER_LBL = { crab_photos: 'mudcrab photo', crab_emojis: 'mudcrab emojis' };
function questCard(q) {
  const what = q.event ? 'A special event' : q.week ? 'Quest of the week' : 'Quest of the day', pct = q.n ? Math.min(100, Math.round(100 * q.have / q.n)) : 0;
  let mid = '';
  if (q.type === 'riddle') mid = `<p class="gmr">\u201C${esc(q.riddle || '')}\u201D</p>${q.over ? '' : enterForm(q.post, 'Your answer')}`;
  else if (q.type === 'guilds') mid = `<p class="gmv">${esc(q.sides[0])} <i>against</i> ${esc(q.sides[1])}${q.sum && q.sum.length ? `: ${q.sum[0]} to ${q.sum[1]}` : ''}</p>`;
  else if (q.type === 'all') mid = `<div class="gmbar${q.over ? ' full' : ''}"><i style="width:${Math.min(100, 100 * q.sum[0] / q.n)}%"></i><span>${q.sum[0].toLocaleString('en-GB')} of ${q.n.toLocaleString('en-GB')}, all together</span></div><small>${q.yours[0] ? 'You: ' + q.yours[0] + '. ' : ''}Everyone who had a hand in it is rewarded.</small>`;   // 2.8.0
  else if (q.type === 'all_either') {
    const s0 = (q.sum || [])[0] || 0, s1 = (q.sum || [])[1] || 0, m = +q.m || 1;
    const l1 = EITHER_LBL[q.stat1] || 'option A', l2 = EITHER_LBL[q.stat2] || 'option B';
    const y0 = (q.yours || [])[0] || 0, y1 = (q.yours || [])[1] || 0;
    mid = `<div class="gmbar${q.over ? ' full' : ''}"><i style="width:${Math.min(100, 100 * s0 / Math.max(1, q.n))}%"></i><span>${s0.toLocaleString('en-GB')} of ${q.n.toLocaleString('en-GB')} ${l1}</span></div>`
      + '<div class="gm-or">OR</div>'
      + `<div class="gmbar two${q.over ? ' full' : ''}"><i style="width:${Math.min(100, 100 * s1 / m)}%"></i><span>${s1.toLocaleString('en-GB')} of ${m.toLocaleString('en-GB')} ${l2}</span></div>`
      + `<small>${(y0 || y1) ? `You: ${y0} / ${y1}. ` : ''}Complete either goal, all of Skyrim together.</small>`;
  } else if (q.type === 'either') {
    const h1 = +q.have || 0, h2 = +q.have2 || 0, m = +q.m || 1;
    const l1 = EITHER_LBL[q.stat1] || 'option A', l2 = EITHER_LBL[q.stat2] || 'option B';
    mid = `<div class="gmbar${q.mine ? ' full' : ''}"><i style="width:${q.mine ? 100 : Math.min(100, Math.round(100 * h1 / Math.max(1, q.n)))}%"></i><span>${q.mine ? 'Done' : `${h1} of ${q.n} ${l1}`}</span></div>`
      + (q.mine ? '' : `<div class="gm-or">OR</div><div class="gmbar two"><i style="width:${Math.min(100, Math.round(100 * h2 / m))}%"></i><span>${h2} of ${m} ${l2}</span></div>`);
  } else if (q.type === 'rivals') mid = [[q.host, q.sum[0], q.n, q.yours[0], 0], [q.host2, q.sum[1], q.m, q.yours[1], 1]].map(([w, s, n, y, k]) => `<div class="gmbar${k ? ' two' : ''}"><i style="width:${Math.min(100, 100 * s / n)}%"></i><span>${esc(w)}: ${s.toLocaleString('en-GB')} of ${n.toLocaleString('en-GB')}${y ? ', ' + y + ' yours' : ''}</span></div>`).join('') + '<small>Whichever side is further along at the end wins.</small>';
  else if (q.type === 'hidden') mid = `<p class="gmv">Look for ${esc(q.whom)}${q.over ? '. Over.' : '. The hints come in World chat.'}</p>`;
  else if (q.type === 'most') mid = `<p>You: ${q.have}</p>${q.top.length ? `<ol class="gmt">${q.top.map(([w, n]) => `<li><a class="lk" ${goP(w)}>${esc(w)}</a><b>${n}</b></li>`).join('')}</ol>` : ''}`;
  else if (q.n && q.only !== 'npc') mid = `<div class="gmbar${q.mine ? ' full' : ''}"><i style="width:${q.mine ? 100 : pct}%"></i><span>${q.mine ? 'Done' : `${q.have} of ${q.n}`}</span></div>`;
  else if (q.only === 'npc') mid = '<small>Not one for you: only the people of the channel can do it.</small>';
  return `<section data-key="${esc(q.key || '')}" data-ctx-name="${esc(q.name || '')}" data-ctx-host="${esc(q.host || '')}" class="gm${q.week ? ' week' : ''}${q.event ? ' event' : ''}${q.over ? ' over' : ''}">${hostHead(q, what)}<h3>${esc(q.name)}</h3><p class="gmw">${esc(q.what.charAt(0).toUpperCase() + q.what.slice(1))}.</p>${said(q)}${mid}
    <footer>${prize(q)}<span class="gmu">${q.over ? 'Over' : esc(upTo(q.until))}</span></footer>${q.count ? `<div class="gmd">${q.type === 'race' || !q.type || q.type === 'either' ? 'Done by' : 'Won by'} ${people(q.done, 6)}${q.count > 6 ? ` and ${q.count - 6} more` : ''}</div>` : ''}</section>`;
}
const enterForm = (post, hint) => post ? `<form class="gme" data-form="comment" data-id="${post}"><input name="t" maxlength="400" placeholder="${hint}" aria-label="${hint}"><button>Send</button></form>` : '';
function contestCard(c) {
  const what = c.event ? 'A special event: the crowd decides' : c.week ? 'Challenge of the week' : 'Challenge of the day', me = c.entries.some(e => e.you), pics = c.medium === 'meme' || c.medium === 'selfie' || c.medium === 'photo';
  const how = c.judging ? `<p class="gmv">${esc(c.host)} is choosing\u2026</p>` : c.medium === 'short' ? '<small>Every short put on SkyTube until then takes part.</small>'
    : pics ? `<button class="gmb" data-act="answerpost" data-id="${c.post}">${me ? 'Send another picture' : 'Enter with a picture'}</button><small>It opens the chatbox on their post: the camera, or a meme from the Memes tab.</small>` : enterForm(c.post, me ? 'A better one? It replaces yours' : 'Your entry');
  const entry = e => `<div class="gmen${e.you ? ' me' : ''}">${av(e.who, 34)}<div><b ${goP(e.who)}>${esc(e.who)}</b>${e.pic ? `<img src="${picS(e.pic)}" alt="" loading="lazy" data-act="bigpic" data-f="${esc(e.pic)}" data-n="${esc(e.who)}">` : ''}${e.cap ? `<p>\u201C${esc(e.cap)}\u201D</p>` : ''}${e.text ? `<p${e.id ? ` class="lk" data-go="short:${esc(e.id)}"` : ''}>${textHtml(e.text)}</p>` : ''}<small>\uD83D\uDC4D ${e.likes} \u00b7 \uD83D\uDC4E ${e.dislikes}${e.hype ? ' \u00b7 \uD83D\uDD25 ' + e.hype : ''}</small></div></div>`;
  return `<section data-key="${esc(c.key || '')}" data-ctx-name="${esc(c.name || '')}" data-ctx-host="${esc(c.host || '')}" class="gm con${c.week ? ' week' : ''}${c.event ? ' event' : ''}">${hostHead(c, what)}<h3>${MEDIUM[c.medium] || ''} ${esc(c.name)}${c.theme ? ` <em>${esc(c.theme)}</em>` : ''}</h3><p class="gmw">${esc(c.what.charAt(0).toUpperCase() + c.what.slice(1))}.${c.judge ? ` <span>What counts: ${esc(c.judge)}.</span>` : ''}</p>${said(c)}
    ${c.pic ? `<img class="gmpic" src="${picS(c.pic)}" alt="">` : ''}${how}<footer>${prize(c)}<span class="gmu">${esc(upTo(c.until))}</span></footer>
    ${c.entries.length ? `<h4>${plural(c.entries.length, 'entry', 'entries')} <small>the best liked first</small></h4><div class="gmes">${c.entries.map(entry).join('')}</div>` : '<p class="mdnone">Nobody has sent anything in yet.</p>'}</section>`;
}
function pageGames() {
  const G = S.games;
  if (!G) return `<div class="gms"><div class="gmin">${empty('Asking the gods...')}</div></div>`;
  if (!G.on) return '<div class="gms"><div class="gmin"><h1>Quests and challenges</h1><p>Nothing is asked of anyone: they are switched off (the menu: World chat > Quests and challenges).</p></div></div>';
  const open = G.quests.filter(q => !q.over), over = G.quests.filter(q => q.over && (q.event || q.week)).slice(0, 3), last = G.hall.slice(0, 4);
  const day = open.filter(q => !q.week && !q.event), wk = open.filter(q => q.week), ev = open.filter(q => q.event), cs = G.contests;
  const fav = G.favour.filter(f => f.champion || f.you).sort((a, b) => b.you - a.you || !!b.champion - !!a.champion);
  return `<div class="gms"><div class="gmin"><header><h1>Quests and challenges</h1><button class="gmb" data-go="tab:hall">The Hall of Echoes</button></header>
    <p>The gods, the Princes and what dragons are left set the people of Skyrim something to do. A quest pays everyone who does it; a challenge has one winner, whom its host chooses among the best liked. <a class="lxl" data-go="lex:quests">How it works</a></p>
    ${!open.length && !cs.length ? empty('Nothing yet. The day\u2019s quest comes in the morning.') : ''}
    ${ev.concat(cs.filter(c => c.event)).length ? `<h2>Out of the ordinary</h2><div class="gmg">${ev.map(questCard).join('')}${cs.filter(c => c.event).map(contestCard).join('')}</div>` : ''}
    ${day.length || cs.some(c => !c.week && !c.event) ? `<h2>Today</h2><div class="gmg">${day.map(questCard).join('')}${cs.filter(c => !c.week && !c.event).map(contestCard).join('')}</div>` : ''}
    ${wk.length || cs.some(c => c.week) ? `<h2>This week</h2><div class="gmg">${wk.map(questCard).join('')}${cs.filter(c => c.week).map(contestCard).join('')}</div>` : ''}
    ${(G.idle || []).length ? `<p class="gmidle">${G.idle.map(x => `<a class="lk" ${goP(x.host)}>${esc(x.host)}</a> was to set a ${x.quest ? 'quest' : 'challenge'} ${x.week ? 'this week' : 'today'} and ${x.sulks ? 'is sulking' : 'could not be bothered'}.`).join(' ')}</p>` : ''}
    ${last.length ? `<h2>Last winners</h2><div class="hlg">${last.map(hallCard).join('')}</div>` : ''}
    ${over.length ? `<h2>Just over</h2><div class="gmg">${over.map(questCard).join('')}</div>` : ''}
    ${fav.length ? `<h2>In their favour <small>winning and finishing for the same host counts; the most favoured is their champion</small></h2><div class="gmf">${fav.map(f => `<div ${goP(f.host)}>${av(f.host, 34)}<div><b>${esc(f.host)}</b><small>${f.champion ? 'Champion: ' + esc(f.champion) : 'No champion yet'}${f.you ? ' \u00b7 you: ' + f.you : ''}</small></div></div>`).join('')}</div>` : ''}
  </div></div>`;
}

// ---- the Hall of Echoes -----------------------------------------------------------------------------------------------
const hallText = w => w.cap ? '\u201C' + w.cap + '\u201D' : w.text ? '\u201C' + w.text + '\u201D' : '';
const hallDay = e => { const d = Math.floor((S.games.now || 0)) - Math.floor(e.at); return d <= 0 ? 'today' : d === 1 ? 'yesterday' : d + ' days ago'; };
function hallCard(e) {
  const w = e.winner;
  return `<div class="hl${w.pic ? ' pic' : ''}" data-go="hall:${e.n}">${w.pic ? `<img src="${picS(w.pic)}" alt="" loading="lazy">` : `<div class="hlq">${esc(hallText(w).slice(0, 160))}</div>`}<div class="hlt"><b>H${e.n} \u00b7 ${esc(w.who)}</b><span>${esc(e.name)}${e.theme ? ': ' + esc(e.theme) : ''}</span><small>${esc(e.host)} \u00b7 ${hallDay(e)}${(e.comments || []).length ? ' \u00b7 ' + plural(e.comments.length, 'comment') : ''}</small></div></div>`;
}
function hallStandings(all) {
  const wins = {}, robbed = {};
  all.forEach(e => { wins[e.winner.who] = (wins[e.winner.who] || 0) + 1; if (e.robbed) robbed[e.robbed] = (robbed[e.robbed] || 0) + 1; });
  const top = o => Object.keys(o).sort((a, b) => o[b] - o[a]).slice(0, 5), list = (o, h) => top(o).length ? `<h3>${h}</h3>${top(o).map(w => `<div class="hls"><a class="lk" ${goP(w)}>${esc(w)}</a><b>${o[w]}</b></div>`).join('')}` : '';
  return list(wins, 'Most wins') + list(robbed, 'Robbed <small>the crowd\u2019s favourite, and it lost</small>');
}
function pageHall(r) {
  const G = S.games;
  if (!G) return `<div class="hall"><div class="gmin">${empty('Lighting the torches...')}</div></div>`;
  const all = G.hall, one = r.v ? all.find(e => String(e.n) === String(r.v)) : null;
  if (one) {
    const w = one.winner, L = one.later || {}, i = all.indexOf(one), img = x => x.pic ? `<img class="hlbig" src="${picS(x.pic)}" alt="${esc(x.shows || '')}" data-act="bigpic" data-f="${esc(x.pic)}" data-n="${esc(x.who)}">` : '';
    return `<div class="hall"><div class="gmin"><header><button class="gmb" data-go="tab:hall">All winners</button><span class="hln">${all[i + 1] ? `<button class="gmb" data-go="hall:${all[i + 1].n}">\u2039 H${all[i + 1].n}</button>` : ''}${all[i - 1] ? `<button class="gmb" data-go="hall:${all[i - 1].n}">H${all[i - 1].n} \u203A</button>` : ''}</span></header>
      <div class="hlone"><main><h1>H${one.n} \u00b7 ${esc(one.name)}${one.theme ? ` <em>${esc(one.theme)}</em>` : ''}</h1><p class="hlm">${one.week ? 'Challenge of the week' : one.event ? 'Special event' : 'Challenge of the day'}, ${hallDay(one)}, ${plural(one.count, 'entry', 'entries')}</p>
        ${img(w)}<div class="hlw">${av(w.who, 52)}<div><b ${goP(w.who)}>${esc(w.who)}</b>${hallText(w) ? `<p class="hlx">${esc(w.cap ? '\u201C' + w.cap + '\u201D' : w.text)}</p>` : ''}${w.cap && w.text ? `<p>${textHtml(w.text)}</p>` : ''}${w.id ? `<a class="lk" data-go="short:${esc(w.id)}">Watch it</a>` : ''}<small>\uD83D\uDC4D ${w.likes} \u00b7 \uD83D\uDC4E ${w.dislikes} \u00b7 \uD83D\uDD25 ${w.hype} at the end</small></div></div>
        <div class="hlv">${av(one.host, 44)}<div><b ${goP(one.host)}>${esc(one.host)}</b><p>${esc(one.why || 'No reason was given.')}</p>${w.said && w.said !== one.why ? `<p><i>To ${esc(w.who)}:</i> ${esc(w.said)}</p>` : ''}${one.robbed ? `<small>The crowd had liked ${esc(one.robbed)}\u2019s better.</small>` : ''}</div></div>
        <div class="hla"><button class="gmb${one.vote > 0 ? ' on' : ''}" data-act="hallvote" data-n="${one.n}" data-v="1">\uD83D\uDC4D ${L.likes || 0}</button><button class="gmb${one.vote < 0 ? ' on' : ''}" data-act="hallvote" data-n="${one.n}" data-v="-1">\uD83D\uDC4E ${L.dislikes || 0}</button><small>since</small><button class="gmb" data-act="hallshare" data-n="${one.n}">Share in World chat</button></div>
        <h2>${plural((one.comments || []).length, 'comment')}</h2>${(one.comments || []).map(c => `<div class="cmt">${av(c.who, 34)}<div><b ${goP(c.who)}>${esc(c.who)}</b><span>${textHtml(c.text)}</span></div></div>`).join('')}
        <form class="gme" data-form="hallsay" data-n="${one.n}"><input name="t" maxlength="400" placeholder="Say something about it" aria-label="Say something about it"><button>Send</button></form></main>
      <aside>${one.others.length ? `<h2>It beat</h2>${one.others.map(o => `<div class="hlo">${img(o)}<b ${goP(o.who)}>${esc(o.who)}</b>${hallText(o) ? `<p>${esc(hallText(o))}</p>` : ''}<small>\uD83D\uDC4D ${o.likes} \u00b7 \uD83D\uDC4E ${o.dislikes} \u00b7 \uD83D\uDD25 ${o.hype}</small>${o.said ? `<p class="hlsaid">${esc(one.host)}: \u201C${esc(o.said)}\u201D</p>` : ''}</div>`).join('')}` : ''}</aside></div></div></div>`;
  }
  const hosts = [...new Set(all.map(e => e.host))].sort(), ms = [...new Set(all.map(e => e.medium))], whos = [...new Set(all.map(e => e.winner.who))].sort();
  const list = all.filter(e => (!hallQ.m || e.medium === hallQ.m) && (!hallQ.w || (hallQ.w === 'week') === !!e.week) && (!hallQ.host || e.host === hallQ.host) && (!hallQ.who || e.winner.who === hallQ.who));
  const chip = (k, v, label) => `<button class="${hallQ[k] === v ? 'on' : ''}" data-act="hallf" data-k="${k}" data-v="${esc(v)}">${label}</button>`;
  const pick = (k, label, opts) => `<select data-hallf="${k}" aria-label="${label}"><option value="">${label}</option>${opts.map(o => `<option${hallQ[k] === o ? ' selected' : ''}>${esc(o)}</option>`).join('')}</select>`;
  return `<div class="hall"><div class="gmin"><header><h1>The Hall of Echoes</h1><button class="gmb" data-go="tab:games">What is on now</button></header><p>Whoever won, with what, and what was said of it. Write a code such as H${all.length ? all[0].n : 12} in World chat, and everyone knows which one you mean.</p>
    ${all.length ? `<div class="hlf">${chip('m', '', 'All')}${ms.map(m => chip('m', m, `${MEDIUM[m] || ''} ${M_NAME[m] || m}`)).join('')}<i></i>${chip('w', '', 'Day and week')}${chip('w', 'day', 'Of the day')}${chip('w', 'week', 'Of the week')}<i></i>${pick('host', 'Any host', hosts)}${pick('who', 'Any winner', whos)}</div>
    <div class="hlwrap"><div class="hlg">${list.map(hallCard).join('') || empty('None like that.')}</div><aside>${hallStandings(all)}</aside></div>` : empty('Empty, for now. The first winner will hang here.')}</div></div>`;
}
// the front page: what is asked now and who moderates today, right under its head (2.6.0 / 2.9.3: full per-type progress & details matching Quests page)
const kindOf = x => x.event ? 'Special event' : x.week ? 'This week' : 'Today';
function askCard({ x, k }) {
  const n = +x.n || 0, doneMine = k === 'quest' && !!x.mine;
  let mid = '', footRow = '';
  if (k === 'quest') {
    if (x.type === 'rivals') {
      mid = [[x.host, (x.sum || [])[0] || 0, n || 1, (x.yours || [])[0] || 0, 0], [x.host2, (x.sum || [])[1] || 0, +x.m || 1, (x.yours || [])[1] || 0, 1]]
        .map(([w, s, t, y, idx]) => `<div class="gmbar${idx ? ' two' : ''}"><i style="width:${Math.min(100, Math.round(100 * s / t))}%"></i><span>${esc(w)}: ${Number(s).toLocaleString('en-GB')} of ${Number(t).toLocaleString('en-GB')}${y ? ', ' + y + ' yours' : ''}</span></div>`).join('')
        + '<small class="asknote">Whichever side is further along at the end wins.</small>';
    } else if (x.type === 'all') {
      const sum0 = (x.sum || [])[0] || 0, y0 = (x.yours || [])[0] || 0;
      mid = `<div class="gmbar${x.over ? ' full' : ''}"><i style="width:${n ? Math.min(100, Math.round(100 * sum0 / n)) : 0}%"></i><span>${Number(sum0).toLocaleString('en-GB')} of ${n.toLocaleString('en-GB')}, all together</span></div>`
        + `<small class="asknote">${y0 ? 'You: ' + y0 + '. ' : ''}Everyone who had a hand in it is rewarded.</small>`;
    } else if (x.type === 'all_either') {
      const s0 = (x.sum || [])[0] || 0, s1 = (x.sum || [])[1] || 0, m = +x.m || 1;
      const l1 = EITHER_LBL[x.stat1] || 'option A', l2 = EITHER_LBL[x.stat2] || 'option B';
      mid = `<div class="gmbar${x.over ? ' full' : ''}"><i style="width:${Math.min(100, Math.round(100 * s0 / Math.max(1, n)))}%"></i><span>${Number(s0).toLocaleString('en-GB')} of ${n.toLocaleString('en-GB')} ${l1}</span></div>`
        + '<div class="gm-or">OR</div>'
        + `<div class="gmbar two${x.over ? ' full' : ''}"><i style="width:${Math.min(100, Math.round(100 * s1 / m))}%"></i><span>${Number(s1).toLocaleString('en-GB')} of ${m.toLocaleString('en-GB')} ${l2}</span></div>`;
    } else if (x.type === 'either') {
      const h1 = +x.have || 0, h2 = +x.have2 || 0, m = +x.m || 1;
      const l1 = EITHER_LBL[x.stat1] || 'option A', l2 = EITHER_LBL[x.stat2] || 'option B';
      mid = `<div class="gmbar${doneMine ? ' full' : ''}"><i style="width:${doneMine ? 100 : Math.min(100, Math.round(100 * h1 / Math.max(1, n)))}%"></i><span>${doneMine ? 'Done' : `${h1} of ${n} ${l1}`}</span></div>`
        + (doneMine ? '' : `<div class="gm-or">OR</div><div class="gmbar two"><i style="width:${Math.min(100, Math.round(100 * h2 / m))}%"></i><span>${h2} of ${m} ${l2}</span></div>`);
    } else if (x.type === 'guilds') {
      const sides = x.sides || ['', ''], sum = x.sum || [];
      mid = `<div class="askmeta"><b>${esc(sides[0])}</b> <i>vs</i> <b>${esc(sides[1])}</b>${sum.length ? `: ${sum[0]} \u2013 ${sum[1]}` : ''}</div>`;
    } else if (x.type === 'most') {
      const top3 = (x.top || []).slice(0, 3);
      mid = `<div class="askmeta">You: <b>${x.have || 0}</b>${top3.length ? ' \u00b7 Top: ' + top3.map(([w, c]) => `${esc(w)} (${c})`).join(', ') : ''}</div>`;
    } else if (x.type === 'riddle') {
      mid = `<small class="asknote">${x.over ? 'Riddle solved.' : 'Open Quests to submit your answer.'}</small>`;
    } else if (x.type === 'hidden') {
      mid = `<div class="askmeta">Look for <b>${esc(x.whom || '')}</b>${x.over ? ' \u00b7 Over' : ' \u00b7 hints in World chat'}</div>`;
    } else if (x.only === 'npc') {
      mid = '<small class="asknote">NPC-only quest: only people of the channel can complete it.</small>';
    } else if (doneMine || n >= 1) {
      const pct = doneMine ? 100 : Math.min(100, Math.round((+x.have || 0) / n * 100));
      mid = `<div class="gmbar${doneMine ? ' full' : ''}"><i style="width:${pct}%"></i><span>${doneMine ? 'Done' : `${x.have || 0} of ${n}`}</span></div>`;
    }
    if ((x.done || []).length) {
      footRow = `<div class="ld">${x.done.slice(0, 5).map(w => av(w, 26)).join('')}<span>${plural(x.count || x.done.length, 'person', 'people')} did it</span></div>`;
    }
  } else {
    const entries = x.entries || [], me = entries.find(e => e.you), lead = entries.length ? entries[0] : null;
    if (x.pic) mid += `<img class="askpic" src="${picS(x.pic)}" alt="">`;
    if (x.judging) mid += `<div class="askpill judge">${esc(x.host)} is judging\u2026</div>`;
    else if (me) mid += `<div class="askpill entered">\u2713 You entered (\uD83D\uDC4D ${me.likes || 0}${me.hype ? ' \u00b7 \uD83D\uDD25 ' + me.hype : ''})</div>`;
    else mid += `<small class="asknote">${x.medium === 'short' ? 'Every SkyTube short uploaded counts.' : 'Not entered yet \u2014 click to enter.'}</small>`;
    footRow = lead
      ? `<div class="ld">${av(lead.who, 26)}<span>${nt(lead.who, { badge: false })} leads (\uD83D\uDC4D ${lead.likes || 0}), ${plural(entries.length, 'entry', 'entries')}</span></div>`
      : '<small class="asknote">No entries yet.</small>';
  }
  return `<article class="ask${x.event ? ' ev' : x.week ? ' wk' : ''}" data-key="ask:${esc(x.key || x.name || '')}" data-ctx-name="${esc(x.name || '')}" data-ctx-host="${esc(x.host || '')}" role="button" data-go="games:${esc(x.key || '')}">
    <div class="ah">${av(x.host, 64)}<div><span class="k">${k === 'challenge' && MEDIUM[x.medium] ? MEDIUM[x.medium] + ' ' : ''}${kindOf(x)} \u00b7 ${k}</span><h3>${esc(x.name)}${x.theme ? `: <em>${esc(x.theme)}</em>` : ''}</h3><span class="by">hosted by ${nt(x.host)}</span></div></div>
    ${x.said ? `<blockquote>\u201C${esc(x.said)}\u201D</blockquote>` : ''}<p>${esc(x.riddle || x.what || '')}</p>
    ${mid}${footRow}
    <footer><span>${esc(upTo(x.until))}</span><b>+${x.points || 0} points${x.renown ? `, +${x.renown} renown` : ''}</b></footer></article>`;
}
function todayBox() {
  const G = S.games, M = S.mods, q = G && G.on ? G.quests.filter(x => !x.over) : [], c = G && G.on ? G.contests : [];
  const list = q.map(x => ({ x, k: 'quest' })).concat(c.map(x => ({ x, k: 'challenge' }))).sort((a, b) => (!!b.x.event - !!a.x.event) || (!!a.x.week - !!b.x.week)).slice(0, 9);
  const duty = (n, k, words) => `<article class="god" data-key="host:${esc(n || k)}" ${goP(n)}>${av(n, 92)}<div><span class="k">${k} hosting today</span><h3>${nt(n)}</h3>${words ? `<blockquote>\u201C${esc(words)}\u201D</blockquote>` : ''}</div></article>`;
  const D = M && M.motd || {};
  return `<div class="today">
    <section class="tdm"><header><h2>Today\u2019s Hosts${M && M.motd ? ' <small>and their message of the day</small>' : ''}</h2><button data-go="tab:mods">The moderators\u2019 page</button></header>
      ${M && M.on ? `<div class="gods">${duty(M.divine, 'The Divine', D.divine)}${duty(M.prince, 'The Prince', D.prince)}</div>${M.cursed.length ? `<div class="ld">${M.cursed.slice(0, 6).map(x => `<span ${goP(x.who)}>${av(x.who, 30)}</span>`).join('')}<span>${plural(M.cursed.length, 'person', 'people')} cursed now: ${M.cursed.slice(0, 3).map(x => `<b>${esc(x.who)}</b> (${esc(x.name)})`).join(', ')}</span></div>` : ''}` : `<p>${M ? 'Switched off (the menu: World chat > Activity).' : 'Asking the gods...'}</p>`}</section>
    <section><header><h2>Quests and challenges</h2><button data-go="tab:games">See all of them</button></header>
      ${list.length ? `<div class="asks">${list.map(askCard).join('')}</div>` : `<p>${!G ? 'Asking the gods...' : !G.on ? 'Switched off (the menu: World chat > Quests).' : 'Nothing is asked just now. The day\u2019s quest comes in the morning.'}</p>`}</section></div>`;
}
// ...and the latest winners
function gamesBox() {
  const G = S.games, h = G && G.on ? G.hall.slice(0, 3) : [];
  return h.length ? `<section class="mod"><div class="mh"><h2 style="margin:0">Last winners <small>of the challenges</small></h2><button class="open" data-go="tab:hall">The Hall of Echoes</button></div><div class="hlg">${h.map(hallCard).join('')}</div></section>` : '';
}
