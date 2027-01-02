// ===================================================================================================================
// 2.9.3: Oculory Jobs, Contracts & Skyrim Craft/Service Exchange (http://skyrim.net/jobs):
//   - Job Board (permanent, temporary/fixed-term, apprentice, freelance vacancies + player vacancy composer)
//   - Craft & Services Directory (real Skyrim smithing, alchemy, enchanting, spell teaching, training, healing, escort;
//     custom orders by quantity 1..20 with Collect in person OR Oculory Courier Delivery)
//   - My Contracts & Orders (active employment contracts, hired NPC staff, live crafting/delivery countdown tracker)
//   - Self-Employed Profile (register yourself, advertise in [Trade], fulfill incoming NPC client requests for gold)
// ===================================================================================================================
S.jobs = null;
window.obJobs = guard('obJobs', a => { S.jobs = parse(a); changed('jobs'); });

let jobTab = 'board', jobTypeF = 'all', jobSvcCat = 'all', jobQuery = '', jobPostOpen = false;
const JOB_TYPES = [['all', 'All contracts'], ['permanent', 'Permanent'], ['temporary', 'Temporary'], ['apprentice', 'Apprenticeship'], ['freelance', 'Freelance']];
const SVC_CATS = [
  ['all', 'All services'],
  ['smithing', '\u2692\uFE0F Smithing'],
  ['alchemy', '\u2697\uFE0F Alchemy'],
  ['enchanting', '\u2728 Enchanting'],
  ['spell', '\uD83D\uDCD6 Spell Teaching'],
  ['training', '\uD83C\uDFAF Skill Training'],
  ['healing', '\u2764\uFE0F Healing'],
  ['escort', '\uD83D\uDEE1\uFE0F Sellswords']
];
const SVC_ICON = { smithing: '\u2692\uFE0F', alchemy: '\u2697\uFE0F', enchanting: '\u2728', spell: '\uD83D\uDCD6', training: '\uD83C\uDFAF', healing: '\u2764\uFE0F', escort: '\uD83D\uDEE1\uFE0F', general: '\uD83D\uDCBC' };
const CTYPE_LBL = { permanent: 'Permanent', temporary: 'Temporary', apprentice: 'Apprenticeship', freelance: 'Freelance' };
const SEVER_JOBS = ['Auto', 'Merchant', 'Blacksmith', 'Alchemist', 'Miner', 'Guard', 'Mercenary', 'Farmer', 'Lumberjack', 'Hunter', 'Brewer', 'Tanner', 'Fence', 'Courtesan', 'Custom'];
const SEVER_ARRS = ['Employed', 'Partnership', 'Vassalage', 'Sworn'];

function vacancyCardHtml(v, highlight) {
  const empGo = v.employerKind === 'guild' ? `data-go="group:${esc(v.employerSlug)}"` : v.employerKind === 'business' ? `data-go="firm:${esc(v.employerSlug)}"` : 'data-go="book:firms"';
  const term = v.days > 0 ? `${v.days} days` : 'Ongoing';
  const statusPill = v.completed ? '<span class="jpill done">Completed</span>' : v.playerFilled ? '<span class="jpill yours">Your Contract</span>' : !v.open ? `<span class="jpill filled">Filled by ${esc(v.filledBy)}</span>` : '<span class="jpill open">Open</span>';
  const severPill = v.severRetainer ? `<span class="jpill yours">SeverActions \u00b7 ${esc(v.severJob || 'Retainer')}</span>` : (v.yours && v.severJob ? `<span class="jterm">SA: ${esc(v.severJob)} (${esc(v.severArrangement || 'Employed')})</span>` : '');
  return `<article class="card jcard${highlight ? ' jhi' : ''}" data-key="vac:${v.id}">
    <div class="jhead">
      <div class="jht">
        <div class="jbadges"><span class="jpill ct-${esc(v.contractType)}">${esc(CTYPE_LBL[v.contractType] || v.contractType)}</span>${statusPill}${severPill}<span class="jterm">${esc(term)}</span></div>
        <h3>${esc(v.title)}</h3>
        <div class="jemp"><a class="lk" ${empGo}>${esc(v.employer)}</a> \u00b7 ${esc(v.town || 'Skyrim')} \u00b7 posted by <a class="lk" ${goP(v.poster)}>${esc(v.poster)}</a></div>
      </div>
      <div class="jpay"><b>${Number(v.pay || 0).toLocaleString('en-GB')}g</b><small>${v.contractType === 'freelance' ? 'flat fee' : 'per day'}${v.bonus ? ` + ${v.bonus}g bonus` : ''}</small></div>
    </div>
    <p class="jdesc">${esc(v.desc || '')}</p>
    ${v.skills ? `<div class="jskills"><b>Skills:</b> ${esc(v.skills)}</div>` : ''}
    ${v.yours && v.open && (v.apps || []).length ? `<div class="japps"><b>Applicants (${v.apps.length}):</b>${v.apps.map(a => `<div class="japp-r"><span ${goP(a.name)} class="lk">${esc(a.name)}</span><small>\u201C${esc(a.note)}\u201D</small><button class="pri sm" data-act="jobAct" data-a="hireapp" data-id="${v.id}" data-n="${esc(a.name)}">Hire</button></div>`).join('')}</div>` : ''}
    <div class="jfoot">
      <div class="jacts">
        ${v.open && !v.yours ? `<button class="pri" data-act="jobAct" data-a="accept" data-id="${v.id}">Accept Contract</button>` : ''}
        ${v.playerFilled && !v.completed ? `<button class="sec" data-act="jobAct" data-a="resign" data-id="${v.id}">Resign</button>` : ''}
        ${v.severRetainer && v.filledBy ? `<button class="pri sm" data-act="jobAct" data-a="sever_collect" data-n="${esc(v.filledBy)}">Collect Escrow</button><button class="sec sm" data-act="jobAct" data-a="sever_pay_arrears" data-n="${esc(v.filledBy)}">Pay Arrears</button><button class="sec sm" data-act="jobAct" data-a="dismissretainer" data-n="${esc(v.filledBy)}">Dismiss</button>` : ''}
        ${v.yours ? `<button class="sec" data-act="jobAct" data-a="closevacancy" data-id="${v.id}">Close Listing</button>` : ''}
        <button class="sec" ${empGo}>${v.employerKind === 'guild' ? 'Guild Hall' : 'Business Page'}</button>
        ${shareBtnHtml(v.url, v.title + ' \u2014 ' + v.employer, 'jobs')}
      </div>
      <small>${v.ago === 0 ? 'Posted today' : v.ago === 1 ? 'Posted yesterday' : 'Posted ' + v.ago + 'd ago'}</small>
    </div>
  </article>`;
}

function serviceCardHtml(sv, highlight) {
  const isCraft = sv.category === 'smithing' || sv.category === 'alchemy' || sv.category === 'enchanting';
  const items = sv.items || [];
  const firstVal = items.length ? Math.max(10, Math.round(items[0].value * 1.15)) : (sv.basePrice || 50);
  let form = '';
  if (isCraft && items.length) {
    form = `<form class="jorder-f" data-form="jobOrder" data-slug="${esc(sv.slug)}">
      <div class="jrow"><select name="form" aria-label="Item to commission">${items.map(it => {
        const p = Math.max(10, Math.round(it.value * 1.15));
        return `<option value="${it.form}" data-unit="${p}">${esc(it.name)} \u2014 ${p.toLocaleString('en-GB')}g each</option>`;
      }).join('')}</select>
      <label class="jqty">Qty <input name="qty" type="number" min="1" max="20" value="1"></label></div>
      <div class="jrow"><select name="delivery" aria-label="Delivery method">
        <option value="courier">Oculory Courier Delivery (+15g, straight to inventory)</option>
        <option value="collect">Collect in Person (0g fee, pick up when ready)</option>
      </select>
      <button class="pri">Place Order</button></div>
      ${sv.category === 'enchanting' ? `<div class="jrow" style="margin-top:6px"><button type="button" class="sec" data-act="jobAct" data-a="order" data-slug="${esc(sv.slug)}" data-form="0">\u26A1 Recharge Equipped Weapons (${sv.basePrice}g)</button></div>` : ''}
    </form>`;
  } else if (sv.category === 'spell' && items.length) {
    form = `<form class="jorder-f" data-form="jobOrder" data-slug="${esc(sv.slug)}">
      <div class="jrow"><select name="form" aria-label="Spell to learn">${items.map(it => `<option value="${it.form}">${esc(it.name)} \u2014 ${Number(it.value || 0).toLocaleString('en-GB')}g</option>`).join('')}</select>
      <button class="pri">Learn Spell</button></div>
    </form>`;
  } else if (sv.category === 'training') {
    form = `<div class="jacts"><button class="pri" data-act="jobAct" data-a="order" data-slug="${esc(sv.slug)}">\uD83C\uDFAF Train ${esc(sv.skill || 'Skill')} (up to ${sv.maxLevel})</button></div>`;
  } else if (sv.category === 'healing') {
    form = `<div class="jacts"><button class="pri" data-act="jobAct" data-a="order" data-slug="${esc(sv.slug)}">\u2764\uFE0F Heal &amp; Cure Disease (${sv.basePrice}g)</button></div>`;
  } else if (sv.category === 'escort') {
    form = `<div class="jacts"><button class="pri" data-act="jobAct" data-a="order" data-slug="${esc(sv.slug)}">\uD83D\uDEE1\uFE0F Hire Sellsword (${sv.basePrice}g)</button></div>`;
  }
  return `<article class="card jsvc${highlight ? ' jhi' : ''}" data-key="svc:${esc(sv.slug)}">
    <div class="jsh">${av(sv.provider, 48)}<div class="jshi">
      <div class="jbadges"><span class="jpill svc">${SVC_ICON[sv.category] || '\uD83D\uDCBC'} ${esc(sv.category)}</span><span class="jterm">${esc(sv.town || 'Skyrim')}</span></div>
      <h3 ${goP(sv.provider)} class="lk">${esc(sv.provider)}</h3>
      <div class="jemp">${esc(sv.headline)}${sv.business && sv.businessSlug ? ` \u00b7 <a class="lk" data-go="firm:${esc(sv.businessSlug)}">${esc(sv.business)}</a>` : ''}</div>
    </div></div>
    <p class="jdesc">${esc(sv.detail || '')}</p>
    ${form}
    <div class="jfoot"><div class="jacts">${sv.businessSlug ? `<button class="sec sm" data-go="firm:${esc(sv.businessSlug)}">Shop Page</button>` : ''}${shareBtnHtml(sv.url, sv.provider + ' \u00b7 ' + sv.headline, 'jobs')}</div><small>From ${firstVal.toLocaleString('en-GB')}g</small></div>
  </article>`;
}

// Reusable embedded panels for SkyBook Businesses & Guild Halls!
function firmJobsHtml(f) {
  if (!S.jobs) return '';
  const bs = f.slug || slug(f.name), bl = lower(f.name);
  const vacs = (S.jobs.vacancies || []).filter(v => v.open && (v.employerSlug === bs || lower(v.employer) === bl));
  const svcs = (S.jobs.services || []).filter(s => s.businessSlug === bs || lower(s.business) === bl);
  if (!vacs.length && !svcs.length) return '';
  return `${svcs.length ? `<section class="card"><h5>Services &amp; Custom Orders <small>${svcs.length} available</small></h5><div class="jembed">${svcs.map(s => serviceCardHtml(s, false)).join('')}</div></section>` : ''}
    ${vacs.length ? `<section class="card"><h5>Open Positions &amp; Contracts <small>${vacs.length} hiring</small></h5><div class="jembed">${vacs.map(v => vacancyCardHtml(v, false)).join('')}</div></section>` : ''}`;
}
function guildJobsHtml(id) {
  if (!S.jobs) return '';
  const gid = lower(id);
  const vacs = (S.jobs.vacancies || []).filter(v => v.open && v.employerKind === 'guild' && lower(v.employerSlug) === gid);
  if (!vacs.length) return '';
  return `<section class="card gsec"><h5>Open Guild Contracts &amp; Vacancies <small>${vacs.length} open on Oculory Jobs</small></h5><div class="jembed">${vacs.map(v => vacancyCardHtml(v, false)).join('')}</div></section>`;
}

function pageJobs(r) {
  const J = S.jobs;
  if (!J) return `<div class="jobs-p"><div class="jwrap">${empty('Loading Oculory Jobs & Services Exchange...')}</div></div>`;
  if (!J.on) return `<div class="jobs-p"><div class="jwrap"><h1>Oculory Jobs &amp; Services</h1><p>Jobs &amp; Services Exchange is turned off (SKSE Menu &gt; World chat &gt; Ads &amp; services).</p></div></div>`;

  const hiJob = r && r.id ? +r.id : 0;
  const hiSvc = r && r.svc ? lower(r.svc) : '';
  if (hiSvc && jobTab !== 'services') jobTab = 'services';
  if (hiJob && jobTab !== 'board') jobTab = 'board';

  const openVacs = (J.vacancies || []).filter(v => v.open);
  const myContracts = (J.vacancies || []).filter(v => v.playerFilled || v.yours);
  const orders = J.orders || [];
  const activeOrders = orders.filter(o => o.status === 'crafting' || o.status === 'ready');
  const openReqs = (J.requests || []).filter(x => x.status === 'open');
  const q = lower(jobQuery);

  let body = '';
  if (jobTab === 'board') {
    const list = openVacs.filter(v => (jobTypeF === 'all' || v.contractType === jobTypeF) &&
      (!q || lower(v.title + ' ' + v.employer + ' ' + v.town + ' ' + v.skills + ' ' + v.desc).includes(q)));
    body = `<div class="jbar">
      <div class="jchips">${JOB_TYPES.map(([k, n]) => `<button class="${jobTypeF === k ? 'on' : ''}" data-act="jobType" data-v="${k}">${n}</button>`).join('')}</div>
      <div class="jbar-r"><form class="jq" data-form="jobSearch"><input name="q" value="${esc(jobQuery)}" placeholder="Search jobs, towns, skills..."></form>
        <button class="pri" data-act="jobPostToggle">${jobPostOpen ? '\u2715 Cancel' : '\uFF0B Post a Vacancy'}</button></div>
    </div>
    ${jobPostOpen ? `<form class="card jform" data-form="jobPost">
      <h4>Post a Vacancy for Your Enterprise</h4>
      <div class="jfgrid">
        <label>Job Title<input name="title" maxlength="64" required placeholder="e.g. Caravan Guard, Apprentice Smith"></label>
        <label>Contract Type<select name="contractType"><option value="permanent">Permanent (ongoing daily wage)</option><option value="temporary">Temporary / Fixed-Term</option><option value="apprentice">Apprenticeship</option><option value="freelance">Freelance / One-Off</option></select></label>
        <label>Daily Wage / Fee (gold)<input name="pay" type="number" min="10" max="2000" value="65"></label>
        <label>Duration (days, if temp)<input name="days" type="number" min="1" max="60" value="7"></label>
        <label>Completion Bonus (gold)<input name="bonus" type="number" min="0" max="5000" value="150"></label>
        <label>Town / Hold<input name="town" maxlength="48" value="Whiterun"></label>
        ${J.severOn ? `<label>SeverActions Venture Role<select name="severJob">${SEVER_JOBS.map(j => `<option value="${j === 'Auto' ? '' : j}">${j === 'Auto' ? 'Auto-detect from title' : j}</option>`).join('')}</select></label>
        <label>SeverActions Arrangement<select name="severArrangement">${SEVER_ARRS.map(a => `<option value="${a}">${a}</option>`).join('')}</select></label>` : ''}
      </div>
      <label style="display:block;margin-top:8px">Skills Needed<input name="skills" maxlength="80" placeholder="e.g. Combat, Smithing, Speech"></label>
      <label style="display:block;margin-top:8px">Role Description<textarea name="desc" rows="2" maxlength="240" placeholder="Describe duties, shifts, and expectations..."></textarea></label>
      <div class="jrow" style="margin-top:10px;justify-content:space-between">
        <label class="jchk"><input type="checkbox" name="advertise" checked> Also advertise in [Recruit] chat with link</label>
        <button class="pri">Publish Vacancy</button>
      </div>
    </form>` : ''}
    <div class="jgrid">${list.length ? list.map(v => vacancyCardHtml(v, hiJob && v.id === hiJob)).join('') : `<div class="card">${empty('No open vacancies match your filter right now.')}</div>`}</div>`;
  } else if (jobTab === 'services') {
    const list = (J.services || []).filter(s => (jobSvcCat === 'all' || s.category === jobSvcCat) &&
      (!q || lower(s.provider + ' ' + s.business + ' ' + s.town + ' ' + s.headline + ' ' + s.skill + ' ' + (s.items || []).map(i => i.name).join(' ')).includes(q)));
    body = `<div class="jbar">
      <div class="jchips">${SVC_CATS.map(([k, n]) => `<button class="${jobSvcCat === k ? 'on' : ''}" data-act="jobCat" data-v="${k}">${n}</button>`).join('')}</div>
      <form class="jq" data-form="jobSearch"><input name="q" value="${esc(jobQuery)}" placeholder="Search smiths, potions, spells, trainers..."></form>
    </div>
    <p class="jnote">Every item, potion, enchantment, spell, and trainer below is read directly from your loaded Skyrim world. Commission custom quantities (1\u201320) and pick <b>Oculory Courier Delivery</b> (delivered straight to your inventory when finished) or <b>Collect in Person</b>.</p>
    <div class="jgrid">${list.length ? list.map(s => serviceCardHtml(s, hiSvc && lower(s.slug) === hiSvc)).join('') : `<div class="card">${empty('No service providers match your search.')}</div>`}</div>`;
  } else if (jobTab === 'mine') {
    const sRet = J.severRetainers || [];
    const linkedCommIds = new Set(orders.filter(o => o.severCommId > 0).map(o => o.severCommId));
    const extComms = (J.severComms || []).filter(c => !linkedCommIds.has(c.id));
    body = `${J.severOn ? `<section class="card jsec" style="margin-bottom:14px">
      <div class="jhead" style="align-items:center">
        <div class="jht">
          <div class="jbadges"><span class="jpill yours">SeverActions 4.9.6 Bridge</span><span class="jterm">${sRet.length} active retainer${sRet.length === 1 ? '' : 's'}</span></div>
          <h3>Enterprises, Escrow &amp; Hold Stewards</h3>
          <div class="jemp">Synced live with SeverActions Enterprises, CommissionStore, and Cash-Book Ledger.</div>
        </div>
        <div class="jacts">
          <button class="pri sm" data-act="jobAct" data-a="sever_collect_all">Collect All Escrow</button>
          <button class="sec sm" data-act="jobAct" data-a="sever_pay_all_arrears">Pay All Arrears</button>
        </div>
      </div>
      ${sRet.length ? `<div class="jlist" style="margin-top:10px">${sRet.map(rt => `<div class="japp-r">
        <span ${goP(rt.name)} class="lk">${esc(rt.name)}</span>
        <small>${rt.stewardHold ? `Steward of ${esc(rt.stewardHold)}` : 'Enterprise Retainer'}</small>
        <div class="jacts">
          <button class="pri sm" data-act="jobAct" data-a="sever_collect" data-n="${esc(rt.name)}">Collect</button>
          <button class="sec sm" data-act="jobAct" data-a="sever_pay_arrears" data-n="${esc(rt.name)}">Pay Arrears</button>
          ${rt.stewardHold ? `<button class="pri sm" data-act="jobAct" data-a="sever_steward_collect" data-hold="${esc(rt.stewardHold)}">Vault (${esc(rt.stewardHold)})</button>` : ''}
          <button class="sec sm" data-act="jobAct" data-a="dismissretainer" data-n="${esc(rt.name)}">Dismiss</button>
        </div>
      </div>`).join('')}</div>` : '<p class="jnote" style="margin-top:8px">No active SeverActions retainers yet. Hire applicants from your Job Board vacancies or recruit in dialogue to register them here.</p>'}
    </section>` : ''}
    <div class="jcols">
      <section class="card jsec">
        <h3>Active Employment &amp; Hired Staff <small>${myContracts.length}</small></h3>
        ${myContracts.length ? `<div class="jlist">${myContracts.map(v => vacancyCardHtml(v, false)).join('')}</div>` : empty('You hold no active contracts and have no open enterprise listings yet. Browse the Job Board to sign on or post a vacancy.')}
      </section>
      <section class="card jsec">
        <h3>Craft, Alchemy &amp; Enchanting Orders <small>${orders.length + extComms.length} total \u00b7 ${activeOrders.length} active</small></h3>
        ${orders.length || extComms.length ? `<div class="jlist">${orders.map(o => `<div class="jord st-${esc(o.status)}">
          <div class="jord-h"><b>#${o.id} \u00b7 ${o.qty}x ${esc(o.itemName)}</b><span class="jpill st-${esc(o.status)}">${o.status === 'crafting' ? `Crafting (~${o.hoursLeft}h)` : o.status === 'ready' ? 'Ready for Pickup' : o.status === 'delivered' ? 'Delivered' : 'Collected'}</span></div>
          <div class="jemp">From <a class="lk" ${goP(o.provider)}>${esc(o.provider)}</a>${o.businessSlug ? ` at <a class="lk" data-go="firm:${esc(o.businessSlug)}">${esc(o.business)}</a>` : ''} \u00b7 ${esc(o.town)}${o.severCommId ? ` \u00b7 <span class="jterm">SA Comm #${o.severCommId}</span>` : ''}</div>
          <div class="jord-f"><small>${o.totalGold.toLocaleString('en-GB')}g paid \u00b7 ${o.delivery === 'courier' ? 'Oculory Courier Delivery' : 'Collect in Person'}</small>
            ${o.status === 'ready' ? `<button class="pri sm" data-act="jobAct" data-a="collect" data-id="${o.id}">Collect Order</button>` : ''}</div>
        </div>`).join('')}${extComms.map(c => `<div class="jord st-${esc(c.status || 'crafting')}">
          <div class="jord-h"><b>SA #${c.id} \u00b7 ${c.count}x ${esc(c.itemName)}</b><span class="jpill yours">SeverActions \u00b7 ${esc(c.status || (c.hoursLeft <= 0 ? 'Ready' : `~${c.hoursLeft}h`))}</span></div>
          <div class="jemp">Crafter: <a class="lk" ${goP(c.crafter)}>${esc(c.crafter)}</a> \u00b7 Total ${Number(c.priceTotal || 0).toLocaleString('en-GB')}g${c.balanceDue ? ` (${Number(c.balanceDue).toLocaleString('en-GB')}g due on pickup)` : ' (paid)'}</div>
          <div class="jord-f"><small>${c.hoursLeft <= 0 ? 'Ready at crafter' : `~${c.hoursLeft}h remaining`}</small>
            <button class="sec sm" data-act="jobAct" data-a="sever_comm_remove" data-id="${c.id}">Clear</button></div>
        </div>`).join('')}</div>` : empty('No custom crafting orders placed yet. Open Craft & Services to commission weapons, armor, potions, or enchanted gear!')}
      </section>
    </div>`;
  } else {
    const mf = J.myFreelance || {};
    body = `<div class="jcols">
      <section class="card jsec">
        <h3>Your Self-Employed Profile <small>${mf.active ? 'Listed & Accepting Orders' : 'Inactive'}</small></h3>
        <p class="jnote">Register as a self-employed craftsperson, sellsword, mage, or specialist. NPCs across Skyrim will send you paid commissions directly here!</p>
        <form class="jform plain" data-form="jobFreelance">
          <label>Service Headline<input name="title" maxlength="64" value="${esc(mf.title || '')}" placeholder="e.g. Master Weaponsmith & Enchanter for Hire"></label>
          <div class="jfgrid" style="margin-top:8px">
            <label>Specialty<select name="category">${SVC_CATS.filter(x => x[0] !== 'all').map(([k, n]) => `<option value="${k}"${mf.category === k ? ' selected' : ''}>${n}</option>`).join('')}<option value="general"${mf.category === 'general' ? ' selected' : ''}>General Odd Jobs</option></select></label>
            <label>Base Rate (gold)<input name="rate" type="number" min="15" max="5000" value="${mf.rate || 150}"></label>
            <label>Base Town<input name="town" maxlength="48" value="${esc(mf.town || 'Whiterun')}"></label>
          </div>
          <label style="display:block;margin-top:8px">Bio &amp; Terms<textarea name="bio" rows="2" maxlength="240" placeholder="Describe what you craft, teach, or take on...">${esc(mf.bio || '')}</textarea></label>
          <div class="jrow" style="margin-top:10px;justify-content:space-between;flex-wrap:wrap;gap:8px">
            <label class="jchk"><input type="checkbox" name="active"${mf.active !== false ? ' checked' : ''}> Active in Self-Employed Directory</label>
            <label class="jchk"><input type="checkbox" name="advertise"> Advertise in [Trade] chat</label>
            <button class="pri">Save Profile</button>
          </div>
        </form>
        ${mf.completedJobs ? `<div class="jstats"><b>${mf.completedJobs}</b> orders completed \u00b7 <b>${(mf.earnedGold || 0).toLocaleString('en-GB')}g</b> earned</div>` : ''}
        <h4 style="margin-top:16px">Incoming Client Commissions <small>${openReqs.length} open</small></h4>
        ${(J.requests || []).length ? `<div class="jlist">${(J.requests || []).slice(0, 12).map(rq => `<div class="jord st-${esc(rq.status)}">
          <div class="jord-h"><b>${esc(rq.title)}</b><span class="jpill open">+${Number(rq.offerGold || 0).toLocaleString('en-GB')}g</span></div>
          <div class="jemp">Client: <a class="lk" ${goP(rq.client)}>${esc(rq.client)}</a> \u00b7 ${esc(rq.town)}${rq.itemName ? ` \u00b7 Needs ${rq.qty}x ${esc(rq.itemName)}` : ''}</div>
          <div class="jord-f"><small>Status: ${esc(rq.status)}</small>
            ${rq.status === 'open' ? `<div class="jacts"><button class="pri sm" data-act="jobAct" data-a="fulfillreq" data-id="${rq.id}">Deliver &amp; Claim Gold</button><button class="sec sm" data-act="jobAct" data-a="declinereq" data-id="${rq.id}">Decline</button></div>` : ''}</div>
        </div>`).join('')}</div>` : empty('No client commissions yet. Activate your Self-Employed profile and check back as Skyrim\u2019s days pass!')}
      </section>
      <section class="card jsec">
        <h3>Skyrim\u2019s Self-Employed &amp; Freelancers <small>${(J.freelancers || []).length} listed</small></h3>
        <div class="jlist">${(J.freelancers || []).map(f => `<div class="jfree">
          <div class="jsh">${av(f.owner, 42)}<div class="jshi">
            <div class="jbadges"><span class="jpill svc">${SVC_ICON[f.category] || '\uD83D\uDCBC'} ${esc(f.category)}</span><span class="jterm">${esc(f.town)}</span></div>
            <b ${f.you ? 'data-go="book:@you"' : goP(f.owner)} class="lk">${esc(f.owner)}${f.you ? ' (You)' : ''}</b>
            <div class="jemp">${esc(f.title)} \u00b7 from <b>${Number(f.rate || 0).toLocaleString('en-GB')}g</b></div>
          </div></div>
          <p class="jdesc">${esc(f.bio || '')}</p>
          <small style="opacity:.75">${f.completedJobs} completed contracts</small>
        </div>`).join('') || empty('No freelancers listed yet.')}</div>
      </section>
    </div>`;
  }

  return `<div class="jobs-p"><div class="jwrap">
    <header class="jhero">
      <div>
        <span class="jk">Skyrim Careers, Contracts &amp; Craft Exchange</span>
        <h1>Oculory Jobs &amp; Services</h1>
        <p>Permanent &amp; temporary contracts, self-employed specialists, and custom smithing, alchemy, enchanting, spell &amp; training services across all nine holds.</p>
      </div>
      <div class="jpurse"><small>Your Purse</small><b>${Number(J.playerGold || 0).toLocaleString('en-GB')}g</b>${shareBtnHtml('http://skyrim.net/jobs', 'Oculory Jobs & Services', 'jobs')}</div>
    </header>
    <nav class="jtabs">
      <button class="${jobTab === 'board' ? 'on' : ''}" data-act="jobTab" data-v="board">\uD83D\uDCBC Job Board <em>${openVacs.length}</em></button>
      <button class="${jobTab === 'services' ? 'on' : ''}" data-act="jobTab" data-v="services">\u2692\uFE0F Craft &amp; Services <em>${(J.services || []).length}</em></button>
      <button class="${jobTab === 'mine' ? 'on' : ''}" data-act="jobTab" data-v="mine">\uD83D\uDCE6 My Contracts &amp; Orders${activeOrders.length + myContracts.length ? ` <em>${activeOrders.length + myContracts.length}</em>` : ''}</button>
      <button class="${jobTab === 'freelance' ? 'on' : ''}" data-act="jobTab" data-v="freelance">\u2B50 Self-Employed${openReqs.length ? ` <em>${openReqs.length}</em>` : ''}</button>
    </nav>
    ${body}
  </div></div>`;
}
