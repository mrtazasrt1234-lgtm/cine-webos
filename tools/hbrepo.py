#!/usr/bin/env python3
# The Homebrew Channel repository for Cine (a GitHub Pages site): tools/hbrepo.py <site-dir> <version> <sha256>
# Writes apps.json, api/apps.json, api/apps/<id>/manifest.json (+ releases/latest.json) and icon.png. The package
# itself stays on the GitHub release (ipkUrl). Users add https://<owner>.github.io/<repo>/apps.json to the Channel once.
import json, os, shutil, sys
site, ver, sha = sys.argv[1:4]
pid, owner, repo = 'com.cinechan.cine', 'mrtazasrt1234-lgtm', 'cine-webos'
base, src = 'https://%s.github.io/%s' % (owner, repo), 'https://github.com/%s/%s' % (owner, repo)
root = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
manifest = {'id': pid, 'version': ver, 'type': 'native', 'title': 'Cine',
  'appDescription': 'Cinemana on LG webOS: films, series and anime with Arabic subtitles and your Cinemana account.',
  'iconUri': base + '/icon.png', 'sourceUrl': src, 'rootRequired': False,
  'ipkUrl': '%s/releases/download/v%s/%s_%s_arm.ipk' % (src, ver, pid, ver), 'ipkHash': {'sha256': sha}}
d = os.path.join(site, 'api', 'apps', pid); os.makedirs(os.path.join(d, 'releases'), exist_ok=True)
for f in (os.path.join(d, 'manifest.json'), os.path.join(d, 'releases', 'latest.json')): open(f, 'w').write(json.dumps(manifest, indent=2) + '\n')
open(os.path.join(d, 'full_description.html'), 'w').write('<p>Cinemana on LG webOS: catalogs, your Cinemana account (Favorites, Watch Later, History, Continue Watching), every quality up to 4K, Arabic subtitles from Cinemana, SubSource and OpenSubtitles.</p><p>Source: <a href="%s">%s</a> (GPL-3.0)</p>\n' % (src, src))
pkg = {'id': pid, 'title': 'Cine', 'iconUri': base + '/icon.png', 'pool': 'main', 'manifestUrl': '%s/api/apps/%s/manifest.json' % (base, pid),
  'shortDescription': 'Cinemana on LG webOS', 'fullDescriptionUrl': 'apps/%s/full_description.html' % pid, 'manifest': manifest}
listing = {'paging': {'page': 1, 'count': 1, 'maxPage': 1, 'itemsTotal': 1}, 'packages': [pkg]}
os.makedirs(os.path.join(site, 'api'), exist_ok=True)
open(os.path.join(site, 'api', 'apps.json'), 'w').write(json.dumps(listing, indent=2) + '\n')
pkg['fullDescriptionUrl'] = 'api/' + pkg['fullDescriptionUrl']
open(os.path.join(site, 'apps.json'), 'w').write(json.dumps(listing, indent=2) + '\n')
shutil.copy(os.path.join(root, 'pkg', 'cine-largeIcon.png'), os.path.join(site, 'icon.png'))
open(os.path.join(site, '.nojekyll'), 'w').close()
print('Homebrew repository:', base + '/apps.json', ver)
