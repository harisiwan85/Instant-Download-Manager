(function () {
  let enabled = true;
  let panelOn = true;

  function loadSettings() {
    try {
      chrome.storage.local.get({ enabled: true, mediaPanel: true }, (s) => {
        enabled = s.enabled !== false;
        panelOn = s.mediaPanel !== false;
        if (!enabled || !panelOn) hideAll();
      });
    } catch (e) {}
  }
  loadSettings();
  try { chrome.storage.onChanged.addListener(loadSettings); } catch (e) {}

  const entries = new Map();

  function mediaUrl(el) {
    let u = el.currentSrc || el.src || '';
    if (!u) {
      const src = el.querySelector && el.querySelector('source[src]');
      if (src) u = src.src || src.getAttribute('src') || '';
    }
    if (!u) return '';
    if (!/^https?:/i.test(u)) return '';
    return u;
  }

  function hideAll() {
    for (const [, e] of entries) {
      if (e.host) e.host.style.display = 'none';
      e.visible = false;
    }
  }

  function place(el, e) {
    const r = el.getBoundingClientRect();
    if (r.width < 80 || r.height < 40) { e.host.style.display = 'none'; return; }
    const w = e.host.offsetWidth || 150;
    let left = r.right - w - 8;
    let top = r.top + 8;
    if (left < 4) left = 4;
    if (top < 4) top = 4;
    e.host.style.left = left + 'px';
    e.host.style.top = top + 'px';
  }

  function showPanel(el, e) {
    e.label.textContent = el.tagName === 'AUDIO' ? 'Download audio' : 'Download video';
    e.host.style.display = 'block';
    e.visible = true;
    place(el, e);
  }

  function show(el, e) {
    if (!enabled || !panelOn) return;
    const url = mediaUrl(el);
    if (url) { e.url = url; showPanel(el, e); return; }
    try {
      chrome.runtime.sendMessage({ action: 'getMedia' }, (resp) => {
        if (!resp || !resp.ok || !resp.url) return;
        if (!el.matches(':hover') && !e.btn.matches(':hover')) return;
        e.url = resp.url;
        showPanel(el, e);
      });
    } catch (err) {}
  }

  function hide(el, e) {
    e.host.style.display = 'none';
    e.visible = false;
  }

  function makeEntry(el) {
    const host = document.createElement('div');
    host.style.cssText = 'position:fixed;z-index:2147483647;display:none;';
    const root = host.attachShadow ? host.attachShadow({ mode: 'open' }) : host;
    const style = document.createElement('style');
    style.textContent = `
      .btn { display:flex; align-items:center; gap:6px; padding:6px 10px; border-radius:6px;
             background:rgba(24,28,36,0.92); color:#fff; font:600 12px "Segoe UI", system-ui, sans-serif;
             cursor:pointer; user-select:none; box-shadow:0 2px 8px rgba(0,0,0,0.35); border:1px solid rgba(255,255,255,0.18); }
      .btn:hover { background:#0b57d0; }
      .ic { width:14px; height:14px; display:inline-block; }
    `;
    root.appendChild(style);
    const btn = document.createElement('div');
    btn.className = 'btn';
    btn.innerHTML = '<svg class="ic" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2.4" stroke-linecap="round" stroke-linejoin="round"><path d="M12 3v12"/><path d="M7 11l5 5 5-5"/><path d="M5 21h14"/></svg><span></span>';
    const label = btn.querySelector('span');
    root.appendChild(btn);
    (document.documentElement || document.body).appendChild(host);
    const e = { host, btn, label, url: '', visible: false, timer: 0 };
    btn.addEventListener('click', (ev) => {
      ev.preventDefault();
      ev.stopPropagation();
      const url = mediaUrl(el) || e.url;
      if (!url) return;
      try {
        chrome.runtime.sendMessage({ action: 'download', url, referrer: location.href }, () => {});
      } catch (err) {}
      label.textContent = 'Sent';
      setTimeout(() => { if (e.visible) label.textContent = el.tagName === 'AUDIO' ? 'Download audio' : 'Download video'; }, 1200);
    });
    btn.addEventListener('mouseenter', () => { clearTimeout(e.timer); });
    btn.addEventListener('mouseleave', () => {
      e.timer = setTimeout(() => { if (!el.matches(':hover')) hide(el, e); }, 250);
    });
    el.addEventListener('mouseenter', () => { clearTimeout(e.timer); show(el, e); });
    el.addEventListener('mouseleave', () => {
      e.timer = setTimeout(() => { if (!e.btn.matches(':hover')) hide(el, e); }, 250);
    });
    el.addEventListener('loadedmetadata', () => { if (e.visible) show(el, e); });
    return e;
  }

  function scan() {
    const media = document.querySelectorAll('video, audio');
    for (const el of media) {
      if (!entries.has(el)) entries.set(el, makeEntry(el));
    }
    for (const [el, e] of entries) {
      if (!el.isConnected) {
        if (e.host && e.host.parentNode) e.host.parentNode.removeChild(e.host);
        entries.delete(el);
      }
    }
  }

  function reposition() {
    for (const [el, e] of entries) if (e.visible) place(el, e);
  }
  window.addEventListener('scroll', reposition, true);
  window.addEventListener('resize', reposition, true);

  scan();
  let scanTimer = 0;
  const mo = new MutationObserver(() => {
    if (scanTimer) return;
    scanTimer = setTimeout(() => { scanTimer = 0; scan(); }, 300);
  });
  if (document.documentElement) {
    mo.observe(document.documentElement, { childList: true, subtree: true });
  }
})();
