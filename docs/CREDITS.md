# PakFu Credits

## Project
- Creator and lead: **themuffinator** (DarkMatter Productions)

## Core Technology
- **Qt 6** (Core, Gui, Widgets, Network, OpenGL/OpenGLWidgets, Multimedia/MultimediaWidgets)
  - Application framework, UI, rendering integration, and media plumbing
- **miniz** (vendored in `src/third_party/miniz`)
  - ZIP-family archive handling backend

## Compatibility And Format Lineage
PakFu supports many game/archive/media formats from idTech-era ecosystems and adjacent titles.
That compatibility is informed by public format lineage, engine behavior, and historical data layouts from:
- id Software family engines and assets (Quake, Quake II, Quake III, Doom-family)
- Related studio ecosystems that built on or extended those formats (for example Raven/Ritual/Gray Matter era pipelines)
- Community-maintained references from open-source engine projects and modding documentation
- [0lvin/heretic2](https://github.com/0lvin/heretic2), checked at revision `16aaf15b66183debb4d770ea13f25b43c4dfae0b`, used as the credited Heretic II source reference for `.m8`, `.m32`, `.fm`, `.bk`, `.os`, and Heretic II BSP behavior
- [ericw-tools `bsputil`](https://ericw-tools.readthedocs.io/en/latest/bsputil.html), GPLv2+, used as the credited behavior reference for Quake/Hexen II/Quake II-family BSP-to-MAP decompile output
- [NetRadiant-Custom/Q3Map2](https://github.com/Garux/netradiant-custom), GPL-family, used as the credited behavior reference for Quake III-family BSP `-convert -format map` / `map_bp` style output
- [Omgifol](https://github.com/devinacker/omgifol) and [DoomWiki map format documentation](https://doomwiki.org/wiki/Map_format), used as credited references for Doom/idTech1 WAD map lump grouping and UDMF/TEXTMAP export

## Thanks
- Modding communities who preserved format knowledge, test assets, and practical edge cases across decades of tool use

## Community Contributors
- [jackharrhy](https://github.com/jackharrhy): valuable feedback and contributions
- [eGax](https://github.com/eGax): valuable feedback and contributions
- [Map-Center community](https://www.map-center.com/): feedback, testing context, and ecosystem support
- Map-Center Discord: [https://discord.gg/vSvqwys5hB](https://discord.gg/vSvqwys5hB)
