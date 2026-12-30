# airStore

airStore browses, installs, updates and removes approved HPKGs on air/OS. Get the [airStore package for your architecture](https://github.com/airos-works/airStore/releases/latest) or open **Applications → airStore** on a current image that includes it.

[catalog.json](catalog.json) is the directory of approved apps and builds for air/OS. The catalog includes the ten Craft applications, Bambu Studio, MSGA, Aurora, Code – OSS, GitHub Desktop, pgAdmin 4, airCase, airMesh, Weather, Signal, Proton VPN and Proton Mail Bridge. The x86_64 catalog also includes airDroid, airSteam, Seaglass and Telegram. Shared packages such as Aurora are installed alongside the apps that need them. Support packages such as Python are hidden from search.

## Sente apps

With airStore **0.1.0-2** or newer, open **Discover → Sente** or search for Sente. Both x86_64 and arm64 offer Bento, Games, Flit, Ditty, Kino, Maps, Telly, Cally, Boffin, Spotty and Markdown. Older clients skip the external listings until you [update airStore](https://github.com/airos-works/airStore/releases/latest).

airStore downloads these packages directly from [Sente’s GitHub releases](https://github.com/sente-os). Each listing pins the repository, tag, package version, byte count and SHA-256 for each supported architecture. A new upstream release becomes available only after review and a catalog change here.

Bento and Games require air/OS from 24 December 2026 or later. Bento adds Sente’s package repository when first opened. Cally and Spotty start at login. Flit uses an alpha browser engine. Boffin downloads models separately.

## Using the store

The store loads an embedded snapshot, checks [catalog.json](catalog.json) on this repository’s main branch over HTTPS and reads active packages from the system and home locations. **airStore → Check for updates** rechecks both. If GitHub is unreachable or returns unusable data, the current catalog remains visible. Installation needs a working network, a correct system clock and enough space for staging and package activation.

Open **Discover** to browse the featured app and shelves, or choose a category in the sidebar. Search looks across the catalog. Press Escape in the search field to clear it. Select an app’s name or icon to see its publisher, version, download size, dependencies and release notes. Use the arrow keys in the screenshot viewer or choose **Enlarge…** for a full-screen view.

**Installed** shows catalog apps found on this computer. **Open** launches the app through its Deskbar entry. Packages without a launcher, such as the Aurora runtime, show **Installed** instead. Choose **Remove…** from the list or an app page and confirm the package change.

**Updates** lists newer versions and shows the last successful check. Use **Update all** to queue them. The store processes one package transaction at a time and checks installed versions between jobs. **Stop** cancels a pending or active download. The listed size covers the app itself. Dependencies can add downloads.

Downloads are cancelable until the native package transaction starts. airStore checks the expected byte count, SHA-256 and embedded HPKG identity before handing local files to the same package solver and daemon as pkgman. The solver can request additional dependencies from configured system repositories. A change that would remove an unrelated package is refused. Shared dependencies can remain installed after removal.

## Building

On air/OS, use `make` with the matching development headers (including private Package Kit headers), libcurl, OpenSSL and the resource tools. For an air/OS cross SDK on Linux, use the commands below. Set `AIROS_SDK` and `AIROS_DEPS` to override the defaults under `/data1/airos`.

```sh
tools/build-cross.sh x86_64
tools/build-cross.sh arm64
```

Each build produces an executable and a Deskbar-ready HPKG in `build/<arch>/`. The [image pipeline](https://github.com/airos-works/airos-ci) pins the client source in `apps/core.lock.json`. Catalog changes reach existing clients on refresh. A new client pin updates the fallback snapshot and embedded art.

## Publishing and review

See [CONTRIBUTING.md](CONTRIBUTING.md) for the third-party submission, review and publishing process. A merge to main changes the live catalog. Trust rests on control of this repository, GitHub HTTPS and review of the exact artifacts. SHA-256 detects mismatched package bytes. The catalog has no separate signing key. Packages run with the normal privileges of native software.

## Assets

The Craft and MSGA vector icons come from the native App Store prototype, which collected them from the installed air/OS apps. The Craft screenshots come from the corresponding air/OS project checkouts. Credit for the original Craft apps goes to their respective contributors and the ArtCraft team. The [Sente](https://github.com/sente-os) icons come from `package/pictures/icon.hvif` in each app’s release and are distributed under the [MIT license](assets/sente-LICENSE). The remaining app icons are from the ports or their installed packages. The Weather illustration is by Bas Milius under the [MIT license](assets/weather-LICENSE).

| App | Gallery source |
| --- | --- |
| DeckCraft | [DeckCraft images](https://github.com/airos-works/deckcraft/tree/main/docs/images) |
| EffectCraft | [EffectCraft images](https://github.com/airos-works/effectcraft/tree/main/docs/images) |
| FigCraft | [FigCraft images](https://github.com/airos-works/figcraft/tree/main/docs/images) |
| FilmCraft | [FilmCraft images](https://github.com/airos-works/filmcraft/tree/main/docs/images) |
| GridCraft | [GridCraft images](https://github.com/airos-works/gridcraft/tree/main/docs/images) |
| LightCraft | [LightCraft images](https://github.com/airos-works/lightcraft/tree/main/docs/images) |
| PdfCraft | The air/OS document viewer and forms panel displaying the port validation PDF |
| PhotoCraft | [PhotoCraft images](https://github.com/airos-works/photocraft/tree/main/docs/images) |
| VectorCraft | [VectorCraft images](https://github.com/airos-works/vectorcraft/tree/main/docs/images) |
| WordCraft | [WordCraft images](https://github.com/airos-works/wordcraft/tree/main/docs/images) |
| MSGA | Three frames from the public demo recording by Vladimir Osipov and the MSGA contributors. [MSGA screenshots](https://github.com/airos-works/msga/tree/airos/gfx/screenshots) |
| airMesh | [Desktop and phone screenshots](https://github.com/airos-works/airMesh/tree/89679a250cff843e2868ca8dab20b3580cb98140/docs) with a simulated companion |

The [airSteam](https://github.com/airos-works/airVM/tree/main/steam) launcher
uses the Steam symbol converted to the native HVIF format. airSteam is
independent of Valve. ©2026 Valve Corporation. Steam and the Steam logo
are trademarks and/or registered trademarks of Valve Corporation in
the U.S. and/or other countries.

The [Seaglass](https://github.com/airos-works/Seaglass/tree/airos) headphones icon comes from the native air/OS port, under GPL-3.0.
