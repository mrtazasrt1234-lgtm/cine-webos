# Crash relay

A Cloudflare Worker that takes the app's crash reports and keeps them 30 days, on Cloudflare's free plan (Workers +
Workers KV: no card needed). The app seals every report to the developer's public key before it leaves the TV
(the same seal as Share logs), so neither the relay nor anyone who reaches its storage can read one.

What the app sends, and when: `src/core/crashrep.h`. What the relay accepts: `worker.js` (its first lines).

## Setup (once)

```sh
npm install -g wrangler        # Cloudflare's command-line tool
wrangler login                 # opens the browser: sign in to the Cloudflare account
cd tools/crashrelay
wrangler kv namespace create REPORTS
```

Put the `id` it prints into a copy of `wrangler.toml` kept outside the repository (`PUT-THE-KV-NAMESPACE-ID-HERE`; point its `main` at this folder's `worker.js`), then deploy with that copy (`wrangler deploy -c <that copy>`):

```sh
wrangler deploy -c <your copy of wrangler.toml>
```

It prints the relay's address, `https://stremio-origin-crash.<your-subdomain>.workers.dev`. The app posts to that
address followed by `/r`: build with it set, and only builds made that way send reports:

```sh
SB_CRASH_URL=https://stremio-origin-crash.<your-subdomain>.workers.dev/r tools/build.sh webos   # or CRASH_URL=... in the private keys file
```

## Share logs (`/l`)

The same relay takes Share logs at `/l` (the app derives it from the address above: its `/r` becomes `/l`). The
viewer picks what went wrong on the TV (Crashes, Won't play, Buffering or slow, Subtitles or audio, Picture, Menus
or navigation, Something else) and presses OK: the logs go sealed, with that reason, the screen they were on, the
app and OS version and the 4-character code their TV shows (the one they quote on Discord). At most 256 KB, 3 a
minute from one address, `LOGS_DAILY_MAX` a day (counted apart from crashes), one kept per code a day. When the
relay refuses one (full, a stopped version, no answer) or the build has no relay, the app shares the old way
(telegra.ph): the same code still finds it.

## Reading reports

Reports and logs sit in the KV namespace under `r/<day>/<platform>/<version>/...` (crashes; `s/...` counts them per
signature) and `l/<day>/<platform>/<version>/<code>` (Share logs; their reason, screen and OS in each key's
metadata). Read them with a Cloudflare API token that has **Workers KV Storage: Read** only, and open each with
the developer's private key (the one matching the public key in `src/core/applog.c`). The developer's own reading
tool, the key and the filled-in `wrangler.toml` stay outside this repository.

## Stopping a version

Set `STOP_VERSIONS = "1.1.3"` in your copy of `wrangler.toml` and deploy again: that version is answered 410 and sends no
more. `DAILY_MAX` and `PER_SIG_FULL` bound how much a day can cost.

## Playback summaries (POST /m)

Anonymous lines about how USB caching, DTS/DV conversion and passthrough work, per platform and TV model. Not reports, not
sealed: a few plain facts, kept in **Workers Analytics Engine**, never in KV, so they cannot touch the 1000 free KV writes a day
that `/r` and `/l` use. Setup needs nothing new: the `MET` binding and the `RLM` limiter are in `wrangler.toml`, and
`wrangler deploy` creates the dataset on its first write.

What the app sends: `POST <relay>/m`, `Content-Type: text/plain`, at most 4 KB, the headers of `/r` (`X-SB-App`, `X-SB-Platform`,
`X-SB-Version`, `X-SB-Build`, `X-SB-Form`, `X-SB-Arch`) plus `X-SB-Model` (1 to 64 characters, `A-Za-z0-9 ._+-`) and `X-SB-OS`
(1 to 32). Body: up to 11 lines `<topic> <text>`, topic one of `tv sink audio picture usb storage conv film playing perf net`, each topic once, text up to
300 characters. Sent at most once a day per device (the film with most trouble), 5 minutes after a film closes, plus one more a day after a sustained low frame rate in the menus, with its own Settings switch.

Guards: its own limiter key (`m:<address>`, 3 a minute, the address is never stored), a ceiling for all of them (`RLM`, 15 a
minute, so an evening peak of a day of about 5000 summaries fits; real use stays far under the free 100,000 data points a day, and
only a flood could pass it, when Analytics Engine drops the surplus; the limiter counts per Cloudflare location, so the ceiling is
approximate), a refused body when any line has a link, an address (IPv4, IPv6, MAC), a
mail, `//`, or the words authkey, token, password, secret, apikey. No IP, no device id, no title is stored: one data point per summary
one data point per summary (a row per summary, a column per topic): the platform is the index, blob1 platform, blob2 model, blob3 OS, blob4 version, blob5 form, blob6 arch, then blob7 to blob17 the topics tv, sink, audio, picture, usb, storage, conv, film, playing, perf, net (empty when the app sent none).

Answers: `202` kept. `204` dropped (switched off with `METRICS_OFF=1`, refused, stopped version, too large, the ceiling reached,
or an error): the app drops the summary and does not retry; the reason is in the `x-sb-why` header. `429` slow down and `503` not
set up: the app keeps the summary and tries later (up to 3 days). `STOP_VERSIONS` applies (204).

Reading them: Analytics Engine can only be read through its SQL API, with an API token that has **Account > Account Analytics >
Read** (make it like the KV read token, keep it only in `~/.origin-crash.json` as `analytics_token`):

```sh
curl -s -H "Authorization: Bearer $TOKEN" --data \
  "SELECT blob1 AS platform, blob2 AS model, blob9 AS audio, blob13 AS conv, SUM(_sample_interval) AS n
   FROM stremio_origin_playback WHERE timestamp > NOW() - INTERVAL '7' DAY
   GROUP BY platform, model, audio, conv ORDER BY n DESC LIMIT 100" \
  https://api.cloudflare.com/client/v4/accounts/<account id>/analytics_engine/sql
```

Retention: Analytics Engine keeps data points for about 90 days and that cannot be shortened (D1 with a daily delete would, but
needs a token with D1 permission). Nothing in a data point identifies a person.
