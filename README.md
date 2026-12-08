# airStore

A native air/OS store prototype with an offline catalog. Build on air/OS with `make`, then launch `./airStore`. The executable includes the application icons, thumbnails and screenshot galleries.

Use the category sidebar to browse all eleven apps, the ten-app Craft suite, or a smaller category. Search narrows the selected category. Open a card to see release notes, package size, the last update date and screenshots. **Enlarge…** opens the selected screenshot full screen on the current monitor. The arrow buttons and left and right keys navigate the full-screen gallery. Escape closes it.

The preview starts with DeckCraft available to install and an older build of MSGA installed. Downloads can be canceled before installation begins. The Installed and Updates tabs reflect the simulated package state for the current session. Choose **Store → Reset preview** to replay the examples.

## Catalog sources

The Craft app icons and gallery images come from the corresponding air/OS project checkouts. Their documentation screenshots are included at reduced sizes. PdfCraft uses two captures from air/OS port validation. Credit for the original Craft apps goes to their respective contributors and the ArtCraft team. Package sizes are for the x86_64 packages on the review machine. **Last Updated** uses the local source history date for the listed package revision.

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
