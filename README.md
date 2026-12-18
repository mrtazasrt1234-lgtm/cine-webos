# Cine

Cine is a native app for LG webOS TVs for watching Cinemana: its films, series and anime, Arabic subtitles, and
your Cinemana account's Favorites, Watch Later, History and Continue Watching.

It is a modified version of an open-source webOS media app (GPL-3.0). The interface, player and engine come from
that app; Cinemana's catalogs, sign-in, links and subtitles replace its account and addon system.

## Install and update with the Homebrew Channel

1. Open the Homebrew Channel on the TV, then its settings, then **Repositories**.
2. Add `https://mrtazasrt1234-lgtm.github.io/cine-webos/apps.json`.
3. Cine appears in the Channel's list: install it, and update it there when a new version comes out
   (Cine's Settings > About > Check for updates tells you when there is one).

## Install on an LG TV (Developer Mode)

1. Download `com.cinechan.cine_<version>_arm.ipk` from [Releases](https://github.com/mrtazasrt1234-lgtm/cine-webos/releases).
2. Install it with [Device Manager for webOS](https://github.com/webosbrew/dev-manager-desktop/releases) on a TV
   in Developer Mode.
3. Open Cine and sign in with your Cinemana account.


## Build

Needs Zig 0.17, the webOS buildroot SDK and (for the Mac preview) SDL2; see `tools/build.sh`.

```
tools/build.sh mac --run        # Mac preview
tools/package.sh                # the IPK in dist/
tools/publish.sh 1.2.3 "notes"  # a GitHub release the TVs update from
```

API keys (TMDB, SubSource) are read from a private `keys.env` outside the repository at build time; a build
without it works, without TMDB logos and SubSource subtitles.

## Licence

GPL-3.0: see `LICENSE`. Third-party code and its licences are in `third_party/`. Cine is not affiliated with
Cinemana, Shabakaty or LG.
