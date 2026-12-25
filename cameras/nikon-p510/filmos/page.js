// The page around the film OS: its screen, its buttons, the photographs in and the prints out.
'use strict';
const KEY = { left: 1, right: 2, up: 3, down: 4, wheelL: 5, wheelR: 6, set: 7, menu: 8, info: 9, play: 10, trash: 11 };
const RELEASE = 0x100, OPEN_SHELF = 0, OPEN_PRINTS = 4, OPEN_END = 5;
const EV_LOADED = 0, EV_SHOT = 1, EV_REWOUND = 3;
const MAX_FILE = 64 * 1024 * 1024;

// ---- files ----

function exifOf(b) {                            // the EXIF segment of a JPEG, a copy, or null
  for (let i = 2; i + 4 <= b.length && b[i] === 0xFF && b[i + 1] !== 0xDA;) {
    const n = 2 + (b[i + 2] << 8 | b[i + 3]);
    if (n < 4 || i + n > b.length) return null;
    if (b[i + 1] === 0xE1 && n >= 18 && String.fromCharCode(...b.subarray(i + 4, i + 8)) === 'Exif') return b.slice(i, i + n);
    i += n;
  }
  return null;
}

function uprightExif(seg) {                     // the print is turned already, and the small preview has no film look
  const v = new DataView(seg.buffer, seg.byteOffset + 10, seg.length - 10), le = v.getUint8(0) === 0x49;
  try {
    const ifd = v.getUint32(4, le), n = v.getUint16(ifd, le);
    for (let i = 0; i < n; ++i) if (v.getUint16(ifd + 2 + 12 * i, le) === 0x112) v.setUint16(ifd + 10 + 12 * i, 1, le);
    v.setUint32(ifd + 2 + 12 * n, 0, le);
  } catch { return null; }
  return seg;
}

function jpgAt(b, past) {                       // where its EXIF segment starts, and past it
  let i = 2;
  while (b[i + 1] !== 0xE1) i += 2 + (b[i + 2] << 8 | b[i + 3]);
  return i + past;
}

function withExif(jpg, seg) {                   // the photograph's own EXIF (date, exposure) in place of the darkroom's
  if (!seg) return jpg;
  const old = exifOf(jpg), rest = old ? jpg.subarray(jpgAt(jpg, old.length)) : jpg.subarray(2), head = old ? jpg.subarray(2, jpgAt(jpg, 0)) : [];
  const o = new Uint8Array(2 + seg.length + head.length + rest.length);
  o.set(jpg.subarray(0, 2)); o.set(seg, 2); o.set(head, 2 + seg.length); o.set(rest, 2 + seg.length + head.length);
  return o;
}

const CRC = Uint32Array.from({ length: 256 }, (_, n) => { for (let k = 0; k < 8; ++k) n = n & 1 ? 0xEDB88320 ^ n >>> 1 : n >>> 1; return n; });
function crc32(b) { let c = -1; for (let i = 0; i < b.length; ++i) c = CRC[(c ^ b[i]) & 255] ^ c >>> 8; return ~c >>> 0; }
function zip(files) {                           // [[name, bytes]]: a ZIP with nothing compressed
  const parts = [], dir = [];
  let at = 0;
  for (const [name, b] of files) {
    const n = new TextEncoder().encode(name), crc = crc32(b);
    const head = (sig, central) => {
      const h = new DataView(new ArrayBuffer(central ? 46 : 30)), o = central ? 2 : 0;
      h.setUint32(0, sig, true); if (central) h.setUint16(4, 20, true);
      h.setUint16(4 + o, 20, true); h.setUint16(6 + o, 0x800, true); h.setUint16(12 + o, 0x21, true);
      h.setUint32(14 + o, crc, true); h.setUint32(18 + o, b.length, true); h.setUint32(22 + o, b.length, true); h.setUint16(26 + o, n.length, true);
      if (central) h.setUint32(42, at, true);
      return h.buffer;
    };
    dir.push(head(0x02014B50, true), n);
    parts.push(head(0x04034B50, false), n, b);
    at += 30 + n.length + b.length;
  }
  const size = dir.reduce((s, d) => s + d.byteLength, 0), end = new DataView(new ArrayBuffer(22));
  end.setUint32(0, 0x06054B50, true); end.setUint16(8, files.length, true); end.setUint16(10, files.length, true);
  end.setUint32(12, size, true); end.setUint32(16, at, true);
  return new Blob([...parts, ...dir, end.buffer], { type: 'application/zip' });
}

async function unpack(FS, [index, b64]) {
  const z = Uint8Array.from(atob(b64), (c) => c.charCodeAt(0));
  const all = new Uint8Array(await new Response(new Blob([z]).stream().pipeThrough(new DecompressionStream('gzip'))).arrayBuffer());
  let at = 0;
  for (const [name, n] of index) {
    FS.mkdirTree('/card/' + name.slice(0, name.lastIndexOf('/')));
    FS.writeFile('/card/' + name, all.subarray(at, at += n));
  }
}

// ---- the film OS ----

async function start(ui) {                      // ui: what the page (or tests/p510_page_test.mjs) shows
  const cam = { film: '', shot: 0, exposures: 0, running: 1, prints: new Map() }, photos = new Map();
  const page = {
    present: (y0, y1) => ui.draw(M.HEAPU8.subarray(cam.screen, cam.screen + 720 * 480), M.HEAPU32.subarray(cam.pal >> 2, (cam.pal >> 2) + 256)),
    palette: () => { if (cam.screen) page.present(0, 480); },
    mode: (on) => { cam.running = on; ui.state(cam); },
    log: (s) => ui.log(s),
    event: (what, a, b) => {
      if (what === EV_LOADED) { cam.film = M.UTF8ToString(M._p510_film_name(a)); cam.shot = 0; cam.exposures = b; }
      if (what === EV_SHOT) cam.shot = a;
      if (what === EV_REWOUND) cam.exposures = 0;
      ui.state(cam);
    },
  };
  const M = await MFilm({ page });
  M.FS.mkdirTree('/card/DCIM/100CANON');
  await unpack(M.FS, MFilmFiles[0]);
  M._p510_init();
  M._web_init();
  cam.screen = M._web_screen_ptr(); cam.pal = M._web_pal_ptr();
  M._web_main();
  if (MFilmFiles[1]) await unpack(M.FS, MFilmFiles[1]);

  cam.key = (k, up) => M._web_key(up ? k | RELEASE : k);
  cam.leave = () => { M._web_half(1); M._web_half(0); };
  cam.shelf = () => M._web_open(OPEN_SHELF);
  cam.seePrints = () => M._web_open(OPEN_PRINTS);
  cam.finish = () => M._web_open(OPEN_END);
  // [{name, bytes}] onto the roll; what could not be: [{name, why}]
  cam.add = (list) => {
    const left = [];
    for (const { name, bytes } of list) {
      if (bytes.length > MAX_FILE || bytes[0] !== 0xFF || bytes[1] !== 0xD8) { left.push({ name, why: 'not a JPG photo' }); continue; }
      const no = M._web_shot_begin();
      if (!no) { left.push({ name, why: 'the roll is full' }); continue; }
      M.FS.writeFile('/card/DCIM/100CANON/IMG_' + String(no).padStart(4, '0') + '.CR2', bytes);
      const seg = exifOf(bytes);
      photos.set(no, { name: name.replace(/\.[^.]*$/, ''), exif: seg && uprightExif(seg) });
      M._web_shot_end();
    }
    return left;
  };
  // the finished prints: path -> {name, bytes()}
  cam.look = () => {
    const seen = new Set(), walk = (d) => {
      for (const n of M.FS.readdir(d)) {
        if (n[0] === '.') continue;
        const p = d + '/' + n, st = M.FS.stat(p);
        if (M.FS.isDir(st.mode)) walk(p);
        else if (/^IMG_\d+\.JPG$/i.test(n) && st.size) seen.add(p + '?' + st.size + '.' + +st.mtime);
      }
    };
    for (const d of M.FS.readdir('/card/DCIM')) if (d[0] !== '.' && d !== '100CANON') walk('/card/DCIM/' + d);
    for (const k of cam.prints.keys()) if (!seen.has(k)) cam.prints.delete(k);
    for (const k of seen) if (!cam.prints.has(k)) {
      const p = k.slice(0, k.lastIndexOf('?')), no = +/IMG_(\d+)/i.exec(p)[1], o = photos.get(no) || { name: 'print' };
      cam.prints.set(k, { name: o.name + '-' + no + '-film.JPG', bytes: () => withExif(M.FS.readFile(p), o.exif) });
    }
    return cam.prints;
  };
  return cam;
}
if (typeof module !== 'undefined') module.exports = { start, zip, KEY };
