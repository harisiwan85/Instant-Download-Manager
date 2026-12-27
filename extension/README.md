# Instant Download Manager - browser extensions

This folder holds the browser extensions that hand downloads started in the browser to
Instant Download Manager:

- `chrome/` - Chrome, Edge, Brave and Chromium (Manifest V3)
- `firefox/` - Firefox (Manifest V3, event page background)

## Install

1. Register the native messaging host (once):

   ```
   build\InstantDownloadManagerHost.exe --register
   ```

   This writes `%APPDATA%\InstantDownloadManager\nmhost\com.instantdownloadmanager.host.json`
   (Chrome/Edge/Brave/Chromium) and `com.instantdownloadmanager.host.firefox.json` (Firefox),
   and the registry entries those browsers read.

2. **Chrome / Edge / Brave**: open `chrome://extensions`, turn on **Developer mode**, click
   **Load unpacked** and pick the `extension/chrome` folder.

   **Firefox**: open `about:debugging#/runtime/this-firefox`, click **Load Temporary Add-on...**
   and pick `extension/firefox/manifest.json`. (Temporary add-ons are removed when Firefox
   closes; for a permanent install the extension has to be signed on addons.mozilla.org, or
   use Firefox Developer Edition / Nightly with `xpinstall.signatures.required` set to false
   and load the packaged `extension/firefox` folder as a zip.)

3. Open the extension's popup: it should say **Connected to Instant Download Manager**.

## What it does

- Only file types enabled in Instant Download Manager (**Options → File types**) are handled.
  Anything else (for example a `.png` image) is left to the browser and never opens the app.
- Download links are intercepted before the browser starts downloading them (a content
  script cancels clicks on links to downloadable files), so the browser's own download
  manager never shows them. Downloads that still reach `chrome.downloads` (for example
  `Content-Disposition` responses, links without an extension in the URL, or Google Drive
  files) are cancelled and handed over as well: when the file name is only known from the
  response headers, the extension waits for `onDeterminingFilename` and checks the real
  file name against the enabled file types before cancelling.
- Instant Download Manager opens its Download File Info dialog directly on top of other
  windows (the main window stays hidden in the tray) with the address, file name, size and
  category filled in; the progress window and the Download complete window then appear on
  their own without opening the main window.
- Right-click a link, video, audio or image: **Download with Instant Download Manager**.
- Videos and audio on pages get a small **Download video** / **Download audio** button over
  their top-right corner when you hover them (including inside iframes); clicking it hands the
  media URL to Instant Download Manager. Can be turned off in the extension options
  (**Show a download button over videos and audio**).
- Players that stream through `blob:` URLs (YouTube, Facebook, X/Twitter, ...) are supported
  too: the extension watches media requests (`video/*` / `audio/*` responses and known media
  hosts such as `googlevideo.com`, `fbcdn.net`, `video.twimg.com`) and the button hands over
  the captured media URL instead of the blob address.
- On YouTube the extension asks the player API for a direct progressive stream (video + audio
  in one MP4) and passes the video title as the file name, so the download is a complete,
  playable file instead of a SABR/DASH segment.
- The popup has a **Download this tab's address** button and a capture on/off switch.
- Options: capture on/off, media download button on/off, the key to hold to let the browser
  download (Alt/Ctrl/Shift/Delete), and file types the browser keeps (for example `exe msi`).

## Files

- `manifest.json` - extension manifest (the Chrome one includes the public key that fixes the
  extension ID `ljjkpaalcgingaojgedpfmoacaljifgc`, which the host manifest allows; the Firefox
  one sets the add-on ID `instantdownloadmanager@harisiwan85`).
- `background.js` - download interception, media request capture, context menu, native messaging.
- `content.js` - cancels clicks on download links and hands the URL over.
- `media.js` - the **Download video** / **Download audio** button over video and audio elements.
- `popup.html` / `popup.js` - toolbar popup.
- `options.html` / `options.js` - extension options.
- `icons/` - extension icons.
