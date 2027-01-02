// ===================================================================================================================
// The moderators' page (2.4.0) & The Resolution Center (2.9.0):
//   - http://skyrim.net/moderators : Today's Hosts, active curses & sanctions, recent rulings, and the Book of Curses
//   - http://skyrim.net/cases      : Full Resolution Center (Docket, File a Report / Dispute, Active Sanctions)
//   - http://skyrim.net/cases/<id> : Live Case Room (private participant session, witnesses, settlements, appeals)
// ===================================================================================================================
S.mods = null; S.cases = null;
let modGod = '';
let rcTab = 'docket';      // docket | file | sanctions
let rcFilter = 'all';      // all | mine | active | resolved
let rcPrefill = '';        // accused pre-selected when opened from SkyBook Profile
let rcAppealOpen = 0;      // case id with inline appeal box open

window.obMods = guard('obMods', a => { S.mods = parse(a); changed('mods'); });
window.obCases = guard('obCases', a => { S.cases = parse(a); changed('cases'); });
window.obCaseOpened = guard('obCaseOpened', a => {
  const d = parse(a) || {};
  if (d.id) { rcTab = 'docket'; openSite('cases', { p: 'cases', id: +d.id }); }
});
window.obTold = guard('obTold', a => { const t = (parse(a) || {}).text; if (t) told(t); });
function told(text) { const d = document.createElement('div'); d.className = 'told'; d.textContent = text; document.body.appendChild(d); setTimeout(() => d.remove(), 5200); }
const curseLine = c => c ? `<div class="cu-line" title="${esc(c.what + '. For: ' + c.why)}">${OcCurse.icon}${esc(OcCurse.text(c))}</div>` : '';

const RC_CATS = [
  ['dispute', 'Two-Party Dispute'],
  ['scam', 'Trade Fraud / Scam / Broken Deal'],
  ['cruelty', 'Targeted Harassment / Cruelty'],
  ['nude_nc', 'Non-Consensual Nude Image'],
  ['doxxing', 'Doxxing / Leaked Whereabouts'],
  ['offtopic', 'Channel Abuse / Fake LFM Job'],
  ['impersonation', 'Faction / Guild Impersonation'],
  ['contest', 'Challenge / Contest Dispute'],
  ['wall_abuse', 'SkyBook Wall Abuse'],
  ['report', 'General Misconduct Report']
];
const RC_GODS = [
  'Akatosh', 'Arkay', 'Dibella', 'Julianos', 'Kynareth', 'Mara', 'Stendarr', 'Talos', 'Zenithar',
  'Azura', 'Boethiah', 'Clavicus Vile', 'Hermaeus Mora', 'Hircine', 'Jyggalag', 'Malacath',
  'Mehrunes Dagon', 'Mephala', 'Meridia', 'Molag Bal', 'Namira', 'Nocturnal', 'Peryite', 'Sanguine', 'Sheogorath', 'Vaermina'
];

function rcWhen(d) { return d <= 0 ? 'today' : d === 1 ? 'yesterday' : d + ' days ago'; }
function rcSanctionClass(s) {
  const l = lower(s || '');
  if (l.startsWith('curse')) return 'v-curse';
  if (l.startsWith('silence')) return 'v-silence';
  if (l.startsWith('fine')) return 'v-fine';
  if (l.startsWith('restrict')) return 'v-restrict';
  if (l.startsWith('renown')) return 'v-renown';
  if (l.startsWith('probation')) return 'v-probation';
  if (l.startsWith('truce') || l.startsWith('binding') || l.startsWith('mediated')) return 'v-truce';
  if (l.startsWith('apology') || l.startsWith('dismiss') || l.startsWith('nothing') || l.startsWith('verdict lifted') || l.startsWith('taken back')) return 'v-nothing';
  if (l.startsWith('redact') || l.startsWith('post redacted') || l.startsWith('image removed')) return 'v-redact';
  return 'v-warning';
}

function sanctionsHtml(SANC) {
  if (!SANC) return '<p class="mdnone">Loading active sanctions...</p>';
  const cur = SANC.cursed || [], sil = SANC.silent || [], res = SANC.restricted || [],
        pro = SANC.probation || [], apo = SANC.apologies || [], tru = SANC.truces || [];
  let out = `<h3>Cursed now <small>${cur.length}</small></h3>`;
  out += cur.length
    ? `<div class="mdnow">${cur.map(c => `<div class="mdc" ${goP(c.who)}>${av(c.who, 48)}<div><b>${esc(c.who)}</b><span>${esc(c.name)} <small>by ${esc(c.god)}, ${c.left > 1 ? c.left + ' hours' : 'an hour'} to go</small></span><p>${esc(c.what)}.</p><small>For: ${esc(c.why)}</small></div></div>`).join('')}</div>`
    : '<p class="mdnone">Nobody is cursed right now.</p>';
  if (sil.length) {
    out += `<h3>Silenced <small>${sil.length}</small></h3><div class="rc-pills">${sil.map(s => `<span class="rc-pill v-silence" ${goP(s.who)}><b>${esc(personOf(s.who).name)}</b> \u00b7 ${plural(s.hours, 'hour')}</span>`).join('')}</div>`;
  }
  if (res.length) {
    out += `<h3>Channel &amp; Media Restrictions <small>${res.length}</small></h3><div class="rc-pills">${res.map(r => `<span class="rc-pill v-restrict" ${goP(r.who)}><b>${esc(personOf(r.who).name)}</b> \u00b7 barred from ${esc(r.scope)} (${plural(r.hours, 'hour')}, by ${esc(r.god)})</span>`).join('')}</div>`;
  }
  if (pro.length) {
    out += `<h3>Moderator Probation <small>${pro.length}</small></h3><div class="rc-pills">${pro.map(p => `<span class="rc-pill v-probation" ${goP(p.who)}><b>${esc(personOf(p.who).name)}</b> \u00b7 ${plural(p.hours, 'hour')} remaining (${esc(p.god)})</span>`).join('')}</div>`;
  }
  if (apo.length) {
    out += `<h3>Ordered Public Apologies <small>${apo.length}</small></h3><div class="rc-pills">${apo.map(a => `<span class="rc-pill v-warning" ${goP(a.who)}><b>${esc(a.who)}</b>${a.to ? ' \u2192 ' + esc(a.to) : ''} (${esc(a.god)}, ${plural(a.hours, 'hour')} left)</span>`).join('')}</div>`;
  }
  if (tru.length) {
    out += `<h3>Binding Truces <small>${tru.length}</small></h3><div class="rc-pills">${tru.map(t => `<span class="rc-pill v-truce"><b>${esc(t.a)}</b> \u2194 <b>${esc(t.b)}</b> (${esc(t.god)}, ${plural(t.hours, 'hour')})</span>`).join('')}</div>`;
  }
  if (!cur.length && !sil.length && !res.length && !pro.length && !apo.length && !tru.length) {
    out += '<p class="mdnone">The province is unusually well-behaved right now.</p>';
  }
  return out;
}

function pageMods() {
  const M = S.mods;
  OcCurse.style();
  if (!M) return `<div class="md"><div class="mdin">${empty('Asking the gods...')}</div></div>`;
  if (!M.on) return `<div class="md"><div class="mdin"><h1>The moderators</h1><p>The gods look the other way: moderation is switched off (the menu: World chat &gt; The moderators).</p></div></div>`;
  const duty = (n, k, w) => `<div class="mdduty" data-key="mhost:${esc(n || k)}" ${goP(n)}>${av(n, 84)}<div><small>${k} hosting today</small><b>${nt(n)}</b>${w ? `<p class="mdsay">\u201C${esc(w)}\u201D</p>` : ''}</div></div>`;
  const gods = [...new Set(M.book.map(c => c.god))], kinds = { Chat: '\uD83D\uDCAC', Page: '\uD83D\uDCD6', Looks: '\uD83D\uDC41', Sound: '\uD83D\uDD14', Body: '\uD83E\uDD38', Animal: '\uD83D\uDC14' };
  const book = M.book.filter(c => !modGod || c.god === modGod);
  return `<div class="md"><div class="mdin">
    <div class="rc-hero">
      <div>
        <h1>The moderators</h1>
        <p>Every Divine and Daedric Prince holds moderator rights whenever active in World chat. Each day two serve as <b>Today\u2019s Hosts</b> (see <a class="lxl" data-go="lex:hosts">hosts</a> &amp; <a class="lxl" data-go="lex:rules">rules</a>). Beyond warnings, curses and silence, moderators can levy gold restitution fines, renown deductions, channel or media restrictions, ordered public apologies, post redactions, binding truces, and probation.</p>
      </div>
      <div class="rc-hero-act">
        <button class="rc-cta" data-go="tab:cases">\u2696 Open Resolution Center${M.activeCases ? ` <span class="rc-cnt">${M.activeCases}</span>` : ''}</button>
        <small>${M.activeCases || 0} active \u00b7 ${M.resolvedCases || 0} resolved</small>
      </div>
    </div>
    <div class="mdduties">${duty(M.divine, 'The Divine', (M.motd || {}).divine)}${duty(M.prince, 'The Prince', (M.motd || {}).prince)}</div>
    <h2>Active sanctions</h2>
    ${sanctionsHtml({ cursed: M.cursed, silent: M.silent, restricted: M.restricted, probation: M.probation, apologies: M.apologies, truces: M.truces })}
    <h2>Lately</h2>${M.log.length ? `<div class="mdlog">${M.log.slice(0, 40).map(e => `<div><small>${rcWhen(e.ago)}</small><b ${goP(e.god)}>${esc(e.god)}</b><span class="v ${rcSanctionClass(e.what)}">${esc({ nothing: 'found nothing in it', 'taken back': 'looked again and took it back', stands: 'looked again: it stands' }[e.what] || e.what)}</span><span><b ${goP(e.who)}>${esc(e.who)}</b> ${esc(e.why)}${e.caseId ? ` <a class="rc-link" data-go="case:${e.caseId}">Case #${e.caseId}</a>` : ''}</span></div>`).join('')}</div>` : '<p class="mdnone">Nobody has been told off yet.</p>'}
    <h2>The book of curses <small>${M.book.length} of them</small></h2>
    <div class="mdgods"><button class="${modGod ? '' : 'on'}" data-act="modgod" data-g="">All</button>${gods.map(g => `<button class="${modGod === g ? 'on' : ''}" data-act="modgod" data-g="${esc(g)}">${esc(g)}</button>`).join('')}</div>
    <div class="mdbook">${book.map(c => `<div class="mdcurse"><i title="${esc(c.kind)}">${kinds[c.kind] || ''}</i><div><b>${esc(c.name)}</b><small>${esc(c.god)} \u00b7 ${esc(c.kind)}</small><p>${esc(c.what)}.</p>${c.worse ? `<p class="w">Again: ${esc(c.worse)}.</p>` : ''}</div></div>`).join('')}</div>
  </div></div>`;
}

function pageCases(r) {
  const C = S.cases;
  OcCurse.style();
  if (!C) return `<div class="md rc"><div class="mdin">${empty('Opening the Resolution Center...')}</div></div>`;
  if (!C.on) return `<div class="md rc"><div class="mdin"><h1>\u2696 Resolution Center</h1><p>Moderation is currently switched off (SKSE Menu: World chat &gt; The moderators).</p></div></div>`;
  const allActive = C.active || [], allResolved = C.resolved || [];

  // ---- Specific Case Room view (http://skyrim.net/cases/<id>) -------------------------------------------------------
  if (r && r.id) {
    const cid = +r.id;
    const item = allActive.find(x => x.id === cid) || allResolved.find(x => x.id === cid);
    if (!item) {
      return `<div class="md rc"><div class="mdin"><button class="rc-back" data-go="case:0">\u2190 Back to Resolution Center</button><h1>Case #${cid} not found</h1><p class="mdnone">This case may have expired from the archive or belongs to another save.</p></div></div>`;
    }
    const shareUrl = 'http://skyrim.net/cases/' + item.id;
    if (item.sealed) {
      return `<div class="md rc"><div class="mdin">
        <div class="rc-toprow"><button class="rc-back" data-go="case:0">\u2190 Back to Resolution Center</button></div>
        <div class="rc-sealed-box">
          <div class="rc-lock">\uD83D\uDD12</div>
          <h1>Case #${item.id} \u00b7 Private Session in Progress</h1>
          <p>Presiding moderator: <b ${goP(item.god)}>${esc(item.god)}</b> \u00b7 ${item.membersCount || 2} participants in chamber.</p>
          <p class="mdnone">Only the presiding moderator and the summoned parties may view or speak inside an active Resolution Center room. Once a ruling is delivered, the public verdict summary will appear on the docket.</p>
        </div>
      </div></div>`;
    }
    const mortals = S.people.filter(p => p.group !== 'divine' && !isYou(p.name) && !(item.members || []).some(m => lower(m) === lower(p.name))).map(p => p.name).sort();
    const msgs = item.msgs || [];
    const roleTag = (role, who) => role === 'mod' ? 'MODERATOR' : role === 'witness' ? 'WITNESS' : role === 'accused' ? 'ACCUSED' : role === 'affected' ? 'COMPLAINANT' : (role === 'player' ? (who && lower(who) === lower(item.accused || '') ? 'ACCUSED' : who && lower(who) === lower(item.affected || '') ? 'COMPLAINANT' : 'PARTICIPANT') : '');
    const evList = item.evidence || [];
    const hasDocEv = evList.some(ev => ev.kind !== 'statement') || !!item.file || (item.lines && item.lines.length > 0);
    const evKindInfo = k => ({
      post: ['\uD83D\uDCAC', 'CHAT POST'],
      image: ['\uD83D\uDDBC\uFE0F', 'MEDIA'],
      trade: ['\uD83D\uDCB0', 'TRADE'],
      receipt: ['\uD83E\uDDFE', 'OFFICIAL RECEIPT'],
      transit: ['\uD83D\uDE9A', 'COURIER LOG'],
      doxx: ['\uD83D\uDCCD', 'DOXXING'],
      statement: ['\uD83D\uDCDD', 'STATEMENT']
    }[k] || ['\uD83D\uDCCE', 'EVIDENCE']);
    const evidenceHtml = evList.length
      ? `<div class="rc-evcards">${evList.map(ev => {
          const [ico, tag] = evKindInfo(ev.kind);
          return `<div class="rc-evcard k-${esc(ev.kind || 'post')}">
            <div class="rc-evh">
              <span class="rc-evkind">${ico} ${tag}</span>
              <b>${esc(ev.label || 'Evidence')}</b>
              ${ev.postId ? `<a class="rc-link" data-go="url:http://skyrim.net/skybook/post/${ev.postId}">Jump to Post #${ev.postId}</a>` : ''}
            </div>
            ${ev.file ? `<div class="rc-evpic" data-act="bigpic" data-f="${esc(ev.file)}" data-n="${esc(item.accused || '')}" data-d="${esc(ev.label || item.title || '')}"><img src="${picS(ev.file)}" alt="" onerror="this.style.opacity='.25'"><span>Click to inspect flagged picture${String(ev.file).startsWith('evidence/') ? '<small class="rc-evarch">Preserved in sealed case archive</small>' : ''}</span></div>` : ''}
            ${ev.text ? `<p>${esc(ev.text)}</p>` : ''}
          </div>`;
        }).join('')}</div>${!hasDocEv ? '<p class="mdnone rc-evnote">No documentary posts or media attached \u2014 based on complainant testimony.</p>' : ''}`
      : (item.file || (item.lines && item.lines.length)
        ? `${item.file ? `<div class="rc-evpic" data-act="bigpic" data-f="${esc(item.file)}" data-n="${esc(item.accused || '')}" data-d="${esc(item.title || '')}"><img src="${picS(item.file)}" alt=""><span>Click to inspect flagged picture</span></div>` : ''}
           ${(item.lines || []).length ? `<ul class="rc-evlist">${item.lines.map(l => `<li>${esc(l)}</li>`).join('')}</ul>` : ''}`
        : '<p class="mdnone">No documentary posts or media attached \u2014 based on complainant testimony.</p>');
    const updates = item.updates || [];
    const updKindLabel = k => ({ ruling: 'RULING', fulfillment: 'FULFILLED', appeal: 'APPEAL', witness: 'WITNESS', offer: 'OFFER' }[k] || 'UPDATE');
    const sancList = item.sanctions || [];
    return `<div class="md rc"><div class="mdin">
      <div class="rc-toprow">
        <button class="rc-back" data-go="case:0">\u2190 Back to Resolution Center</button>
        <button class="rc-btn" data-act="shareMenu" data-url="${esc(shareUrl)}" data-title="${esc('Case #' + item.id + ' \u00b7 ' + item.title)}" data-site="mods">\uD83D\uDD17 Share case</button>
      </div>
      <div class="rc-room-head">
        <div>
          <div class="rc-badges">
            <span class="rc-st ${item.status === 'open' ? 'open' : 'closed'}">${item.status === 'open' ? (item.inAppeal ? 'REOPENED \u00b7 APPEAL' : 'OPEN SESSION') : 'CLOSED'}</span>
            <span class="rc-cat">${esc(item.title)}</span>
            ${sancList.map(s => `<span class="rc-sanc ${rcSanctionClass(s)}">${esc(s)}</span>`).join('')}
            ${item.punishmentStatus ? `<span class="rc-pstat">${esc(item.punishmentStatus)}</span>` : ''}
          </div>
          <h1>Case #${item.id}: ${esc(item.accused || '')}${item.affected ? ' &amp; ' + esc(item.affected) : ''}</h1>
          <p class="rc-sub">${esc(item.deed || '')}</p>
        </div>
      </div>
      <div class="rc-room-grid">
        <div class="rc-main">
          ${(item.status === 'closed' || item.verdict || item.outcome) ? `<section class="rc-verdict-banner">
            <small>OFFICIAL RULING BY ${esc(item.god).toUpperCase()}</small>
            <div class="rc-ruling-grid">
              <div><span>Verdict / Outcome</span><b class="rc-outcome ${/guilty|upheld/i.test(item.outcome || '') ? 'guilty' : /dismiss|overturn/i.test(item.outcome || '') ? 'clear' : ''}">${esc(item.outcome || item.verdict || (item.status === 'open' ? 'Under review' : 'Ruled'))}</b>${item.liable ? `<em class="rc-party">Liable: <b>${esc(item.liable)}</b></em>` : ''}${item.winner ? `<em class="rc-party">Prevailing: <b>${esc(item.winner)}</b></em>` : ''}</div>
              <div><span>Punishment Imposed${item.liable ? ' on ' + esc(item.liable) : ''}</span><b>${sancList.length ? sancList.map(s => `<span class="rc-sanc ${rcSanctionClass(s)}">${esc(s)}</span>`).join(' ') : '<span class="mdnone">None</span>'}</b></div>
              <div><span>Compliance Status</span><b class="rc-pstat-val">${esc(item.punishmentStatus || (item.status === 'open' ? 'Session active' : 'Enforced'))}</b></div>
            </div>
            ${item.reason ? `<div class="rc-reason"><span>Finding / Reason:</span> ${esc(item.reason)}</div>` : (item.summary ? `<p>${esc(item.summary)}</p>` : '')}
          </section>` : ''}
          <section class="rc-box">
            <h3>Evidence <small>${evList.length ? plural(evList.length, 'item') : (item.file || (item.lines && item.lines.length) ? 'attached' : 'testimony only')}</small></h3>
            ${evidenceHtml}
          </section>
          ${updates.length ? `<section class="rc-box">
            <h3>Case Updates &amp; Timeline <small>${plural(updates.length, 'entry', 'entries')}</small></h3>
            <div class="rc-timeline">${updates.map(u => `<div class="rc-upd k-${esc(u.kind || 'ruling')}">
              <span class="rc-ukind">${updKindLabel(u.kind)}</span>
              <div><div class="rc-uhead"><b ${goP(u.by)}>${esc(u.by)}</b><small>${rcWhen(u.ago)}</small></div><p>${esc(u.text)}</p></div>
            </div>`).join('')}</div>
          </section>` : ''}
          <section class="rc-box">
            <h3>Session Transcript ${item.involvesPlayer ? '<small>private to participants</small>' : '<small>private room sealed</small>'}</h3>
            ${msgs.length ? `<div class="rc-log">${msgs.map(m => `<div class="rc-msg r-${esc(m.role || 'other')}">
              ${m.role === 'system' ? `<em>${esc(m.text)}</em>` : `${av(m.who, 34)}<div><div class="rc-mhead"><b ${goP(m.who)}>${esc(m.who)}</b>${roleTag(m.role, m.who) ? `<span class="rc-rtag">${roleTag(m.role, m.who)}</span>` : ''}</div><p>${esc(m.text)}</p></div>`}
            </div>`).join('')}</div>` : '<p class="mdnone">The private discussion between the moderator and the involved NPCs remains sealed. Only the public ruling and evidence record above are published.</p>'}
            ${item.canReply ? `<form class="rc-reply" data-form="caseSay" data-id="${item.id}">
              <input name="t" maxlength="400" placeholder="Speak to ${esc(item.god)} and the room..." autocomplete="off">
              <button type="submit" class="rc-cta">Send</button>
            </form>
            <div class="rc-actions">
              <button type="button" class="rc-btn" data-act="caseOffer" data-id="${item.id}" data-k="apology">\uD83E\uDD1D Offer Apology / Truce</button>
              ${item.canOffer ? `<button type="button" class="rc-btn" data-act="caseOffer" data-id="${item.id}" data-k="settle" data-g="100">\uD83D\uDCB0 Offer 100g Settlement</button>` : ''}
              ${item.canWitness && mortals.length ? `<form class="rc-witform" data-form="caseWitness" data-id="${item.id}">
                <select name="w"><option value="">Summon witness...</option>${mortals.slice(0, 120).map(n => `<option value="${esc(n)}">${esc(n)}</option>`).join('')}</select>
                <button type="submit" class="rc-btn">Summon</button>
              </form>` : ''}
            </div>` : ''}
            ${item.canAppeal ? `<div class="rc-appeal-wrap">
              ${rcAppealOpen === item.id ? `<form class="rc-appeal-form" data-form="caseAppeal" data-id="${item.id}">
                <input name="t" maxlength="240" placeholder="Explain why this ruling should be reconsidered..." autocomplete="off">
                <button type="submit" class="rc-cta">Submit Appeal</button>
                <button type="button" class="rc-btn" data-act="rcAppealToggle" data-id="0">Cancel</button>
              </form>` : `<button type="button" class="rc-btn" data-act="rcAppealToggle" data-id="${item.id}">\u2696 Appeal this verdict</button>`}
            </div>` : ''}
          </section>
        </div>
        <aside class="rc-side">
          <section class="rc-box">
            <h3>Presiding Moderator</h3>
            <div class="rc-person" ${goP(item.god)}>${av(item.god, 44)}<div><b>${nt(item.god)}</b><small>Divine / Daedric Keeper</small></div></div>
          </section>
          <section class="rc-box">
            <h3>Participants</h3>
            ${(item.members || []).map(m => {
              const role = lower(m) === lower(item.god) ? 'Presiding Moderator' : lower(m) === lower(item.accused || '') ? 'Accused' : (item.witnesses || []).some(w => lower(w) === lower(m)) ? 'Summoned Witness' : 'Affected / Complainant';
              return `<div class="rc-person" ${goP(m)}>${av(m, 34)}<div><b>${esc(m)}</b><small>${role}</small></div></div>`;
            }).join('')}
          </section>
          <section class="rc-box rc-guide">
            <h3>Sanctions Available</h3>
            <ul>
              <li><b>Warning</b> \u2014 formal notice on record</li>
              <li><b>Fine / Restitution</b> \u2014 25\u2013500g paid to victim</li>
              <li><b>Channel / Media Ban</b> \u2014 2\u201324h Trade, LFM, Recruit, or Picture suspension</li>
              <li><b>Renown Deduction</b> \u2014 strips Flare standing</li>
              <li><b>Ordered Apology</b> \u2014 public World apology required</li>
              <li><b>Post Redaction / Image Takedown</b> \u2014 scrubs offending content</li>
              <li><b>Binding Truce</b> \u2014 clears grudges &amp; enforces 12h peace</li>
              <li><b>Probation</b> \u2014 24h watchlist (harsher next ruling)</li>
              <li><b>Curse</b> \u2014 day-long divine/Daedric curse</li>
              <li><b>Silence</b> \u2014 3h World mute for repeat offenders</li>
            </ul>
          </section>
        </aside>
      </div>
    </div></div>`;
  }

  // ---- Main Resolution Center Docket / File / Sanctions View (http://skyrim.net/cases) -------------------------------
  const mortals = S.people.filter(p => p.group !== 'divine' && !isYou(p.name)).map(p => p.name).sort();
  const mineCount = allActive.filter(x => x.involvesPlayer).length + allResolved.filter(x => x.involvesPlayer).length;
  const matchFilter = x => rcFilter === 'all' || (rcFilter === 'mine' && x.involvesPlayer) || (rcFilter === 'active' && x.status === 'open') || (rcFilter === 'resolved' && x.status === 'closed');
  const shownActive = allActive.filter(matchFilter);
  const shownResolved = allResolved.filter(matchFilter);

  const cardActive = c => c.sealed
    ? `<div class="rc-card sealed" data-go="case:${c.id}">
        <div class="rc-c-top"><span class="rc-st open">\uD83D\uDD12 SEALED SESSION</span><small>Case #${c.id} \u00b7 ${rcWhen(c.openedAgo)}</small></div>
        <b>${esc(c.title)}</b>
        <p class="mdnone">Presiding: ${esc(c.god)} \u00b7 ${c.membersCount || 2} participants in private session.</p>
      </div>`
    : `<div class="rc-card mine" data-go="case:${c.id}">
        <div class="rc-c-top"><span class="rc-st open">OPEN \u00b7 YOUR CASE</span><small>Case #${c.id} \u00b7 ${rcWhen(c.openedAgo)}</small></div>
        <b>${esc(c.title)}: ${esc(c.accused || '')}</b>
        <p>${esc(c.deed || '')}</p>
        <div class="rc-c-foot"><span>${av(c.god, 22)} ${esc(c.god)} \u00b7 ${(c.msgs || []).length} messages</span><span class="rc-enter">Enter Room \u2192</span></div>
      </div>`;

  const cardResolved = c => `<div class="rc-card resolved" data-go="case:${c.id}">
    <div class="rc-c-top">
      <span class="rc-st closed">CLOSED</span>
      <span class="rc-sanc ${rcSanctionClass(c.verdict)}">${esc(c.verdict || 'ruled')}</span>
      ${c.punishmentStatus ? `<span class="rc-pstat">${esc(c.punishmentStatus)}</span>` : ''}
      <small>Case #${c.id} \u00b7 ${rcWhen(c.closedAgo)}</small>
    </div>
    <b>${esc(c.title)}${c.accused ? ' \u2014 ' + esc(c.accused) : ''}</b>
    <p>${esc(c.summary || c.deed || '')}</p>
    <div class="rc-c-foot"><span>${av(c.god, 22)} ${esc(c.god)}${(c.evidence || []).length ? ` \u00b7 ${plural(c.evidence.length, 'evidence')}` : ''}${(c.updates || []).length > 1 ? ` \u00b7 ${plural(c.updates.length, 'update')}` : ''}</span><span class="rc-enter">View Ruling \u2192</span></div>
  </div>`;

  let body = '';
  if (rcTab === 'file') {
    body = `<section class="rc-box rc-filebox">
      <h2>File a Report or Open a Dispute</h2>
      <p class="mdnone">Summon a moderator to hear your complaint privately with the other party. False or spiteful reports are judged too.</p>
      <form class="rc-form" data-form="caseFile">
        <label><span>Who is this about?</span>
          <select name="accused" required>
            <option value="">Select someone on the network...</option>
            ${mortals.map(n => `<option value="${esc(n)}"${lower(n) === lower(rcPrefill) ? ' selected' : ''}>${esc(n)}</option>`).join('')}
          </select>
        </label>
        <label><span>Dispute Category</span>
          <select name="category">
            ${RC_CATS.map(([k, lbl]) => `<option value="${k}">${esc(lbl)}</option>`).join('')}
          </select>
        </label>
        <label><span>Preferred Moderator <small>(optional)</small></span>
          <select name="god">
            <option value="">Auto (Today\u2019s Hosts: ${esc(C.divine)} / ${esc(C.prince)})</option>
            ${RC_GODS.map(g => `<option value="${esc(g)}">${esc(g)}</option>`).join('')}
          </select>
        </label>
        <label><span>What happened? <small>(statement &amp; evidence)</small></span>
          <textarea name="why" rows="4" maxlength="320" placeholder="Describe the scam, harassment, non-consensual picture, broken deal, or dispute clearly..." required></textarea>
        </label>
        <div class="rc-fbtns">
          <button type="submit" class="rc-cta">\u2696 Open Case in Resolution Center</button>
          <button type="button" class="rc-btn" data-act="rcTab" data-t="docket">Cancel</button>
        </div>
      </form>
    </section>`;
  } else if (rcTab === 'sanctions') {
    body = `<section class="rc-box"><h2>Active Province-Wide Sanctions</h2>${sanctionsHtml(C.sanctions)}</section>`;
  } else {
    body = `<div class="rc-filters">
      ${[['all', `All (${allActive.length + allResolved.length})`], ['mine', `Your Cases (${mineCount})`], ['active', `Active (${allActive.length})`], ['resolved', `Resolved (${allResolved.length})`]].map(([k, lbl]) =>
        `<button class="${rcFilter === k ? 'on' : ''}" data-act="rcFilter" data-f="${k}">${lbl}</button>`
      ).join('')}
    </div>
    ${rcFilter !== 'resolved' ? `<h2>Active Sessions <small>${shownActive.length}</small></h2>${shownActive.length ? `<div class="rc-grid">${shownActive.map(cardActive).join('')}</div>` : '<p class="mdnone">No active sessions right now. Open a dispute above or wait for the next case.</p>'}` : ''}
    ${rcFilter !== 'active' ? `<h2>Resolved Docket <small>${shownResolved.length}</small></h2>${shownResolved.length ? `<div class="rc-grid">${shownResolved.map(cardResolved).join('')}</div>` : '<p class="mdnone">No resolved cases archived yet.</p>'}` : ''}`;
  }

  return `<div class="md rc"><div class="mdin">
    <div class="rc-hero">
      <div>
        <h1>\u2696 Resolution Center</h1>
        <p>The province\u2019s moderation tribunal on Skyrim.net. Report misconduct, open two-party disputes, summon witnesses, negotiate settlements, or appeal past rulings before the Divines and Daedric Princes.</p>
      </div>
      <div class="rc-hero-act">
        <button class="rc-cta" data-act="rcTab" data-t="file">\uFF0B File a Report / Dispute</button>
        <button class="rc-btn" data-go="tab:mods">Moderators &amp; Book of Curses</button>
      </div>
    </div>
    <div class="rc-tabs">
      <button class="${rcTab === 'docket' ? 'on' : ''}" data-act="rcTab" data-t="docket">Case Docket <small>${allActive.length} open</small></button>
      <button class="${rcTab === 'file' ? 'on' : ''}" data-act="rcTab" data-t="file">File Report / Dispute</button>
      <button class="${rcTab === 'sanctions' ? 'on' : ''}" data-act="rcTab" data-t="sanctions">Active Sanctions</button>
    </div>
    ${body}
  </div></div>`;
}
