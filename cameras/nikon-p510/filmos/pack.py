"""The card's files as scripts: a page opened from a folder may not read files, but may run scripts."""
import base64, gzip, json, pathlib, sys
ml, out = map(pathlib.Path, sys.argv[1:])
def pack(name, files):
    index, blob = [], b''
    for to, f in files:
        d = f.read_bytes(); index.append([to, len(d)]); blob += d
    z = base64.b64encode(gzip.compress(blob, 9, mtime=0)).decode()
    (out / name).write_text('MFilmFiles.push([%s,"%s"]);\n' % (json.dumps(index), z))
data = sorted((ml / 'data').glob('*.BIN'))
lang = sorted(p for p in (ml / 'data' / 'LANG').rglob('*') if p.is_file())
pack('films.js', [('ML/DATA/' + p.name, p) for p in data] + [('ML/DATA/LANG/' + p.name, p) for p in lang]
     + [('ML/DARKROOM/' + p.name, p) for p in sorted((ml / 'DARKROOM').glob('LOOK*.LUT'))])
pack('samples.js', [('ML/SAMPLES/' + p.name, p) for p in sorted((ml / 'SAMPLES').glob('F*.BMP'))])
