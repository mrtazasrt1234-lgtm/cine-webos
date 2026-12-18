#!/usr/bin/env python3
# tools/gen-awards.py : assets/awards.json, the films and series that won or were nominated for the major awards
# (Academy Awards, BAFTA, Golden Globes, Primetime Emmys, Cannes, Venice), from Wikidata (CC0). Run when making a
# release; the app reads the file as it is (core/taste.c: a small lift in For you). Only IMDb ids are kept.
import json, sys, urllib.parse, urllib.request
AWARDS = { "Q19020": "Academy Awards", "Q131520": "BAFTA Film", "Q1047573": "BAFTA", "Q1011547": "Golden Globes", "Q1044427": "Primetime Emmys", "Q179808": "Palme d'Or", "Q209459": "Golden Lion" }
def run(q):
    u = "https://query.wikidata.org/sparql?format=json&query=" + urllib.parse.quote(q)
    r = urllib.request.Request(u, headers={"User-Agent": "stremio-origin-awards/1.0 (build tool)"})
    return json.load(urllib.request.urlopen(r, timeout=120))["results"]["bindings"]
ids = {}
for qid, name in AWARDS.items():
    for prop, kind in (("P166", "w"), ("P1411", "n")):
        q = 'SELECT DISTINCT ?imdb WHERE { { ?aw wdt:P31|wdt:P279|wdt:P361 wd:%s . } UNION { BIND(wd:%s AS ?aw) } ?t wdt:%s ?aw . ?t wdt:P345 ?imdb . FILTER(STRSTARTS(?imdb, "tt")) }' % (qid, qid, prop)
        rows = None
        for attempt in range(4):
            try: rows = run(q); break
            except Exception as e: print("  %s %s: failed (%s), again" % (name, prop, e), file=sys.stderr); __import__("time").sleep(10)
        if rows is None: sys.exit("awards: Wikidata did not answer; the file was left as it was")
        for r in rows:
            i = r["imdb"]["value"]
            if kind == "w" or i not in ids: ids[i] = kind
        print("  %s %s: %d" % (name, "won" if kind == "w" else "nominated", len(rows)), file=sys.stderr)
out = { "v": 1, "w": sorted(i for i, k in ids.items() if k == "w"), "n": sorted(i for i, k in ids.items() if k == "n") }
json.dump(out, open(sys.argv[1] if len(sys.argv) > 1 else "assets/awards.json", "w"), separators=(",", ":"))
print("awards: %d won, %d nominated" % (len(out["w"]), len(out["n"])), file=sys.stderr)
