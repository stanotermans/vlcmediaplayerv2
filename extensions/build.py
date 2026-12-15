# Packs every folder in extensions/src into extensions/packages/<id>-<version>.velaext (a zip with extension.json at its
# root) and writes extensions/index.json, the catalog Vela Player shows in Settings → Extensions (#163).
#   python extensions/build.py
import hashlib, json, os, zipfile
HERE = os.path.dirname(os.path.abspath(__file__))
RAW = 'https://raw.githubusercontent.com/stanotermans/vlcmediaplayerv2/main/extensions/packages/'
out = []
for name in sorted(os.listdir(os.path.join(HERE, 'src'))):
    src = os.path.join(HERE, 'src', name)
    m = json.load(open(os.path.join(src, 'extension.json'), encoding='utf-8'))
    file = f"{m['id']}-{m['version']}.velaext"
    path = os.path.join(HERE, 'packages', file)
    with zipfile.ZipFile(path, 'w', zipfile.ZIP_DEFLATED) as z:
        for root, _, files in os.walk(src):
            for f in sorted(files):
                full = os.path.join(root, f)
                info = zipfile.ZipInfo(os.path.relpath(full, src).replace(os.sep, '/'), (2020, 1, 1, 0, 0, 0))   # (fixed times: the same bytes every build)
                info.compress_type = zipfile.ZIP_DEFLATED
                z.writestr(info, open(full, 'rb').read())
    data = open(path, 'rb').read()
    types = [k for k in ('themes', 'soundfonts', 'fonts', 'stations', 'channels') if m.get('contributes', {}).get(k)]
    out.append({k: m[k] for k in ('id', 'name', 'version', 'author', 'description', 'homepage') if k in m} |
               {'types': types, 'download': RAW + file, 'sha256': hashlib.sha256(data).hexdigest(), 'size': len(data)})
    print(file, len(data))
json.dump({'extensions': out}, open(os.path.join(HERE, 'index.json'), 'w', encoding='utf-8', newline='\n'), indent=2, ensure_ascii=False)
