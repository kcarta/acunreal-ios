# Maps: overworld, dungeons, and what the server keeps

AC:Unreal has one **Map** window (Mac and iPhone, codex design). Outdoors it shows all of
Dereth; inside a dungeon or building it shows that place's layout, but only the rooms this
character has explored.

## Decisions (owner, 2026-12-02)

- Dungeon fog of war: rooms you have stood in are drawn in full; doorways that lead from an
  explored room into an unexplored one are marked as open, unexplored exits. Nothing else.
- Explored rooms and map pins are saved **per character on the ACE server**, so the Mac and
  iPhone see the same map. The client also keeps a local copy and merges (union), so it still
  works on a server without this feature.
- The overworld is fully visible (no fog).
- Overworld helpers: places from the server (portals, where they lead, lifestones), retail
  town names, tap a spot or place to set a destination (HUD arrow + distance), and the
  player's own named pins.

## Client ↔ server messages

Ordinary AC game messages: C2S inside GameAction `0xF7B1` (sequence, action type, payload);
S2C inside GameEvent `0xF7B0` (player guid, sequence, event type, payload). All values are
little-endian. `String16L` is AC's usual u16 length + bytes, padded to a 4-byte boundary
(the same as `WriteString16L` on both sides). `Align4` pads with zeros to a 4-byte boundary
measured from the start of the payload.

A stock server ignores the unknown actions and never sends the events; the client then keeps
its local copy only.

### C2S `0xAC01` MapHello
`u32 protocolVersion` (= 1). Sent once after entering the world.
Server answers with **MapState**.

### S2C `0xAC81` MapState
```
u32 protocolVersion            (= 1)
u32 landblockCount
  repeat landblockCount:
    u32 landblockId            (0xXXYY0000)
    u16 byteCount              (≤ 512)
    u8  bits[byteCount]        (bit i of byte i/8, LSB first → cell 0xXXYY0100 + i is explored)
    Align4
u32 pinCount
  repeat pinCount:
    u32 pinId                  (server-assigned, > 0, stable)
    u32 cellId                 (full cell id of the pin's position)
    f32 x, f32 y, f32 z        (position within that landblock, AC metres)
    String16L name             (≤ 64 characters)
```

### C2S `0xAC02` MapExplored
```
u32 landblockId                (0xXXYY0000)
u16 count                      (1..256)
u16 cellIndex[count]           (low 16 bits of the cell id, 0x0100..0xFFFE)
Align4
```
The server ORs these into the character's set and saves. No reply. The client batches new
cells and sends at most every few seconds.

### C2S `0xAC03` MapPlacesRequest
No payload. Server answers with **MapPlaces**.

### S2C `0xAC83` MapPlaces
Outdoor places only (low word of the cell id < 0x0100), from the world database's landblock
instances. At most 8000 entries.
```
u32 count
  repeat count:
    u32 kind                   (1 = portal, 2 = lifestone)
    u32 cellId
    f32 x, f32 y, f32 z
    String16L name
    u32 destCellId             (0 when the place has no destination)
    f32 dx, f32 dy, f32 dz
```

### C2S `0xAC04` MapPinSave
```
u32 pinId                      (0 = new pin)
u32 cellId
f32 x, f32 y, f32 z
String16L name                 (trimmed; 1..64 characters)
```
Server answers with **MapState**. At most 200 pins per character.

### C2S `0xAC05` MapPinDelete
`u32 pinId`. Server answers with **MapState**.

## Client

- **Where:** Mac sidebar → World → Map, the key hint list, the retail World panel key (F10,
  remappable) and ⌘6. iPhone: the compass button in the top-right header, and the Menu.
- **Dereth view:** a 2048 x 2048 DAT terrain image of all Dereth (one pixel per landcell, each
  corner coloured by its terrain type's average, hill-shaded; built in ~4 s the first time, then
  read from `Saved/Waypoint/TileCache/*.overview`), and detailed DAT tiles as you zoom (rivers,
  roads, terrain). Retail's painted map (257 x 267, grainy when enlarged) shows only until the
  overview is ready. Towns (retail gmMapUI list), the server's
  portals and lifestones (from zoom 7), your pins (amber), your destination (amber ring and a
  dashed line from you). Inside a dungeon the Dereth view marks where you went in, because
  dungeon coordinates are not places on the map.
- **This place view:** walls and floors from the EnvCell collision faces, but only cells this
  character has stood in. Your floor is bright, other floors recede, the room you are in is
  violet. Amber dashes across a doorway mean an exit into a room you have not entered. The
  explored count never shows a total (that would spoil the size of the place).
- **Levels:** each room gets one height (the area-weighted median of its floor). Flat rooms
  form height bands (a new band at every 2.5 m gap); walking down from the top, a band joins
  the current level unless one of its rooms lies over or under a room already on it, so a long
  sloping tunnel stays one level and a spiral tower gets a new level each time it passes over
  itself. Rooms whose floor climbs more than 2.5 m are ramps or stairs: they belong to every
  level they reach and are shaded along the slope (light at the top). Only the shown level is
  drawn, plus the explored level below as a faint outline; levels above never (they would cover
  it). ▲ / ▼ mark doorways and ramp ends that lead to another level (amber when the room
  beyond is unexplored, which shows only the direction, never its shape). The picker (Up /
  Down, "Level 2 of 3 found") steps through explored levels only; looking at another level
  hides your arrow and shows a hollow ring where you are; Find me returns to your level.
  Measured with the harness: Bellig Tower 10 levels, Halls of Metos 7, Catacombs of Ithaenc 9,
  Mines of Despair (Beyond) 5.
- **Controls:** drag to pan; scroll (Mac) or pinch (iPhone) to zoom; click or tap a marker or
  spot for its card: Set destination / Clear destination, Pin it (named) / Remove pin.
  Search finds pins, towns, portals and lifestones, or jumps to typed coordinates.
- **HUD:** the radar shows the destination as an amber ring (in range) or an amber arrow on its
  rim, with the name and distance below. Arriving within 4 m clears it with a chat line.
- **Code:** `Private/ACESession_Maps.cpp` (tracking, cache, protocol), `Private/Mobile/ACEMobileMap.*`
  (the map surface), `Private/Mobile/ACEMobilePagesMap.cpp` (page, search, card). The dungeon
  outline builder (`Mods/ACEDungeonMapContours.h`) now tags each wall and floor with its cell
  and records doorways between cells; the Waypoint plugin's map is unchanged.
- **Local copy:** `Saved/Maps/<host>_<port>_<account>_<character>.json` per device.
- **Screenshot harness:** `-ACEPreviewPanel=Map` with `-ACEPreviewMapWorld`,
  `-ACEPreviewMapFind=<name>` (selects it and makes it the destination),
  `-ACEPreviewMapExplore=<metres>` (marks rooms within that 3D distance explored for the preview character),
  `-ACEPreviewMapLandblock=<hex>` [`-ACEPreviewMapCell=<hex>`] (draw another place, standing in a room
  on its middle level), `-ACEPreviewMapStep=<n>` (look n levels down) and
  `-ACEPreviewSettle=<seconds>` (wait before the shot, for terrain tiles).

## Server

`Source/ACE.Server/Managers/MapManager.cs`, `Entity/Maps/*`, the five `GameActionMap*` handlers
and two `GameEventMap*` events; tests in `ACE.Server.Tests/MapSyncTests.cs`. Server property
`acunreal_map_sync` (default true). Per-character files in `<server bin>/Data/Maps/<id>.json`
(written ~3 s after a change, atomically). Places are read once from the world database
(portals and lifestones in outdoor cells) and cached.
