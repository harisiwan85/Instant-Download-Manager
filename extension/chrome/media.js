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
  const ytCache = new Map();

  function idFromHref(href) {
    try {
      const u = new URL(href, location.href);
      if (u.pathname === '/watch') return u.searchParams.get('v') || '';
      const m = u.pathname.match(/^\/(shorts|embed|live|v)\/([A-Za-z0-9_-]{6,})/);
      if (m) return m[2];
    } catch (e) {}
    return '';
  }

  function ytVideoId() {
    try {
      const u = new URL(location.href);
      const h = u.hostname.replace(/^(www|m|music)\./, '');
      if (h === 'youtu.be') return u.pathname.split('/')[1] || '';
      if (h === 'youtube.com' || h === 'youtube-nocookie.com') return idFromHref(location.href);
    } catch (e) {}
    return '';
  }

  function findVideoId(el) {
    const fromUrl = ytVideoId();
    if (fromUrl) return fromUrl;
    try {
      const card = el.closest && el.closest('ytd-rich-item-renderer, ytd-video-renderer, ytd-grid-video-renderer, ytd-compact-video-renderer, ytd-reel-item-renderer, ytd-playlist-video-renderer, ytd-watch-next-secondary-results-renderer');
      if (card) {
        const a = card.querySelector('a[href*="watch?v="], a[href*="/shorts/"]');
        if (a) {
          const id = idFromHref(a.href);
          if (id) return id;
        }
      }
      let n = el;
      for (let i = 0; i < 12 && n && n.querySelectorAll; i++, n = n.parentElement) {
        if (n.querySelectorAll('video').length > 1) break;
        if (n.tagName === 'A' && n.href) {
          const id = idFromHref(n.href);
          if (id) return id;
        }
        const a = n.querySelector('a[href*="watch?v="], a[href*="/shorts/"]');
        if (a) {
          const id = idFromHref(a.href);
          if (id) return id;
        }
      }
    } catch (e) {}
    return '';
  }

  function ytFileName(title, mime) {
    const name = (title || 'video').replace(/[\\/:*?"<>|\r\n\t]+/g, ' ').replace(/\s+/g, ' ').trim().slice(0, 120) || 'video';
    const ext = /webm/i.test(mime || '') ? '.webm' : (/3gpp/i.test(mime || '') ? '.3gp' : '.mp4');
    return name + ext;
  }

  const YT_CLIENTS = [
    { name: 'ANDROID_VR', version: '1.60.19', id: '28', extra: { androidSdkVersion: 32, osName: 'Android', osVersion: '12L', deviceMake: 'Oculus', deviceModel: 'Quest 3' } },
    { name: 'WEB', version: '2.20241201.00.00', id: '1', extra: {} },
    { name: 'ANDROID', version: '20.10.38', id: '3', extra: { androidSdkVersion: 34, osName: 'Android', osVersion: '14' } },
    { name: 'IOS', version: '20.10.4', id: '5', extra: { deviceMake: 'Apple', deviceModel: 'iPhone16,2', osName: 'iPhone', osVersion: '18.1.0.22B83' } },
  ];

  async function ytPlayer(vid, cl) {
    const client = Object.assign({ clientName: cl.name, clientVersion: cl.version, hl: 'en', gl: 'US' }, cl.extra);
    try {
      const r = await fetch('https://www.youtube.com/youtubei/v1/player?prettyPrint=false', {
        method: 'POST',
        credentials: 'include',
        headers: {
          'Content-Type': 'application/json',
          'X-YouTube-Client-Name': cl.id,
          'X-YouTube-Client-Version': cl.version,
        },
        body: JSON.stringify({ context: { client }, videoId: vid, contentCheckOk: true, racyCheckOk: true }),
      });
      if (!r.ok) return null;
      return await r.json();
    } catch (e) {
      return null;
    }
  }

  function diag(info) {
    try {
      const data = Object.assign({ ts: new Date().toISOString(), version: chrome.runtime.getManifest().version, page: location.href.slice(0, 120) }, info);
      chrome.runtime.sendMessage({ action: 'diag', data }, () => { try { void chrome.runtime.lastError; } catch (e) {} });
    } catch (e) {}
  }

  async function resolveYouTube(vid) {
    if (!vid) return null;
    const c = ytCache.get(vid);
    if (c && c.exp > Date.now()) return c;
    const results = [];
    for (const cl of YT_CLIENTS) {
      const d = await ytPlayer(vid, cl);
      if (!d) { results.push({ client: cl.name, error: 'request failed' }); continue; }
      const ps = d.playabilityStatus || {};
      const fmts = (d.streamingData && d.streamingData.formats) || [];
      const afmts = (d.streamingData && d.streamingData.adaptiveFormats) || [];
      let best = null;
      for (const f of fmts) {
        if (!f || !f.url) continue;
        const h = f.height || 0, br = f.bitrate || 0;
        if (!best || h > (best.height || 0) || (h === (best.height || 0) && br > (best.bitrate || 0))) best = f;
      }
      if (!best) {
        results.push({
          client: cl.name, status: ps.status || '', reason: ps.reason || '',
          formats: fmts.length, urlFormats: fmts.filter((f) => f && f.url).length, cipherFormats: fmts.filter((f) => f && f.signatureCipher).length,
          adaptive: afmts.length, adaptiveUrl: afmts.filter((f) => f && f.url).length, adaptiveCipher: afmts.filter((f) => f && f.signatureCipher).length,
        });
        continue;
      }
      const title = (d.videoDetails && d.videoDetails.title) || vid;
      const out = { url: best.url, filename: ytFileName(title, best.mimeType), exp: Date.now() + 20 * 60 * 1000 };
      ytCache.set(vid, out);
      diag({ vid, ok: true, client: cl.name, results });
      return out;
    }
    diag({ vid, ok: false, results });
    return null;
  }

  try {
    chrome.runtime.onMessage.addListener((msg, sender, sendResponse) => {
      if (msg && msg.action === 'resolveYoutube') {
        resolveYouTube(ytVideoId()).then((yt) => sendResponse(yt ? { ok: true, url: yt.url, filename: yt.filename } : { ok: false }));
        return true;
      }
      return false;
    });
  } catch (e) {}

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
    const vid = findVideoId(el);
    e.url = url;
    e.filename = '';
    showPanel(el, e);
    if (vid) {
      resolveYouTube(vid).then((yt) => {
        if (!yt) return;
        e.url = yt.url;
        e.filename = yt.filename;
      });
      return;
    }
    if (!url) {
      try {
        chrome.runtime.sendMessage({ action: 'getMedia' }, (resp) => {
          if (!resp || !resp.ok || !resp.url) return;
          e.url = resp.url;
          e.filename = resp.filename || '';
        });
      } catch (err) {}
    }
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
      .btn { display:flex; align-items:center; gap:7px; padding:6px 12px 6px 7px; border-radius:8px;
             background:linear-gradient(135deg, #0b84ff 0%, #23a8ff 42%, #ffd21f 100%); color:#0b2545;
             font:700 12px "Segoe UI", system-ui, sans-serif; letter-spacing:0.1px;
             cursor:pointer; user-select:none; box-shadow:0 3px 12px rgba(0,0,0,0.4), 0 0 0 1px rgba(255,255,255,0.55) inset;
             border:1px solid rgba(255,255,255,0.75); text-shadow:0 1px 0 rgba(255,255,255,0.35); }
      .btn:hover { background:linear-gradient(135deg, #1a94ff 0%, #3cb8ff 42%, #ffe14d 100%); box-shadow:0 4px 16px rgba(0,0,0,0.45), 0 0 0 1px rgba(255,255,255,0.7) inset; }
      .btn:active { transform:translateY(1px); }
      .ic { width:20px; height:20px; display:block; border-radius:5px; flex:0 0 auto; box-shadow:0 1px 3px rgba(0,0,0,0.3); }
    `;
    root.appendChild(style);
    const btn = document.createElement('div');
    btn.className = 'btn';
    let iconUrl = '';
    try { iconUrl = chrome.runtime.getURL('icons/icon32.png'); } catch (err) {}
    try { btn.title = 'Instant Download Manager ' + chrome.runtime.getManifest().version; } catch (err) {}
    const img = document.createElement('img');
    img.className = 'ic';
    img.alt = '';
    img.src = iconUrl;
    const label = document.createElement('span');
    btn.appendChild(img);
    btn.appendChild(label);
    root.appendChild(btn);
    (document.documentElement || document.body).appendChild(host);
    const e = { host, btn, label, url: '', filename: '', visible: false, timer: 0 };
    btn.addEventListener('click', (ev) => {
      ev.preventDefault();
      ev.stopPropagation();
      const reset = () => { if (e.visible) label.textContent = el.tagName === 'AUDIO' ? 'Download audio' : 'Download video'; };
      const send = (url, filename) => {
        if (!url) { label.textContent = 'No video found'; setTimeout(reset, 1500); return; }
        try {
          chrome.runtime.sendMessage({ action: 'download', url, filename: filename || '', referrer: location.href, fromMedia: true }, (resp) => {
            let err = false;
            try { err = !!chrome.runtime.lastError; } catch (e) { err = true; }
            if (err) label.textContent = 'Refresh page';
            else if (!resp || !resp.ok) label.textContent = 'Failed';
            else label.textContent = 'Sent';
            setTimeout(reset, 1500);
          });
        } catch (err) {
          label.textContent = 'Refresh page';
          setTimeout(reset, 1500);
        }
      };
      const fallback = () => {
        try {
          chrome.runtime.sendMessage({ action: 'getMedia' }, (resp) => {
            if (resp && resp.ok && resp.url) send(resp.url, resp.filename || '');
            else send('', '');
          });
        } catch (err) { send('', ''); }
      };
      const url = e.url || mediaUrl(el);
      const vid = findVideoId(el);
      diag({ click: true, vid, eUrl: e.url ? e.url.slice(0, 80) : '', mediaUrl: url ? url.slice(0, 80) : '' });
      if (url) { send(url, e.filename); return; }
      if (vid) {
        resolveYouTube(vid).then((yt) => {
          if (yt) { send(yt.url, yt.filename); return; }
          label.textContent = 'Failed';
          setTimeout(reset, 1500);
        });
        return;
      }
      fallback();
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
