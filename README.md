<p align="center">
  <img src="assets/app-256.png" width="128" height="128" alt="Instant Download Manager icon">
</p>

<h1 align="center">Instant Download Manager</h1>

<p align="center"><strong>A fast, native download manager for Windows</strong> — multi-connection HTTP/HTTPS downloads, a built-in BitTorrent engine, browser integration, and a modern Win32 interface with light and dark themes.</p>

![Platform](https://img.shields.io/badge/platform-Windows%2010%2F11%20x64-0078D6?logo=windows&logoColor=white)
![Language](https://img.shields.io/badge/language-C%2B%2B17-00599C?logo=cplusplus&logoColor=white)
![UI](https://img.shields.io/badge/UI-Win32%20%2B%20GDI%2B-4B8BBE)
![Build](https://img.shields.io/badge/build-Zig%200.13.0-F7A41D?logo=zig&logoColor=white)
![Size](https://img.shields.io/badge/binary-~3%20MB-brightgreen)

---

## Screenshots

| Light theme | Dark theme |
| --- | --- |
| ![Main window, light](docs/screenshots/01_main_light.png) | ![Main window, dark](docs/screenshots/02_main_dark.png) |

| Add URL | Options |
| --- | --- |
| ![Add URL dialog](docs/screenshots/03_add_url.png) | ![Options dialog](docs/screenshots/04_options_general.png) |

| File Properties | Find file |
| --- | --- |
| ![File Properties dialog](docs/screenshots/05_file_properties.png) | ![Find file dialog](docs/screenshots/06_find.png) |

| Scheduler | Sites Logins |
| --- | --- |
| ![Scheduler dialog](docs/screenshots/07_scheduler.png) | ![Sites Logins options](docs/screenshots/08_options_logins.png) |

**Compact toolbar (View → Toolbar → Small Buttons)**

![Small toolbar](docs/screenshots/09_toolbar_small.png)

---

## Features

### HTTP / HTTPS downloads

- Multi-connection downloads (up to 64 connections per file, 8 by default) over Windows' built-in WinHTTP, with per-segment `Range` requests.
- Automatic file size detection, resume support (`Accept-Ranges` / `Content-Range`), single-connection fallback for servers without range support, and file names from `Content-Disposition` or the URL.
- Pause, resume, stop all, redownload, remove, **remove with files** (Recycle Bin or permanent delete, with confirmation), delete completed, and delete missing files.
- Per-segment resume state is saved to disk and restored after restarting the app.
- Queues (a main queue plus custom queues), concurrent download limits, start/stop queue, and move/add to queue.
- Scheduler: start and stop at chosen times and days, start when the app opens, automatic retry, open file when done, exit or shut down the computer when finished.
- Global speed limiter (KB/s) and download limits (MB per hour).
- Automatic retries on connection failure, Basic authentication, HTTP/SOCKS proxy, and per-host site logins.
- Automatic categories by file extension with per-category folders.
- **Link grabber** — fetch a page, extract links (`href`, `src`, plain URLs), filter by file type, pick links, and queue them.
- **Batch download** — URL templates with `*` wildcards (numeric ranges with padding) or plain URL lists.
- Clipboard monitor, drag & drop (URL text, `.txt` lists, `.torrent` files), command-line URLs, and single-instance hand-off.
- Export/import URL lists (text file or clipboard) and full download-list backups.
- Download statistics, notification sounds, start with Windows, and automatic settings saving.

### BitTorrent

- A complete BitTorrent engine built into the app — no external program required. Reads `.torrent` files and `magnet:?xt=urn:btih:...` links.
- HTTP/HTTPS trackers (WinHTTP) and UDP trackers (BEP 15), a basic DHT (bootstrap routers, `get_peers`, `announce_peer`, answering `ping`/`find_node`/`get_peers`/`announce_peer`), Local Service Discovery (multicast `239.192.152.143:6771`), and magnet metadata exchange via `ut_metadata`.
- Peer wire protocol: handshake, extended handshake, bitfield/have, interested/unchoke, request/piece (16 KB blocks), upload to other peers, keep-alive, and incoming connections through a listener port (6881 by default, configurable).
- SHA-1 verification per piece, file priorities (Normal / High / Maximum / Skip), **Download in order** mode, piece-map resume (`.tmap`) and file selection (`.tsel`) stored in the state folder.
- Seeding after completion with share-ratio limit, seeding time limit, upload limit (KB/s), and maximum peers per torrent.
- Torrent progress bars follow downloaded bytes in both the download list and the progress window; the progress window's segment map shows the torrent piece map.
- **Add Torrent** dialog: source (`.torrent` file or magnet) with Browse and **Look up** / **Stop**, lookup status with spinner and elapsed seconds, file search box, tree list of files with checkboxes, size and priority, Select all / Select none / Excluded names..., selection summary, Save to + Browse, Create a folder for this torrent, Rename, Files go to, Download in order, and Download Now / Later / Cancel. For magnets, **Download Now** and **Later** stay clickable while metadata is being fetched: the torrent is added to the list immediately and its metadata is resolved in the background.
- Torrent progress window: status summary (status, size, downloaded, transfer rate, uploaded + share ratio, peers/seeds, time left, save folder), progress bar, and **Files** (select files and priorities), **Peers** (address, client, received, sent), **Trackers**, **Pieces** (piece map), and **General** (info hash, piece count, peers, seeds, ratio, uploaded, downloaded, folder, port) tabs.
- Options → **Torrent**: accept incoming connections, torrent port, DHT, LSD, keep sharing after completion, share ratio limit, seeding time limit, upload limit, maximum peers, Download in order, Create a folder for each torrent, and excluded file names.

### Interface

- Modern main window with a native Windows title bar (minimize/maximize/close, dark title bar following the theme), a **native Win32 menu bar** (Tasks, File, Downloads, View, Help — including queue submenus, Export/Import, Speed Limiter, and checkable items), a 12-button toolbar plus Preview, a Categories panel, the download list, a status bar, and toast notifications.
- Light and dark themes (follow Windows, or force dark via **View → Always dark**).
- **View → Toolbar** submenu with **Large Buttons** (icon + label) and **Small Buttons** (compact icon-only toolbar), plus **Customize...**; the choice is saved in settings.
- Download list columns: Source (Web/Torrent chip), File Name, Q, Size, Status (icon + progress bar), Time left, Transfer rate, **Last Try Date**, **Description**, Upload speed, Peers, Share ratio, and more that can be enabled from **Customize URL List**. Rows are compact (24 px) with semibold text; torrent items show a **Seeding** status with its own icon.
- Sort by clicking headers, filter per column with the funnel icon, search with the native **Find file** dialog (Ctrl+F: keyword, scope File name / Description / Site name-Download link-Parent web page-Referer, Match case, Match whole string only; F3 = Find Next), resize columns by dragging or double-clicking the column border, multi-select (Ctrl/Shift), right-click context menu, and open file/folder.
- Double-clicking a row opens **File Properties**; Enter opens the file (complete) or its progress window.
- Preview pane (Alt+P), Mini mode, and a tray icon (Show/Exit menu). With the tray icon enabled, closing the window keeps the app running in the notification area; **Keep running when closing the window** also works without the tray icon. Use the tray menu's **Exit** to quit completely.
- Native Win32 dialogs (separate dialog windows with native controls: tab control, checkboxes, edits, combo boxes, list views, buttons):
  - **Options** — 12 tabs: General, File types, Save to, Downloads, Connection, Remote, Proxy / Socks, Sites Logins, Sounds, Regional, Archives, Torrent.
  - **Add URL** — Address + history combo, **Use authorization** group with Login/Password, **Add the page's files instead of the page**, OK/Cancel, inline `Invalid address` error, clipboard prefill, Enter = OK, Esc = Cancel, Up/Down history navigation.
  - **Download File Info** — URL, Category + `+` new category, Save to + `...` Save As, File name, **Remember this path for "X" category** group, Description, Server, right column with file-type icon + size + `Free: ...` + Preview, **Download Later**, **Start Download** (default, Enter), **Cancel** (Esc); size, name, and resume support are probed in the background.
  - **File Properties** — file-type icon + bold file name, Type, Status, Size (`180.00 MB (188743680 Bytes)`), Server, Save To + **Move**, Address, Description, The web page from which this file was obtained, Referer, Login, Password, Time taken, Average speed, and **Open folder**, **Copy URL**, **Open**, **OK** buttons. Address/Referer/Login/Password are editable while the download is not complete and not running; changes are saved on OK.
  - **Find file** — keyword, scope checkboxes, Match case, Match whole string only, Find / Cancel.
  - **File already exists** (Rename / Overwrite / Skip), confirmation (OK / Cancel), **About**, and **Keyboard shortcuts**.
  - Separate windows: Progress window (Download status / Speed Limiter / Options on completion tabs, plus torrent Files / Peers / Trackers / Pieces / General tabs), Scheduler, Link grabber, Batch download, Customize URL List, Statistics, Language, Speed Limiter, Add Torrent, New queue, Category editor.
- The progress window opens automatically when a download starts (can be disabled in Options → Downloads → **Show the download progress window when a download starts**). It is a real separate window (title `NN% file name`, its own minimize/close buttons and taskbar entry) with Address, Status, File size, Downloaded (`x ( 75.66 % )`), Transfer rate, Time left, Resume capability, Server, Rename + Confirm, a green progress bar, **<< Hide details / >> Show details**, **Pause/Resume**, **Cancel**, a colored segment map, and a connection table (N., Downloaded, Info). The **Speed Limiter** tab has Transfer rate, Use Speed Limiter, Maximum download speed (KBytes/sec), Remember Speed Limiter settings for this file, and Number of connections (applied live while downloading). The **Options on completion** tab has Save To, Show download complete dialog, Hang up modem when done, Exit when done, Turn off computer when done (Shut down / Sleep / Hibernate), Force processes to terminate, and **Hide tab** (right-click a tab row → **Show hidden tabs**). Esc hides the progress window without stopping the download.
- When a download completes, a separate **Download complete** window appears (455×215): folder icon, title **Download complete**, `Downloaded 64.000 MB (67,108,864 Bytes)`, `Time taken: ..., average speed: ...`, Address and The file saved as fields, **Open** (default, Enter), **Open with...**, **Open folder**, **Close** (Esc), **Don't show this dialog again**, and **Snooze** (For 30 minutes / For 1 hour / For 8 hours / Until Instant Download Manager restarts).
- Duplicate file names are handled according to Options → Downloads → **If a file with the same name already exists:** — ask (Rename / Overwrite / Skip), save with a numbered name (`file (1).txt`), overwrite, or skip.
- All dialogs can be dragged by their title bar; form fields use a modern border (light grey on top/left/right, dark line at the bottom) instead of a full black frame.
- The window background is filled with the theme color while resizing, so no black or grey flash appears.

### Languages

- 87 languages, including **Bahasa Indonesia** with manual translations for all visible interface text (menus, toolbar, categories, columns, dialogs, torrent, options, status, toasts).
- **Language** dialog with search, System default, instant apply (double-click / Enter), and Windows system language detection.
- Fonts automatically adapt to the script: Latin, Cyrillic, Greek, Vietnamese, Arabic/Hebrew (RTL), Thai, Indic scripts, Chinese, Japanese, and Korean.

### Browser integration

- Chrome/Edge/Brave (Manifest V3) extension in [`extension/chrome`](extension/chrome) and a Firefox (Manifest V3) extension in [`extension/firefox`](extension/firefox), plus a native messaging host (`InstantDownloadManagerHost.exe --register`, which registers for Chrome, Edge, Brave, Chromium and Firefox).
- Only file types enabled in **Options → File types** are handled; other files (for example `.png` images) are left to the browser and never open the app.
- Download links are intercepted before the browser starts downloading them (a content script cancels clicks on links to downloadable files), so the browser's download manager never shows them; anything that still reaches `chrome.downloads` (for example `Content-Disposition` responses, links without an extension in the URL, or Google Drive files) is cancelled and handed over. When the file name is only known from the response headers, the extension waits for `onDeterminingFilename` and checks the real file name against the enabled file types before cancelling. Instant Download Manager opens its Download File Info dialog directly on top of other windows (the main window stays hidden in the tray) with the address, file name, size and category filled in; the progress window and the Download complete window then appear on their own without opening the main window.
- Right-click a link, video, audio, or image → **Download with Instant Download Manager**.
- Videos and audio on pages get a small **Download video** / **Download audio** button over their top-right corner on hover (including inside iframes); clicking it hands the media URL to Instant Download Manager. Players that stream through `blob:` URLs (YouTube, Facebook, X/Twitter, ...) are supported by watching media requests (`video/*` / `audio/*` responses and known media hosts such as `googlevideo.com`, `fbcdn.net`, `video.twimg.com`). Can be disabled in the extension options.
- Popup with **Download this tab's address** and a capture on/off switch; options for the capture key (Alt/Ctrl/Shift/Delete) and file types the browser keeps.

---

## Getting started

### Requirements

- Windows 10 or Windows 11 (x64)
- No runtime dependencies beyond the Windows system libraries (GDI+, WinHTTP, Win32, Common Controls)

### Build from source

Prerequisites:

- [Zig 0.13.0](https://ziglang.org/download/) — used as the C++ compiler/linker and resource compiler. `build.bat` expects it at `E:\zig-windows-x86_64-0.13.0\zig.exe`; edit the `ZIG` variable in `build.bat` if yours is elsewhere.
- Python 3 + Pillow — only needed to regenerate `resources.res` or the icons; not required for a normal build.

From the project root:

```bat
build.bat
```

Output:

- `build\InstantDownloadManager.exe` — the GUI application (~3 MB, x64)
- `build\InstantDownloadManagerHost.exe` — the native messaging host for browser integration

To regenerate the application icon from `icon.png` and the resource script:

```bat
python tools\make_app_icon.py
python tools\gen_resources.py
```

### Run

```bat
build\InstantDownloadManager.exe
```

---

## Usage

### Command line

```bat
InstantDownloadManager.exe <url> [<url> ...]
InstantDownloadManager.exe --minimized
```

A second instance hands its URLs to the already running window.

### Keyboard shortcuts

| Shortcut | Action |
| --- | --- |
| `Ctrl+N` | Add new download |
| `Ctrl+O` | Options |
| `Ctrl+F` | Find in the download list |
| `F3` | Find next |
| `Ctrl+A` | Select all downloads |
| `Del` | Remove the selected downloads |
| `Enter` | Open the selected file or its progress window |
| `Alt+P` | Show or hide the preview pane |
| `Alt+F4` | Exit |
| Double-click | Open File Properties |
| Right-click | Context menu |

---

## Data & configuration

Application data is stored in `%APPDATA%\InstantDownloadManager\`:

| File | Purpose |
| --- | --- |
| `settings.ini` | All settings |
| `downloads.dat` | Download list |
| `state\<id>.state` | Segment positions for HTTP resume |
| `state\<id>.tmap` | Downloaded torrent piece map |
| `state\<id>.tsel` | Torrent file selection & priorities |
| `state\<id>.torrent` | Copy of the `.torrent` file (also for magnet downloads) |

The default download folder is the Windows **Downloads** folder (changeable in Options → Save to). Files in progress use the `.part` extension and are renamed on completion. Multi-file torrents are saved in a folder named after the torrent (can be disabled with **Create a folder for this torrent**).

Set the `IDM_DATA_DIR` environment variable to use a different data folder (useful for testing).

---

## Project structure

```
src/
  main.cpp          Native Win32 window, message loop, tray, drag & drop, single instance
  native_ui.h/.cpp  Native menu bar (HMENU), native Options dialog, Add URL, confirm, About, shortcuts
  native_dialogs.cpp Native dialogs: File Properties, Find file, File Info, Columns, Scheduler, etc.
  native_windows.cpp Progress window, Download complete window, segment bar
  nmhost.cpp        Native messaging host for browser integration
  app.h/.cpp        App state, toolbar, categories, download list, preview, status bar, toasts
  dialogs.cpp       Dialog logic, progress window, Options, Add Torrent
  engine.h/.cpp     WinHTTP multi-connection download engine, queues, resume, rate limiter, torrent integration
  torrent.h/.cpp    Bencode/.torrent/magnet parser, SHA-1, HTTP/UDP trackers, DHT, LSD, ut_metadata, peer wire
  torrent_task.cpp  TorrentTask (download, seeding, upload, resume) and TorrentManager
  model.h/.cpp      Download and Settings models, categories, file icons, status text
  store.h/.cpp      Settings, download list, segment state, and backup persistence
  gdi.h/.cpp        GDI+ UI toolkit (layout, widgets, edits, tables, popups, window host)
  theme.h/.cpp      Light/dark palettes, multilingual fonts, PNG icons, modern widgets
  util.h/.cpp       String, URL, file, clipboard, registry, and file-dialog helpers
  i18n.h/.cpp       Language registry, T(), system language detection, RTL
  i18n_data.cpp     Translation catalog
assets/             Application icons and toolbar/category/status PNG icons
extension/          Chrome (Manifest V3) extension and native messaging host registration
tools/              Icon and resource generation scripts
docs/screenshots/   Screenshots used in this README
build.bat           Build script (Zig C++ compiler + resource compiler)
app.manifest        Common Controls v6 + DPI awareness manifest
resources.rc        Windows resources (icon, version info, manifest)
```

---

## Contributing

Issues and pull requests are welcome. Please keep changes focused, follow the existing code style, and test the affected dialogs or download flows before submitting.

---

## License

This project is licensed under the **MIT License** — see [LICENSE](LICENSE) for details.
