// The P510 page without a browser: load a film, add photographs, develop, look at the prints.
//   node tests/p510_page_test.js PAGE_DIR OUT_DIR PHOTO.JPG [more]
const fs = require('fs'), path = require('path'), vm = require('vm');
const [dir, out, ...photos] = process.argv.slice(2);
globalThis.MFilmFiles = [];
globalThis.MFilm = require(path.resolve(dir, 'mfilm.js'));
for (const f of ['films.js', 'samples.js']) vm.runInThisContext(fs.readFileSync(path.join(dir, f), 'utf8'));
const { start, zip, KEY } = require(path.resolve(dir, 'page.js'));
const wait = (ms) => new Promise((r) => setTimeout(r, ms)), logs = [];
let last;
const ui = { draw: (s, p) => { last = [s, p]; }, state: () => {}, log: (s) => logs.push(s) };
const fail = (s) => { console.log('FAIL ' + s); console.log(logs.slice(-25).join('\n')); process.exit(1); };
function shot(name) {
  const [s, p] = last, b = Buffer.alloc(720 * 480 * 3);
  for (let i = 0; i < 720 * 480; ++i) { const c = p[s[i]]; b[3 * i] = c >> 16; b[3 * i + 1] = c >> 8; b[3 * i + 2] = c; }
  fs.writeFileSync(path.join(out, name + '.ppm'), Buffer.concat([Buffer.from('P6 720 480 255\n'), b]));
}
(async () => {
  fs.mkdirSync(out, { recursive: true });
  const cam = await start(ui), press = async (k, ms = 1200) => { cam.key(KEY[k]); await wait(60); cam.key(KEY[k], 1); await wait(ms); };
  await wait(4500); shot('1-home');
  await press('set', 2000); shot('2-shelf');
  await press('set', 3500);
  if (cam.running) { cam.leave(); await wait(500); }
  if (!cam.exposures || cam.running) fail('no film loaded');
  const list = photos.map((p) => ({ name: path.basename(p), bytes: new Uint8Array(fs.readFileSync(p)) }));
  const left = cam.add([...list, { name: 'text.jpg', bytes: new Uint8Array(100) }]);
  if (left.length !== 1 || left[0].name !== 'text.jpg') fail('left out: ' + JSON.stringify(left));
  cam.finish(); await wait(2500); shot('3-roll');
  await press('set', 1500); shot('4-ask');
  await press('set', 4000); shot('5-darkroom');
  const until = Date.now() + 90000;
  while (cam.look().size < photos.length && Date.now() < until) await wait(500);
  await wait(2500); shot('6-done');
  const prints = [...cam.look().values()];
  if (prints.length !== photos.length) fail(prints.length + ' prints');
  // the first photograph's own EXIF must be in its print
  const tag = (b) => { const i = Buffer.from(b).indexOf('Exif\0\0', 0, 'latin1'); return i < 0 ? '' : Buffer.from(b.subarray(i + 6, i + 400)).toString('latin1').replace(/[^ -~]+/g, ' '); };
  if (/Canon/.test(tag(prints[0].bytes())) || (tag(list[0].bytes) && !/NIKON/i.test(tag(prints[0].bytes())))) fail('EXIF: ' + tag(prints[0].bytes()));
  for (const p of prints) fs.writeFileSync(path.join(out, p.name), p.bytes());
  fs.writeFileSync(path.join(out, 'prints.zip'), Buffer.from(await zip(prints.map((p) => [p.name, p.bytes()])).arrayBuffer()));
  await press('set', 3000); shot('7-prints');
  console.log('ok    p510 page: ' + prints.map((p) => p.name + ' ' + (p.bytes().length >> 10) + ' KB').join(', '));
  process.exit(0);
})().catch((e) => fail(e.stack));
