// ===================================================================================================================
// Flare, the points shop (2.0.0): laid out like a points shop (a left menu, a banner, cards of wares, the balance in
// the corner). Its catalogue, the player's points and items come from the plugin (obFlare, obFlareState); buying and
// wearing go back (flareBuy, flareEquip). cosmetics.js draws every ware.
// ===================================================================================================================
const FL = { catalog: null, state: { points: 0, owned: [], worn: {}, fame: {}, history: [], season: null, market: [] }, you: { tier: 0, badges: [] } };
let flOpen = '';   // the ware whose card is open
let flMktFilter = 'all';   // 2.10.0: 'all' | 'resale' | 'swap' | 'mine'
let flListMode = 'resale'; // 2.10.0: mode inside modal / listing form ('resale' | 'swap')
const FL_KINDS = { frame: 'Portrait frames', adorn: 'Adornments and gestures', filter: 'Portrait tints', bg: 'Backgrounds', badge: 'Badges',
  name: 'Name effects', chat: 'Chat effects', emoji: 'Emoji packs' };
const FL_ONE = { frame: 'Portrait frame', adorn: 'Adornment', filter: 'Portrait tint', bg: 'Background', badge: 'Badge', name: 'Name effect', chat: 'Chat effect', emoji: 'Emoji pack' };
const FL_MONTHS = ['Morning Star', "Sun's Dawn", 'First Seed', "Rain's Hand", 'Second Seed', 'Mid Year', "Sun's Height", 'Last Seed', 'Hearthfire', 'Frostfall', "Sun's Dusk", 'Evening Star'];
const FL_SPARK = '<svg class="flpt" viewBox="0 0 16 16" aria-hidden="true"><path d="M8 1.2C9.4 4 12.6 5.4 12.6 9.2A4.6 4.6 0 0 1 3.4 9.2C3.4 7 4.6 5.8 5.6 4.8C5.6 6.4 6.4 7.2 7.2 7.4C6.8 5 7.2 3 8 1.2z" fill="#ffb347"/><path d="M8 7.4C8.8 8.6 10 9.2 10 10.6A2 2 0 0 1 6 10.6C6 9.8 6.6 9.2 7 8.8C7.2 9.4 7.6 9.6 7.9 9.6C7.7 8.8 7.7 8.1 8 7.4z" fill="#fff1c8"/></svg>';
const flPts = n => `${FL_SPARK}<b>${Number(n || 0).toLocaleString('en-GB')}</b>`;

window.obFlare = guard('obFlare', a => {
  const d = parse(a) || {};
  if (d.catalog) FL.catalog = d.catalog;
  if (d.state) FL.state = d.state;
  if (d.you) FL.you = d.you;
  changed('flare');
});
window.obFlareState = guard('obFlareState', a => { const s = parse(a); if (s) { FL.state = s; changed('flare'); } });

const flItems = () => (FL.catalog && FL.catalog.items) || [];
const flOwned = id => (FL.state.owned || []).includes(id);
const flWorn = it => (FL.state.worn || {})[it.kind] === it.id;
const flMember = it => !!it.faction && (FL.you.badges || []).includes(it.faction);
const flPrice = it => { const p = flMember(it) ? Math.floor(it.price * (100 - (FL.state.discount || 20)) / 100) : it.price; return FL.state.off ? Math.max(1, Math.floor(p * (100 - FL.state.off) / 100)) : p; };   // 2.5.0: the Night Market
// 2.5.0: what cannot be bought: how it is earned
const flHow = it => { const [k, v] = String(it.unlock || '').split(':'); return k === 'ladder' ? 'The last step of an achievement: ' + (it.how || v) : k === 'steps' ? v + ' steps of achievements in all' : k === 'wins' ? (v === '1' ? 'Win a challenge' : 'Win ' + v + ' challenges') : k === 'favour' ? 'Become the champion of a ' + ({ divine: 'Divine', prince: 'Daedric Prince', dragon: 'dragon' }[v] || v) : k === 'event' ? 'Win the special event ' + (it.how || v) : ''; };
const flSeasonNow = () => FL.state.season && FL.state.season.id;
const flVisible = it => (!it.season || it.season === flSeasonNow()) && (!it.members || flMember(it));
const flTransferable = it => !!it && !it.unlock && !it.faction && !it.members && (it.price || 0) > 0;
const flFaction = f => (S.badges && S.badges[f]) || (FL.catalog && FL.catalog.factions && FL.catalog.factions[f]) || { label: f, color: '#c9a35a' };
function flAvatar() {   // the player's own portrait for the previews, at 96 px
  const src = S.you.avatar || '';
  return src ? `<img class="av" src="${esc(src)}" alt="" style="width:96px;height:96px;border-radius:50%;object-fit:cover">` : '';
}
function flCard(it) {
  const own = flOwned(it.id), worn = own && flWorn(it), locked = (FL.you.tier || 0) < (it.tier || 0), price = flPrice(it);
  const tag = worn ? '<span class="fltag on">Wearing</span>' : own ? '<span class="fltag">Owned</span>' : '';
  const fac = it.faction ? `<span class="flfac" style="--fc:${esc(flFaction(it.faction).color)}">${esc(flFaction(it.faction).label)}</span>` : '';
  // 2.6.0: a div, not a button: the game's engine lays a button's content out at its own width, so the drawings sat in a
  // narrow strip at the left and the backgrounds, which are only as wide as their box, were not there at all
  return `<div class="flcard${locked && !own ? ' locked' : ''}" role="button" tabindex="0" data-act="flitem" data-id="${esc(it.id)}"><div class="flpv k-${it.kind}">${OcCos.preview(it, { name: S.player, avatar: flAvatar() })}${tag}</div>
    <div class="flmeta"><b>${esc(it.name)}</b><small>${esc(FL_ONE[it.kind] || it.kind)}${it.season ? ' \u00b7 ' + esc((FL.catalog.seasons[it.season] || {}).name || '') : ''}</small>${fac}
      ${locked && !own ? `<span class="fllock">\uD83D\uDD12 Needs ${esc(FLARE_NAMES[it.tier])}</span>` : ''}<span class="flprice">${own ? '<span class="got">\u2713 Yours</span>' : it.unlock ? '<span class="earn">Only earned</span>' : flPts(price)}${!own && !it.unlock && price < it.price ? `<s>${it.price}</s>` : ''}</span></div></div>`;
}
function flGrid(list, none) { return list.length ? `<div class="flgrid">${list.map(flCard).join('')}</div>` : empty(none || 'Nothing here.'); }
function flNav(v) {
  const s = flSeasonNow(), sn = s ? (FL.catalog.seasons[s] || {}).name : '';
  const mktN = (FL.state.market || []).length;
  const it = (k, label, extra) => `<button class="${v === k ? 'on' : ''}" data-go="fl:${k}">${label}${extra || ''}</button>`;
  return `<nav class="flnav">${it('featured', 'Featured')}${it('market', 'Swaps & Resale', mktN ? `<small class="live">${mktN}</small>` : '')}${it('season', 'Seasonal', sn ? `<small class="live">${esc(sn)}</small>` : '')}${it('faction', 'Faction wares')}${it('earned', 'Only earned')}
    <h6>Profile</h6>${['frame', 'adorn', 'filter', 'bg', 'badge'].map(k => it(k, FL_KINDS[k])).join('')}
    <h6>Chat</h6>${['name', 'chat', 'emoji'].map(k => it(k, FL_KINDS[k])).join('')}
    <h6>You</h6>${it('mine', 'My items')}${it('history', 'Points history')}${it('how', 'How Flare works')}</nav>`;
}
function flSeasonDate(s) { return `${s.day} ${FL_MONTHS[s.month] || ''}`; }
function flBody(v) {
  const every = flItems().filter(flVisible), all = every.filter(x => !x.unlock);
  if (v === 'featured') {
    const s = flSeasonNow(), seas = all.filter(x => x.season);
    const pick = all.filter(x => !x.season && !x.faction).sort((a, b) => (b.tier - a.tier) || (b.price - a.price)).slice(0, 8);
    const fac = all.filter(x => x.faction && flMember(x)).slice(0, 4);
    return `<section class="flhero ${s ? 'season' : ''}"><div><h2>${s ? esc((FL.catalog.seasons[s] || {}).name) : 'The Flare market'}</h2>
        <p>${s ? 'Holiday wares, sold only around the day itself.' : 'Embellishments for your name, your words and your portrait. Paid in Flare points, which renown and posting earn; spending them never lowers your renown or your flare.'}</p>
        <button class="flbtn" data-go="fl:${s ? 'season' : 'frame'}">${s ? 'See the holiday wares' : 'Browse portrait frames'}</button></div><div class="flheroart">${OcCos.preview({ kind: 'frame', style: s ? 'holly' : 'stars', colors: s ? ['#2a8a3a', '#c8231b'] : ['#bfe8ff', '#4a7bd0'], name: '' }, { avatar: flAvatar() })}</div></section>
      ${seas.length ? `<h3>For the holiday</h3>${flGrid(seas)}` : ''}
      ${fac.length ? `<h3>From your factions <small>members pay ${FL.state.discount || 20}% less, and each sale raises the faction's fame</small></h3>${flGrid(fac)}` : ''}
      <h3>Most wanted</h3>${flGrid(pick)}`;
  }
  if (v === 'season') {
    const s = flSeasonNow(), seasons = (FL.catalog && FL.catalog.seasons) || {};
    const rows = Object.keys(seasons).map(k => `<div class="flcal${k === s ? ' now' : ''}"><b>${esc(seasons[k].name)}</b><span>${esc(flSeasonDate(seasons[k]))}</span>${k === s ? '<i>On sale now</i>' : ''}</div>`).join('');
    return `<h3>Seasonal wares <small>each holiday's wares are sold from a week before it to three days after, by the game's calendar</small></h3>
      ${s ? flGrid(all.filter(x => x.season === s)) : empty('No holiday now. Holiday wares come back around their day.')}<h3>The holidays</h3><div class="flcals">${rows}</div>`;
  }
  if (v === 'faction') {
    const by = {};
    all.filter(x => x.faction).forEach(x => (by[x.faction] = by[x.faction] || []).push(x));
    const fame = FL.state.fame || {};
    return `<h3>Faction wares <small>sold by the guilds and orders; members pay ${FL.state.discount || 20}% less, and every sale raises the faction's fame</small></h3>
      ${Object.keys(by).sort((a, b) => (fame[b] || 0) - (fame[a] || 0)).map(f => { const F = flFaction(f); return `<section class="flfacs" style="--fc:${esc(F.color)}"><div class="fh">${BADGE_ICON[f] || ''}<b>${esc(F.label)}</b><small>${fame[f] || 0} fame from Flare sales${(FL.you.badges || []).includes(f) ? ' \u00b7 you are a member' : ''}</small></div>${flGrid(by[f])}</section>`; }).join('') || empty('No faction wares.')}`;
  }
  if (v === 'market') {
    const market = (FL.state.market || []).slice().reverse();
    const filtered = market.filter(m => flMktFilter === 'all' ? true : flMktFilter === 'mine' ? m.mine : m.mode === flMktFilter);
    const myOwned = flItems().filter(x => flOwned(x.id) && flTransferable(x));
    const listedMine = new Set(market.filter(m => m.mine).map(m => m.itemId));
    const listable = myOwned.filter(x => !listedMine.has(x.id));
    const fBtn = (k, lbl) => `<button class="${flMktFilter === k ? 'on' : ''}" data-act="flMktFilter" data-f="${k}">${lbl}</button>`;
    const card = m => {
      const it = flItems().find(x => x.id === m.itemId);
      if (!it) return '';
      const pct = m.retail > 0 ? Math.max(5, Math.round((1 - (m.askPoints / m.retail)) * 100)) : 0;
      const already = flOwned(it.id);
      let actionHtml = '';
      if (m.mine) {
        actionHtml = `<button class="flbtn ghost" data-act="flMktCancel" data-id="${m.id}">Cancel listing</button>`;
      } else if (m.mode === 'resale') {
        const can = !already && (FL.state.points || 0) >= m.askPoints;
        actionHtml = already
          ? `<button class="flbtn" disabled>Already owned</button>`
          : `<button class="flbtn" data-act="flMktBuy" data-id="${m.id}" ${can ? '' : 'disabled'}>${can ? 'Buy for ' + m.askPoints + ' pts' : 'Need ' + m.askPoints + ' pts'}</button>`;
      } else {
        const eligible = myOwned.filter(x => x.kind === m.kind && x.id !== m.itemId && (!m.wantItemId || m.wantItemId === x.id));
        if (already) actionHtml = `<button class="flbtn" disabled>Already owned</button>`;
        else if (!eligible.length) actionHtml = `<span class="flmk-no">${m.wantItemName ? 'Needs ' + esc(m.wantItemName) : 'No owned ' + esc((FL_ONE[m.kind] || m.kind).toLowerCase()) + ' to swap'}</span>`;
        else actionHtml = `<form class="flmk-swapf" data-form="flMktSwap" data-id="${m.id}"><select name="offerItemId">${eligible.map(x => `<option value="${esc(x.id)}">${esc(x.name)}</option>`).join('')}</select><button class="flbtn" type="submit">Swap 1:1</button></form>`;
      }
      return `<div class="flmk-card">
        <div class="flpv k-${it.kind}" data-act="flitem" data-id="${esc(it.id)}">${OcCos.preview(it, { name: m.seller || S.player, avatar: flAvatar() })}<span class="fltag ${m.mode === 'swap' ? 'swap' : 'on'}">${m.mode === 'swap' ? '1:1 Swap' : pct + '% off'}</span></div>
        <div class="flmk-body">
          <div class="flmk-top"><b>${esc(it.name)}</b><small>${esc(FL_ONE[it.kind] || it.kind)}</small></div>
          <div class="flmk-who" ${goP(m.seller)}>${av(m.seller, 22)}<span>${m.mine ? 'Your listing' : esc(m.seller)}</span></div>
          ${m.mode === 'resale'
            ? `<div class="flprice">${flPts(m.askPoints)}<s>${m.retail}</s><small>undercut resale</small></div>`
            : `<div class="flmk-want">Wants: <b>${m.wantItemName ? esc(m.wantItemName) : 'Any ' + esc(FL_ONE[m.kind] || m.kind)}</b></div>`}
          <div class="flmk-act">${actionHtml}</div>
        </div>
      </div>`;
    };
    const quickList = listable.length ? `<section class="flmk-sell">
      <h4>List one of your unwanted Flare items <small>Flare-for-Flare only — never Skyrim gold</small></h4>
      <form class="flmk-form" data-form="flMktList">
        <select name="itemId">${listable.map(x => `<option value="${esc(x.id)}">${esc(x.name)} (${esc(FL_ONE[x.kind] || x.kind)} \u00b7 retail ${x.price} pts)</option>`).join('')}</select>
        <select name="mode"><option value="resale">Undercut Resale (Flare pts)</option><option value="swap">Same-Category 1:1 Swap</option></select>
        <input name="askPoints" type="number" min="1" placeholder="Resale Flare pts (auto 75%)" title="Must be below retail Flare shop price (25%-95%)">
        <button class="flbtn" type="submit">Post listing</button>
      </form></section>` : '';
    return `<h3>Swaps &amp; Undercut Resale <small>trade unwanted Flare cosmetics 1-for-1 in the same category, or resell below store price for Flare points (no gold)</small></h3>
      <div class="flmk-bar">${fBtn('all', 'All (' + market.length + ')')}${fBtn('resale', 'Undercut Resales')}${fBtn('swap', '1:1 Swaps')}${fBtn('mine', 'My Listings')}</div>
      ${quickList}
      ${filtered.length ? `<div class="flmk-grid">${filtered.map(card).join('')}</div>` : empty('No listings match right now. List an unwanted item above or check back as people of Skyrim post theirs.')}`;
  }
  if (v === 'earned') return `<h3>Only earned <small>not for sale at any price: achievements, challenges, special events and the favour of a god</small></h3>${flGrid(every.filter(x => x.unlock))}`;   // 2.5.0
  if (FL_KINDS[v]) return `<h3>${esc(FL_KINDS[v])}</h3>${flGrid(all.filter(x => x.kind === v))}`;
  if (v === 'mine') {
    const mine = flItems().filter(x => flOwned(x.id));
    return `<h3>My items <small>what you wear shows in World chat, on Skyrim.net and on SkyBook</small></h3>${flGrid(mine, 'You have not bought anything yet.')}`;
  }
  if (v === 'history') {
    const h = (FL.state.history || []).slice().reverse();
    return `<h3>Points history <small>since this save began using Flare</small></h3>${h.length ? `<div class="flhist">${h.map(x => `<div><span>${esc(x.why)}</span><b class="${x.amount < 0 ? 'neg' : ''}">${x.amount > 0 ? '+' : ''}${x.amount}</b></div>`).join('')}</div>` : empty('No points earned or spent yet.')}`;
  }
  return `<h3>How Flare works</h3><div class="flhow">
    <div><b>${FL_SPARK} Flare points</b><p>Every point of renown you gain earns ${FL.state.perRenown || 25} Flare points, and every post in World chat earns ${FL.state.perPost || 5}. You started with a welcome purse. The people of the channel earn theirs the same way.</p></div>
    <div><b>\uD83D\uDD25 Your flare is not for sale</b><p>Points buy embellishments only. Spending them never lowers your renown, and no ware raises your flare. Some wares need a flare tier to wear: earn it first.</p></div>
    <div><b>\uD83D\uDEE1\uFE0F Faction wares</b><p>Guilds, courts and orders sell their own. Members pay ${FL.state.discount || 20}% less, and every sale raises the faction's fame. A secret guild sells to its members only.</p></div>
    <div><b>\uD83C\uDF84 Holidays</b><p>Each of Tamriel's holidays has wares sold only from a week before it to three days after.</p></div>
    <div><b>\uD83D\uDC65 Everyone shops</b><p>The people of the channel buy wares too, now and then, and wear them in World chat.</p></div></div>`;
}
function flModal() {
  const it = flItems().find(x => x.id === flOpen);
  if (!it) return '';
  const own = flOwned(it.id), worn = own && flWorn(it), locked = (FL.you.tier || 0) < (it.tier || 0), price = flPrice(it), afford = (FL.state.points || 0) >= price;
  const memberOnly = it.members && !flMember(it);
  const myListed = (FL.state.market || []).find(m => m.mine && m.itemId === it.id);
  const canList = own && flTransferable(it) && !myListed;
  const sameKind = canList ? flItems().filter(x => x.kind === it.kind && x.id !== it.id && flTransferable(x) && !flOwned(x.id)) : [];
  const defaultAsk = Math.max(1, Math.round((it.price || 100) * 0.75));
  const maxAsk = Math.max(1, Math.floor((it.price || 100) * 0.95));
  const minAsk = Math.max(1, Math.floor((it.price || 100) * 0.25));
  let act;
  if (worn) act = `<button class="flbtn ghost" data-act="flequip" data-k="${it.kind}" data-id="">Take it off</button>`;
  else if (own) act = `<button class="flbtn" data-act="flequip" data-k="${it.kind}" data-id="${esc(it.id)}">Wear it</button>`;
  else if (it.unlock) act = '<button class="flbtn" disabled>Not for sale</button>';
  else if (locked) act = `<button class="flbtn" disabled>Needs ${esc(FLARE_NAMES[it.tier])} flare</button>`;
  else if (memberOnly) act = '<button class="flbtn" disabled>Members only</button>';
  else act = `<button class="flbtn" data-act="flbuy" data-id="${esc(it.id)}" ${afford ? '' : 'disabled'}>${afford ? 'Buy for ' + price + ' points' : 'Not enough points'}</button>`;
  const marketBox = myListed
    ? `<div class="flm-mkt"><p>Currently listed on the Flare Market (${myListed.mode === 'swap' ? '1:1 Swap' : myListed.askPoints + ' Flare pts'}).</p><button class="flbtn ghost" data-act="flMktCancel" data-id="${myListed.id}">Cancel listing</button></div>`
    : canList ? `<div class="flm-mkt">
      <div class="flm-mkt-tabs"><button type="button" class="${flListMode === 'resale' ? 'on' : ''}" data-act="flListMode" data-m="resale">Resell for Flare pts</button><button type="button" class="${flListMode === 'swap' ? 'on' : ''}" data-act="flListMode" data-m="swap">Swap 1:1 (${esc(FL_ONE[it.kind] || it.kind)})</button></div>
      <form class="flm-mkt-f" data-form="flMktList">
        <input type="hidden" name="itemId" value="${esc(it.id)}">
        <input type="hidden" name="mode" value="${flListMode}">
        ${flListMode === 'resale'
          ? `<label>Ask Flare pts (${minAsk}\u2013${maxAsk}, undercuts ${it.price})<input name="askPoints" type="number" min="${minAsk}" max="${maxAsk}" value="${defaultAsk}"></label>`
          : `<label>Wanted ${esc(FL_ONE[it.kind] || it.kind)}<select name="wantItemId"><option value="">Any ${esc(FL_ONE[it.kind] || it.kind)}</option>${sameKind.map(x => `<option value="${esc(x.id)}">${esc(x.name)}</option>`).join('')}</select></label>`}
        <button class="flbtn ghost" type="submit">${flListMode === 'resale' ? 'List for Resale' : 'List for Swap'}</button>
      </form></div>` : '';
  return `<div class="flmodal" data-act="flclose"><div class="flm" role="dialog" aria-label="${esc(it.name)}"><button class="x" data-act="flclose" aria-label="Close">\u2715</button>
    <div class="flpv big k-${it.kind}">${OcCos.preview(it, { name: S.player, avatar: flAvatar() })}</div>
    <div class="flmi"><small>${esc(FL_ONE[it.kind] || it.kind)}</small><h2>${esc(it.name)}</h2><p>${esc(it.desc || '')}</p>
      ${it.unlock ? `<p class="req">${esc(flHow(it))}.</p>` : ''}
      ${it.tier ? `<p class="req">Needs a ${esc(FLARE_NAMES[it.tier])} flare (tier ${it.tier}).</p>` : ''}
      ${it.faction ? `<p class="req">Sold by the ${esc(flFaction(it.faction).label)}${flMember(it) ? ': you pay the members\' price' : ''}.</p>` : ''}
      <div class="flbuy">${own ? '<span class="got">\u2713 Yours</span>' : it.unlock ? '' : `<span class="flprice">${flPts(price)}</span>`}${act}</div>
      ${marketBox}
      <p class="bal">Your balance: ${flPts(FL.state.points)}</p></div></div></div>`;
}
function pageFlare(r) {
  const v = r.v || 'featured';
  if (!FL.catalog) return `<div class="fl"><div class="fltop"><span class="fllogo">${FL_SPARK}<b>Flare</b></span></div><div class="flin">${empty('Opening the market...')}</div></div>`;
  return `<div class="fl"><div class="fltop"><span class="fllogo" data-go="fl:featured">${FL_SPARK}<b>Flare</b><small>points market</small></span>
      <span class="flbal" title="Your Flare points">${flPts(FL.state.points)}</span></div>
    <div class="flwrap">${flNav(v)}<main class="flmain">${FL.state.times > 1 ? '<p class="flev">Today the hum pays twice: every Flare point earned counts double.</p>' : ''}${FL.state.off ? `<p class="flev">The Night Market is open: everything for ${FL.state.off}% less.</p>` : ''}${flBody(v)}</main></div>${flModal()}</div>`;
}
