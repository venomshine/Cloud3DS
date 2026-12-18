#!/usr/bin/env python3
"""La tienda, dentro de la app: lee tienda.json, baja los iconos y las capturas (reducidas a lo que enseña la consola)
y la última release de cada app, y lo deja en romfs/tienda/ con el formato de la copia de la SD (store.c).
Así la tienda sale al momento, sin esperar a la red. Se vuelve a correr al cambiar tienda.json:

    python3 tools/bundle_store.py
"""
import io, json, os, subprocess, sys, time
from PIL import Image

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
OUT = os.path.join(ROOT, 'romfs', 'tienda')
IMG = os.path.join(OUT, 'img')
KEEP = set()


def fnv(url):  # el mismo nombre que img_path() en store.c
    h = 1469598103934665603
    for b in url.encode():
        h = ((h ^ b) * 1099511628211) & 0xFFFFFFFFFFFFFFFF
    return '%016x' % h


def get(url):
    h = []
    if 'api.github.com' in url and os.environ.get('GITHUB_TOKEN'):  # (en la compilación: sin el límite de la API)
        h = ['-H', 'Authorization: Bearer ' + os.environ['GITHUB_TOKEN']]
    return subprocess.run(['curl', '-fsSL', '--retry', '3'] + h + [url], check=True, capture_output=True).stdout


LOCAL = 'https://raw.githubusercontent.com/venomshine/i3DS/HEAD/'


def img(url, maxw, maxh):
    if not url.startswith('https://'):
        return ''
    name = fnv(url) + '.png'
    KEEP.add(name)
    try:
        own = url.startswith(LOCAL) and os.path.join(ROOT, url[len(LOCAL):])  # (las de i3DS: las de este repo, aunque aún no estén en main)
        im = Image.open(own if own and os.path.exists(own) else io.BytesIO(get(url))).convert('RGBA')
        im.thumbnail((maxw, maxh), Image.LANCZOS)
        im.save(os.path.join(IMG, name), optimize=True)
    except Exception as e:  # (sin red: se queda la que ya había)
        print('  sin imagen:', url, e, file=sys.stderr)
        if not os.path.exists(os.path.join(IMG, name)):
            return ''
    return 'romfs:/tienda/img/' + name


def release(repo, old):
    try:
        r = json.loads(get('https://api.github.com/repos/%s/releases/latest' % repo))
    except Exception:  # (sin red o sin permiso: lo de la vez anterior)
        return {k: v for k, v in old.items() if k.startswith('_') and k not in ('_icono', '_capturas')} or {'_rel': False}
    tag = r.get('tag_name') or ''
    o = {'_rel': True, '_ver': tag[1:] if tag[:1] in 'vV' and tag else tag, '_fecha': (r.get('published_at') or '')[:10],
         '_notas': (r.get('body') or '')[:2000], '_cia': '', '_tam': 0}
    for a in r.get('assets') or []:
        if a['name'].lower().endswith('.cia'):
            o['_cia'], o['_tam'] = a['browser_download_url'], a['size']
            break
    return o


def main():
    os.makedirs(IMG, exist_ok=True)
    prev = {}
    try:
        prev = {a['repo']: a for a in json.load(open(os.path.join(OUT, 'tienda.json'), encoding='utf-8'))['apps']}
    except Exception:
        pass
    apps = json.load(open(os.path.join(ROOT, 'tienda.json'), encoding='utf-8'))['apps']
    out = []
    for a in apps:
        print(a['repo'])
        o = dict(a)
        o['_icono'] = img(a.get('icono') or '', 128, 128)
        o['_capturas'] = [p for p in (img(u, 400, 480) for u in (a.get('capturas') or [])[:3]) if p]
        o.update(release(a['repo'], prev.get(a['repo'], {})))
        out.append(o)
    for f in os.listdir(IMG):  # las que ya no salen en la lista, fuera
        if f not in KEEP:
            os.remove(os.path.join(IMG, f))
    with open(os.path.join(OUT, 'tienda.json'), 'w', encoding='utf-8') as f:
        json.dump({'t': int(time.time()), 'apps': out}, f, ensure_ascii=False, separators=(',', ':'))


if __name__ == '__main__':
    main()
