let enabled = true;
let bypassKey = 'Alt';
let excluded = '';
let deleteHeld = false;
let allowed = null;

function loadSettings() {
  try {
    chrome.storage.local.get({ enabled: true, bypassKey: 'Alt', excluded: '' }, (s) => {
      enabled = s.enabled !== false;
      bypassKey = s.bypassKey || 'Alt';
      excluded = s.excluded || '';
    });
  } catch (e) {}
}
loadSettings();
try { chrome.storage.onChanged.addListener(loadSettings); } catch (e) {}

function refreshRules() {
  try {
    if (!hasContext()) { allowed = null; return; }
    chrome.runtime.sendMessage({ action: 'rules' }, (resp) => {
      let ok = false;
      try { ok = !chrome.runtime.lastError && resp && resp.ok; } catch (e) {}
      if (!ok) { allowed = null; return; }
      const set = new Set();
      for (const t of String(resp.types || '').split(/[\s,]+/)) {
        const e = t.replace(/^\./, '').toLowerCase().trim();
        if (e) set.add(e);
      }
      allowed = set;
    });
  } catch (e) { allowed = null; }
}
refreshRules();
setInterval(() => { if (document.visibilityState !== 'hidden') refreshRules(); }, 30000);
document.addEventListener('visibilitychange', () => { if (!document.hidden) refreshRules(); }, true);

document.addEventListener('keydown', (e) => { if (e.key === 'Delete') deleteHeld = true; }, true);
document.addEventListener('keyup', (e) => { if (e.key === 'Delete') deleteHeld = false; }, true);

function bypassed(e) {
  if (bypassKey === 'Alt' && e.altKey) return true;
  if (bypassKey === 'Ctrl' && e.ctrlKey) return true;
  if (bypassKey === 'Shift' && e.shiftKey) return true;
  if (bypassKey === 'Delete' && deleteHeld) return true;
  return false;
}

function isExcluded(ext) {
  if (!excluded) return false;
  return excluded.split(/[\s,]+/).map((x) => x.replace(/^\./, '').toLowerCase()).filter(Boolean).includes(ext);
}

const TLD_LIKE = new Set(('com net org edu gov mil int info biz name pro app dev io co ai id web site online store shop tech cloud xyz me tv us uk ca au de fr jp cn in sg my ru br nl eu asia mobi travel news blog page live link email design space world today life group team digital studio agency software systems solutions network media health finance money market watch video music photo host hosting domain website click wiki work zone top vip club art run chat fun help lol icu buzz monster quest rest cam win bid loan date review trade science party racing cricket fyi one two plus moe best new now so ee to cc').split(' '));

function hasContext() {
  try { return !!(chrome.runtime && chrome.runtime.id); } catch (e) { return false; }
}

function extOf(href) {
  try {
    const base = (new URL(href).pathname.split('/').pop() || '');
    const dot = base.lastIndexOf('.');
    if (dot <= 0 || dot === base.length - 1) return '';
    const ext = base.slice(dot + 1).toLowerCase();
    if (TLD_LIKE.has(ext)) return '';
    return ext;
  } catch (e) { return ''; }
}

document.addEventListener('click', (e) => {
  try {
    if (!enabled || e.defaultPrevented || e.button !== 0 || e.ctrlKey || e.shiftKey || e.altKey || e.metaKey) return;
    if (bypassed(e)) return;
    const a = e.target && e.target.closest ? e.target.closest('a[href]') : null;
    if (!a) return;
    const href = a.href;
    if (!/^https?:/i.test(href)) return;
    const ext = extOf(href);
    if (!ext || !allowed || !allowed.has(ext)) return;
    if (isExcluded(ext)) return;
    if (!hasContext()) return;
    e.preventDefault();
    e.stopPropagation();
    try {
      chrome.runtime.sendMessage({ action: 'download', url: href, referrer: location.href }, (resp) => {
        let ok = false;
        try { ok = !chrome.runtime.lastError && resp && resp.ok; } catch (err) {}
        if (!ok) window.location.href = href;
      });
    } catch (err) {
      window.location.href = href;
    }
  } catch (err) {}
}, true);
