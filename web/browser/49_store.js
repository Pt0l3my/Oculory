// ===================================================================================================================
// 2.9.7: Oculory Merchant Storefronts, Real Skyrim Vendor Inventories, 1-3 Day Distance Delivery,
// Automatic Receipt Ledgers (1,000/business, 100/NPC), Lost-in-Transit Refunds, and Resolution Center Trade Disputes:
//   - http://skyrim.net/store         : Storefront Directory, My Orders & Receipts, Network Receipt Ledger
//   - http://skyrim.net/store/<slug>  : Single Storefront Live Inventory, Staff/Owner distinction, & Store Receipts
// ===================================================================================================================
S.store = null;
S.storeDetails = {};
window.obStore = guard('obStore', a => { S.store = parse(a); changed('store'); });
window.obStoreDetail = guard('obStoreDetail', a => {
  const d = parse(a);
  if (d && d.slug) { S.storeDetails[lower(d.slug)] = d; changed('store'); }
});

let storeTab = 'stores';       // stores | orders | ledger
let storeTypeF = 'all';        // all | business | personal
let storeQuery = '';
let storeInvQuery = '';
let storeInvCat = 'all';
let storeRefundOpen = 0;       // receiptId with open refund/dispute composer

const ST_INV_CATS = [
  ['all', 'All items'],
  ['weapon', 'Weapons'],
  ['armour', 'Armor'],
  ['cloth', 'Clothing'],
  ['potion', 'Potions'],
  ['food', 'Food'],
  ['herb', 'Ingredients'],
  ['book', 'Books'],
  ['gem', 'Soul Gems'],
  ['thing', 'Misc']
];

function storeStatusMeta(st) {
  return {
    in_transit:       ['In Transit', 'st-transit'],
    delivered:        ['Delivered', 'st-ok'],
    lost:             ['Lost in Transit', 'st-lost'],
    issue:            ['Delivery Discrepancy', 'st-lost'],
    refund_requested: ['Refund Requested', 'st-req'],
    refunded:         ['Refunded', 'st-ok'],
    refund_rejected:  ['Refund Rejected', 'st-lost'],
    disputed:         ['Resolution Center Dispute', 'st-disp'],
    resolved_buyer:   ['Verdict: Buyer Won', 'st-ok'],
    resolved_seller:  ['Verdict: Seller Won', 'st-muted']
  }[st] || [st || 'Recorded', 'st-muted'];
}

function sellerRoleBadge(role, bizName) {
  if (bizName) {
    return `<span class="st-pill biz">${role === 'owner' ? 'Business Owner' : 'Business Employee'}</span>`;
  }
  return '<span class="st-pill pers">Personal / Self-Employed</span>';
}

function receiptCardHtml(rc) {
  const [stLbl, stCls] = storeStatusMeta(rc.status);
  const ik = rc.issueKind || '';
  const isPartial = ik === 'lost_partial' || ik === 'short_shipped';
  const isWrong = ik === 'wrong_item' || ik === 'swapped_order';
  const partialGold = isPartial && rc.missingQty > 0 ? Math.max(1, rc.missingQty * (rc.unitPrice || 1)) : (rc.totalGold || 0);
  const canRefund = rc.buyerIsPlayer && (rc.status === 'lost' || rc.status === 'issue' || (rc.status === 'in_transit' && (rc.remDays || 0) <= 0));
  const canReplace = rc.buyerIsPlayer && (rc.status === 'lost' || rc.status === 'issue');
  const canDispute = rc.buyerIsPlayer && !rc.disputeCaseId && (rc.status === 'refund_rejected' || rc.status === 'lost' || rc.status === 'issue' || rc.status === 'refund_requested');
  const canRespond = rc.sellerIsPlayer && rc.status === 'refund_requested';
  const etaInfo = rc.channel === 'direct'
    ? 'Direct Oculory Trade (instant)'
    : rc.status === 'in_transit'
      ? `${esc(rc.originHold)} \u2192 ${esc(rc.destHold)} \u00b7 ${rc.remDays > 0 ? rc.remDays + 'd remaining' : 'Arriving shortly'} (${rc.etaDays}d courier)`
      : `${esc(rc.originHold)} \u2192 ${esc(rc.destHold)} \u00b7 ${rc.etaDays}d courier`;
  let issueBanner = '';
  if (ik === 'lost_partial') {
    issueBanner = `<div class="st-alert warn">\u26A0\uFE0F <b>PARTIAL LOSS IN TRANSIT:</b> Ordered ${rc.qty} \u00d7 ${esc(rc.item)}, received <b>${rc.deliveredQty}</b> (<b>${rc.missingQty} missing</b>)${rc.lostReason ? ' \u2014 ' + esc(rc.lostReason) : ''}.</div>`;
  } else if (ik === 'short_shipped') {
    issueBanner = `<div class="st-alert warn">\u26A0\uFE0F <b>SHORT-SHIPPED BY MERCHANT:</b> Ordered ${rc.qty} \u00d7 ${esc(rc.item)}, sealed crate held only <b>${rc.deliveredQty}</b> (<b>${rc.missingQty} missing</b>).</div>`;
  } else if (ik === 'wrong_item') {
    issueBanner = `<div class="st-alert err">\u274C <b>WRONG ITEM SHIPPED:</b> Ordered ${esc(rc.item)} \u00d7${rc.qty}, received <b>${esc(rc.receivedItem || 'unknown item')} \u00d7${rc.receivedQty || 1}</b> instead.</div>`;
  } else if (ik === 'swapped_order') {
    issueBanner = `<div class="st-alert err">\uD83D\uDD00 <b>SWAPPED PARCEL:</b> Waybill addressed to <b>${esc(rc.swappedOwner || 'another customer')}</b> \u2014 received <b>${esc(rc.receivedItem || 'another parcel')} \u00d7${rc.receivedQty || 1}</b> instead of your ${esc(rc.item)} \u00d7${rc.qty}.</div>`;
  } else if (rc.lostReason) {
    issueBanner = `<div class="st-alert err">\u26A0\uFE0F <b>LOST IN TRANSIT:</b> ${esc(rc.lostReason)}</div>`;
  }
  const logs = (rc.log || []).slice(-4);
  return `<article class="card st-rcp" data-key="rcp:${rc.id}" data-rcp-code="${esc(rc.code || ('RCP-' + rc.id))}" data-store-slug="${esc(rc.storeSlug || '')}">
    <div class="st-rcp-h">
      <div class="st-rcp-id">
        <span class="st-code">${esc(rc.code || ('RCP-' + rc.id))}</span>
        <span class="st-pill ${stCls}">${esc(stLbl)}</span>
        <span class="st-pill chan">${rc.channel === 'direct' ? 'Direct Sale' : 'Store Order'}</span>
        ${sellerRoleBadge(rc.sellerRole, rc.businessName)}
      </div>
      <div class="st-price"><b>${Number(rc.totalGold || 0).toLocaleString('en-GB')}g</b><small>${rc.qty} \u00d7 ${Number(rc.unitPrice || 0).toLocaleString('en-GB')}g</small></div>
    </div>
    <div class="st-rcp-body">
      ${rc.pic ? `<img class="st-thumb" src="${picS(rc.pic)}" alt="">` : '<div class="st-thumb ph">\uD83D\uDCE6</div>'}
      <div class="st-rcp-info">
        <h4>${esc(rc.item)}${rc.qty > 1 ? ` \u00d7${rc.qty}` : ''}</h4>
        <div class="st-meta">
          Seller: <a class="lk" ${goP(rc.seller)}>${esc(rc.seller)}</a>${rc.businessName ? ` (<a class="lk" data-go="store:${esc(rc.storeSlug)}">${esc(rc.businessName)}</a>)` : ''}
          \u00b7 Buyer: <a class="lk" ${goP(rc.buyer)}>${esc(rc.buyer)}</a>
        </div>
        <div class="st-route">\uD83D\uDE9A ${etaInfo}</div>
        ${issueBanner}
        ${rc.sellerReply ? `<div class="st-alert"><b>${esc(rc.seller)}:</b> \u201C${esc(rc.sellerReply)}\u201D</div>` : ''}
        ${rc.disputeVerdict ? `<div class="st-alert ok">\u2696 <b>Verdict (${rc.disputeWinner === 'buyer' ? 'Buyer won' : rc.disputeWinner === 'split' ? '50/50 Split' : 'Seller won'}):</b> ${esc(rc.disputeVerdict)}${rc.refundedGold ? ` \u00b7 ${rc.refundedGold}g refunded` : ''}</div>` : ''}
        ${logs.length ? `<ul class="st-log">${logs.map(l => `<li><small>Day ${Number(l.day || 0).toFixed(1)}</small> ${esc(l.text)}</li>`).join('')}</ul>` : ''}
      </div>
    </div>
    ${storeRefundOpen === rc.id && canRefund ? `<form class="st-inline-f" data-form="storeRefund" data-id="${rc.id}" data-slug="${esc(rc.storeSlug || '')}">
      <input name="reason" maxlength="200" placeholder="Reason for refund request..." value="${esc(rc.issueDetail || 'Parcel was lost in transit and never delivered.')}">
      <button type="submit" class="pri sm">${isPartial ? `Submit Partial Refund (${partialGold}g)` : 'Submit Refund Request'}</button>
      <button type="button" class="sec sm" data-act="storeRefundToggle" data-id="0">Cancel</button>
    </form>` : ''}
    ${storeRefundOpen === -rc.id && canDispute ? `<form class="st-inline-f" data-form="storeDispute" data-id="${rc.id}" data-slug="${esc(rc.storeSlug || '')}">
      <input name="statement" maxlength="220" placeholder="Statement for moderator (Official Receipt ${esc(rc.code)} + Arrival Inspection Report attached)...">
      <button type="submit" class="pri sm">\u2696 Open Case in Resolution Center</button>
      <button type="button" class="sec sm" data-act="storeRefundToggle" data-id="0">Cancel</button>
    </form>` : ''}
    <div class="st-rcp-f">
      <div class="jacts">
        ${canRefund && isWrong ? `<button class="pri sm" data-act="storeAct" data-a="return_refund" data-id="${rc.id}" data-slug="${esc(rc.storeSlug || '')}">Return Wrong Item &amp; Refund (${rc.totalGold}g)</button>` : ''}
        ${canRefund && !isWrong ? `<button class="pri sm" data-act="storeRefundToggle" data-id="${rc.id}">${isPartial ? `Request Partial Refund (${partialGold}g)` : 'Request Refund'}</button>` : ''}
        ${canReplace ? `<button class="sec sm" data-act="storeAct" data-a="request_replacement" data-id="${rc.id}" data-slug="${esc(rc.storeSlug || '')}">${isWrong ? 'Return &amp; Request Replacement' : isPartial ? `Request Missing (${rc.missingQty}\u00d7)` : 'Request Replacement'}</button>` : ''}
        ${canRespond ? `<button class="pri sm" data-act="storeAct" data-a="refund_approve" data-id="${rc.id}" data-slug="${esc(rc.storeSlug || '')}">Approve Refund (${rc.requestedRefundGold || rc.totalGold}g)</button><button class="sec sm" data-act="storeAct" data-a="refund_reject" data-id="${rc.id}" data-slug="${esc(rc.storeSlug || '')}">Reject Refund</button>` : ''}
        ${canDispute ? `<button class="${rc.status === 'refund_rejected' ? 'pri' : 'sec'} sm" data-act="storeRefundToggle" data-id="${-rc.id}">\u2696 Open Dispute (Attach Receipt &amp; Inspection)</button>` : ''}
        ${rc.disputeCaseId ? `<button class="pri sm" data-go="case:${rc.disputeCaseId}">\u2696 View Resolution Case #${rc.disputeCaseId}</button>` : ''}
        ${rc.storeSlug ? `<button class="sec sm" data-go="store:${esc(rc.storeSlug)}">Visit Store</button>` : ''}
      </div>
      <small>${ago(rc.ms)}</small>
    </div>
  </article>`;
}

function pageStore(r) {
  const slugArg = r && r.slug ? r.slug : '';

  // ---- Single Storefront View (http://skyrim.net/store/<slug>) ------------------------------------------------------
  if (slugArg) {
    const d = S.storeDetails[lower(slugArg)];
    if (!d) {
      return `<div class="jobs-p st-p"><div class="jobs-in">
        <button class="sec" data-go="store:">\u2190 All Storefronts</button>
        ${empty('Checking Skyrim vendor chest and inventory...')}
      </div></div>`;
    }
    const items = d.items || [];
    const q = lower(storeInvQuery);
    const shown = items.filter(it => {
      if (storeInvCat !== 'all' && it.kind !== storeInvCat) return false;
      if (q && !lower(it.name + ' ' + it.kind).includes(q)) return false;
      return true;
    });
    const stInfo = d.stats || {};
    const embFake = { category: d.category || 'market', tagline: d.tagline || '' };
    return `<div class="jobs-p st-p"><div class="jobs-in">
      <div class="st-toprow">
        <button class="sec" data-go="store:">\u2190 All Storefronts</button>
        <div class="jacts">
          ${d.isBusiness && d.businessSlug ? `<button class="sec" data-go="firm:${esc(d.businessSlug)}">SkyBook Business Page</button>` : ''}
          <button class="sec" ${goP(d.seller)}>Seller Profile</button>
          ${shareBtnHtml(d.url, d.title + ' | Oculory Storefront', 'store')}
        </div>
      </div>

      <section class="st-banner">
        <div class="st-bhead">
          ${firmEmblem(embFake, true)}
          <div class="st-binfo">
            <div class="jbadges">
              ${sellerRoleBadge(d.sellerRole, d.isBusiness ? d.businessName : '')}
              <span class="st-pill eta">\uD83D\uDE9A Delivery: ${d.etaDays} ${d.etaDays === 1 ? 'day' : 'days'} (${esc(d.hold)} \u2192 ${esc(d.playerPlace)})</span>
              <span class="st-pill ${d.hasChest ? 'st-ok' : 'st-muted'}">${d.hasChest ? 'Live Vendor Chest' : 'Personal Stock'}</span>
              ${stInfo.strikes ? `<span class="st-pill st-lost">\u26A0\uFE0F ${stInfo.strikes} Moderator ${stInfo.strikes === 1 ? 'Strike' : 'Strikes'}</span>` : ''}
            </div>
            <h1>${esc(d.title)}</h1>
            <p>${esc(d.tagline || '')} \u00b7 Operated by <a class="lk" ${goP(d.seller)}>${esc(d.seller)}</a> (${d.isBusiness ? (d.sellerRole === 'owner' ? 'Business Owner' : 'Business Employee') : 'Independent / Self-Employed'}) \u00b7 ${esc(d.town)}</p>
          </div>
          <div class="st-bstats">
            <div><b>${items.length}</b><span>Items</span></div>
            <div><b>${stInfo.orders || 0}</b><span>Receipts</span></div>
            <div><b>${stInfo.delivered || 0}</b><span>Delivered</span></div>
            <div><b>${stInfo.lost || 0}</b><span>Lost</span></div>
          </div>
        </div>
        ${(d.staff || []).length > 1 ? `<div class="st-staff"><b>Business Roster:</b> ${(d.staff || []).map(st => `<span class="st-staff-p" ${goP(st.name)}>${av(st.name, 22)}<b>${esc(st.name)}</b><small>${st.isOwner ? 'Owner' : esc(st.role || 'Employee')}</small></span>`).join('')}</div>` : ''}
      </section>

      <div class="st-note">Every purchase automatically generates an official Oculory Receipt (${d.isBusiness ? 'up to 1,000 stored for this business' : 'up to 100 stored for this personal seller'}). Orders arrive in <b>${d.etaDays} in-game ${d.etaDays === 1 ? 'day' : 'days'}</b>. Lost parcels (${d.lostChancePct || 0}% base road risk) can be refunded or disputed in the <a class="lk" data-go="tab:cases">Resolution Center</a>.</div>

      <div class="jbar">
        <div class="jchips">${ST_INV_CATS.map(([k, lbl]) => `<button class="${storeInvCat === k ? 'on' : ''}" data-act="storeInvCat" data-v="${k}">${lbl}</button>`).join('')}</div>
        <form class="jq" data-form="storeInvSearch"><input name="q" value="${esc(storeInvQuery)}" placeholder="Search ${esc(d.title)} inventory..."></form>
      </div>

      <section class="st-sec">
        <h2>Store Inventory <small>${shown.length} of ${items.length} available</small></h2>
        <div class="st-invgrid">${shown.map(it => `<article class="card st-item" data-key="sti:${d.slug}:${it.form}">
          <div class="st-it-top">
            ${it.pic ? `<img class="st-thumb" src="${picS(it.pic)}" alt="">` : '<div class="st-thumb ph">\uD83D\uDCE6</div>'}
            <div class="st-it-info">
              <b>${esc(it.name)}</b>
              <div class="st-it-tags"><span class="st-pill chan">${esc(it.kind)}</span><span class="st-pill ${it.fromChest ? 'st-ok' : 'st-muted'}">Stock: ${it.stock}</span></div>
            </div>
            <div class="st-price"><b>${Number(it.price || 0).toLocaleString('en-GB')}g</b><small>each</small></div>
          </div>
          <form class="st-ord-f" data-form="storeOrder" data-slug="${esc(d.slug)}" data-formid="${it.form}">
            <label class="jqty">Qty <input name="qty" type="number" min="1" max="${Math.max(1, it.stock)}" value="1"></label>
            <button type="submit" class="pri sm">Order (${d.etaDays}d Delivery)</button>
          </form>
        </article>`).join('') || empty('No matching items currently in stock at this storefront.')}</div>
      </section>

      <section class="st-sec">
        <h2>Official Store Receipts <small>${(d.receipts || []).length} recent \u00b7 ${d.isBusiness ? '1,000 max per business' : '100 max per NPC'}</small></h2>
        <div class="st-rcplist">${(d.receipts || []).map(receiptCardHtml).join('') || empty('No receipts recorded for this storefront yet.')}</div>
      </section>
    </div></div>`;
  }

  // ---- Main Storefronts Directory, My Orders & Network Receipts View (http://skyrim.net/store) ----------------------
  const D = S.store;
  if (!D) return `<div class="jobs-p st-p"><div class="jobs-in">${empty('Opening Oculory Storefronts & Receipt Ledger...')}</div></div>`;
  if (!D.on) return `<div class="jobs-p st-p"><div class="jobs-in"><h1>\uD83C\uDFEA Oculory Storefronts</h1><p class="jnote">Storefronts are switched off (SKSE Menu: World chat &gt; Storefronts, delivery &amp; receipts).</p></div></div>`;

  const stores = D.stores || [], myOrders = D.myOrders || [], recent = D.recentReceipts || [];
  const q = lower(storeQuery);
  const shownStores = stores.filter(st => {
    if (storeTypeF === 'business' && !st.isBusiness) return false;
    if (storeTypeF === 'personal' && st.isBusiness) return false;
    if (q && !lower(st.title + ' ' + st.seller + ' ' + st.town + ' ' + st.hold + ' ' + st.tagline).includes(q)) return false;
    return true;
  });

  let body = '';
  if (storeTab === 'orders') {
    body = `<p class="jnote">Track your live courier deliveries (1\u20133 in-game days by hold distance), inspect official receipts, request refunds on lost parcels, or escalate rejected refunds to the Resolution Center.</p>
      <div class="st-rcplist">${myOrders.map(receiptCardHtml).join('') || empty('You have no store orders or direct trade receipts yet. Browse a storefront to place an order!')}</div>`;
  } else if (storeTab === 'ledger') {
    body = `<p class="jnote">Official Oculory Receipts recorded across Skyrim (stores up to ${D.maxBizReceipts || 1000} receipts per business and ${D.maxNpcReceipts || 100} per personal seller, covering both storefront orders and direct Trade card sales).</p>
      <div class="st-rcplist">${recent.map(receiptCardHtml).join('') || empty('No network receipts recorded yet.')}</div>`;
  } else {
    body = `<div class="jbar">
      <div class="jchips">
        <button class="${storeTypeF === 'all' ? 'on' : ''}" data-act="storeType" data-v="all">All Stores (${stores.length})</button>
        <button class="${storeTypeF === 'business' ? 'on' : ''}" data-act="storeType" data-v="business">Businesses (${stores.filter(x => x.isBusiness).length})</button>
        <button class="${storeTypeF === 'personal' ? 'on' : ''}" data-act="storeType" data-v="personal">Personal / Self-Employed (${stores.filter(x => !x.isBusiness).length})</button>
      </div>
      <form class="jq" data-form="storeSearch"><input name="q" value="${esc(storeQuery)}" placeholder="Search stores, merchants, towns..."></form>
    </div>
    <div class="jgrid">${shownStores.map(st => `<article class="card st-card" data-key="st:${esc(st.slug)}">
      <div class="jsh">
        ${firmEmblem({ category: st.category || 'market', tagline: st.tagline || '' }, false)}
        <div class="jshi">
          <div class="jbadges">
            ${st.isBusiness ? '<span class="st-pill biz">Business Store</span>' : '<span class="st-pill pers">Personal Stall</span>'}
            <span class="st-pill eta">\uD83D\uDE9A ${st.etaDays}d</span>
            ${st.hasChest ? '<span class="st-pill st-ok">Chest Stock</span>' : ''}
            ${st.strikes ? `<span class="st-pill st-lost">\u26A0 ${st.strikes}</span>` : ''}
          </div>
          <h3>${esc(st.title)}</h3>
          <div class="jemp">${esc(st.town)} \u00b7 ${st.isBusiness ? 'Run by' : 'Seller:'} <a class="lk" ${goP(st.seller)}>${esc(st.seller)}</a></div>
        </div>
      </div>
      <p class="jdesc">${esc(st.tagline || '')}</p>
      <div class="jfoot">
        <div class="jacts">
          <button class="pri sm" data-go="store:${esc(st.slug)}">Browse Store \u2192</button>
          ${st.isBusiness && st.businessSlug ? `<button class="sec sm" data-go="firm:${esc(st.businessSlug)}">SkyBook</button>` : ''}
        </div>
        <small>${plural(st.receiptCount || 0, 'receipt')}</small>
      </div>
    </article>`).join('') || empty('No matching storefronts found.')}</div>`;
  }

  return `<div class="jobs-p st-p"><div class="jobs-in">
    <div class="rc-hero">
      <div>
        <h1>\uD83C\uDFEA Oculory Storefronts &amp; Delivery</h1>
        <p>Browse real Skyrim merchant chests and personal stalls, order items with 1\u20133 day courier delivery from your current hold (<b>${esc(D.playerPlace || 'Skyrim')}</b>), and keep automatic official receipts (${D.maxBizReceipts || 1000}/business, ${D.maxNpcReceipts || 100}/NPC) backed by the Resolution Center.</p>
      </div>
      <div class="rc-hero-act">
        <button class="sec" data-go="tab:cases">\u2696 Resolution Center</button>
        <small>${D.activeCount || 0} in transit \u00b7 ${D.lostCount || 0} issues</small>
      </div>
    </div>
    <div class="jtabs">
      <button class="${storeTab === 'stores' ? 'on' : ''}" data-act="storeTab" data-v="stores">\uD83C\uDFEA Browse Stores <small>${stores.length}</small></button>
      <button class="${storeTab === 'orders' ? 'on' : ''}" data-act="storeTab" data-v="orders">\uD83D\uDCE6 My Orders &amp; Receipts <small>${myOrders.length}${D.lostCount ? ` \u00b7 ${D.lostCount}!` : ''}</small></button>
      <button class="${storeTab === 'ledger' ? 'on' : ''}" data-act="storeTab" data-v="ledger">\uD83E\uDDFE Network Receipts Ledger <small>${recent.length}</small></button>
    </div>
    ${body}
  </div></div>`;
}

// Embedded storefront & receipts card for SkyBook Business pages (43_work.js)
function firmStoreHtml(f) {
  const bSlug = f.slug || slug(f.name);
  const rcps = S.store && S.store.recentReceipts
    ? S.store.recentReceipts.filter(r => lower(r.businessSlug || '') === lower(bSlug)).slice(0, 4)
    : [];
  return `<section class="card st-firmbox">
    <div class="st-fb-h">
      <div>
        <h5>\uD83C\uDFEA Live Storefront &amp; Official Receipts</h5>
        <p class="jnote" style="margin:4px 0 0">Inspect ${esc(f.name)}\u2019s live Skyrim vendor inventory and place 1\u20133 day courier orders with automatic receipt protection.</p>
      </div>
      <button class="pri" data-go="store:${esc(bSlug)}">Open Live Store \u2192</button>
    </div>
    ${rcps.length ? `<div class="st-rcplist" style="margin-top:10px">${rcps.map(receiptCardHtml).join('')}</div>` : ''}
  </section>`;
}
