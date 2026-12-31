// ===================================================================================================================
// The moderators' page (2.4.0): who moderates today, who is cursed or silenced, what was done lately, and the book of curses.
// obMods: {on, divine, prince, log [{ago, god, who, what, why}], silent, cursed, book} (src/Moderators.cpp).
// ===================================================================================================================
S.mods = null; let modGod = '';
window.obMods = guard('obMods', a => { S.mods = parse(a); changed('mods'); });
window.obTold = guard('obTold', a => { const t = (parse(a) || {}).text; if (t) told(t); });
function told(text) { const d = document.createElement('div'); d.className = 'told'; d.textContent = text; document.body.appendChild(d); setTimeout(() => d.remove(), 5200); }
const curseLine = c => c ? `<div class="cu-line" title="${esc(c.what + '. For: ' + c.why)}">${OcCurse.icon}${esc(OcCurse.text(c))}</div>` : '';
function pageMods() {
  const M = S.mods;
  OcCurse.style();
  if (!M) return `<div class="md"><div class="mdin">${empty('Asking the gods...')}</div></div>`;
  if (!M.on) return `<div class="md"><div class="mdin"><h1>The moderators</h1><p>The gods look the other way: moderation is switched off (the menu: World chat > The moderators).</p></div></div>`;
  const when = d => d <= 0 ? 'today' : d === 1 ? 'yesterday' : d + ' days ago';
  const duty = (n, k, w) => `<div class="mdduty" data-key="mhost:${esc(n || k)}" ${goP(n)}>${av(n, 84)}<div><small>${k} hosting today</small><b>${nt(n)}</b>${w ? `<p class="mdsay">\u201C${esc(w)}\u201D</p>` : ''}</div></div>`;
  const gods = [...new Set(M.book.map(c => c.god))], kinds = { Chat: '\uD83D\uDCAC', Page: '\uD83D\uDCD6', Looks: '\uD83D\uDC41', Sound: '\uD83D\uDD14', Body: '\uD83E\uDD38', Animal: '\uD83D\uDC14' };
  const book = M.book.filter(c => !modGod || c.god === modGod);
  return `<div class="md"><div class="mdin"><h1>The moderators</h1>
    <p>Every Divine and Daedric Prince is a moderator with full moderator rights whenever active in World chat. Each day, two of them — a Divine and a Daedric Prince — serve as <b>Today\u2019s Hosts</b>, on duty with the message of the day and hosting quests and challenges (see <a class="lxl" data-go="lex:hosts">hosts</a>). A warning comes first, then a curse for a day, and three hours of silence for whoever still goes on. Quarrels are allowed: see the <a class="lxl" data-go="lex:rules">rules of conduct</a>. An apology in World shortens a curse, or ends it.</p>
    <div class="mdduties">${duty(M.divine, 'The Divine', (M.motd || {}).divine)}${duty(M.prince, 'The Prince', (M.motd || {}).prince)}</div>
    <h2>Cursed now</h2>${M.cursed.length ? `<div class="mdnow">${M.cursed.map(c => `<div class="mdc" ${goP(c.who)}>${av(c.who, 48)}<div><b>${esc(c.who)}</b><span>${esc(c.name)} <small>by ${esc(c.god)}, ${c.left > 1 ? c.left + ' hours' : 'an hour'} to go</small></span><p>${esc(c.what)}.</p><small>For: ${esc(c.why)}</small></div></div>`).join('')}</div>` : '<p class="mdnone">Nobody. Give it a day.</p>'}
    ${M.silent.length ? `<h2>Silenced</h2><p>${M.silent.map(s => `${esc(personOf(s.who).name)}, ${plural(s.hours, 'hour')}`).join('; ')}</p>` : ''}
    <h2>Lately</h2>${M.log.length ? `<div class="mdlog">${M.log.slice(0, 40).map(e => `<div><small>${when(e.ago)}</small><b ${goP(e.god)}>${esc(e.god)}</b><span class="v v-${esc(e.what.split(':')[0])}">${esc({ nothing: 'found nothing in it', 'taken back': 'looked again and took it back', stands: 'looked again: it stands' }[e.what] || e.what)}</span><span><b ${goP(e.who)}>${esc(e.who)}</b> ${esc(e.why)}</span></div>`).join('')}</div>` : '<p class="mdnone">Nobody has been told off yet.</p>'}
    <h2>The book of curses <small>${M.book.length} of them</small></h2>
    <div class="mdgods"><button class="${modGod ? '' : 'on'}" data-act="modgod" data-g="">All</button>${gods.map(g => `<button class="${modGod === g ? 'on' : ''}" data-act="modgod" data-g="${esc(g)}">${esc(g)}</button>`).join('')}</div>
    <div class="mdbook">${book.map(c => `<div class="mdcurse"><i title="${esc(c.kind)}">${kinds[c.kind] || ''}</i><div><b>${esc(c.name)}</b><small>${esc(c.god)} \u00b7 ${esc(c.kind)}</small><p>${esc(c.what)}.</p>${c.worse ? `<p class="w">Again: ${esc(c.worse)}.</p>` : ''}</div></div>`).join('')}</div>
  </div></div>`;
}
