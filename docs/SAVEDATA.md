# Save format

How *Smart Bomb* (USA, `ULUS-10016`) saves the game. Worked out on 2026-12-24 from saves made by the game in this runtime and from its executable, then checked by changing saves and loading them again. What was not checked says so.

## Files

`PSP/SAVEDATA/ULUS10016/`, one folder for all three profiles:

| File | Size | Contents |
| --- | --- | --- |
| `BOMBSAVE.BIN` | 6,932 | The save, described here |
| `PARAM.SFO` | 4,912 | Titles for the PSP menu, "Smart Bomb" and "Smart Bomb save game" |
| `ICON0.PNG` | 15,286 | Icon for the PSP menu, from the game's data |

The folder is in `ms0`, or in `ms0_debug` for debug mode. The runtime writes the file without encryption. A save copied from a real PSP has not been tried: it may be encrypted, and then it will not load.

## `BOMBSAVE.BIN`

Numbers are little-endian.

| Offset | Size | Contents |
| --- | --- | --- |
| `0x0000` | 4 | `CORE` |
| `0x0004` | 16 | MD5 of everything from `0x0014` to the end |
| `0x0014` | `0x900` | Profile 1 |
| `0x0914` | `0x900` | Profile 2 |
| `0x1214` | `0x900` | Profile 3 |

With a wrong MD5 the game says "Load failed. Do you want to try again?". After any change, calculate it again.

### Profile

| Offset | Size | Contents |
| --- | --- | --- |
| `0x000` | 256 | Name, ended by a zero. `_emptyslot` when the profile is free. The bytes after the zero have no meaning (`0x01`, or the rest of an older name) |
| `0x100` | 256 x 8 | Values: hash of the name (4 bytes), value (4 bytes). Unused places are zero |

A value is found by its hash, not by its place. The first 52 are always there, in the order below. The game adds the others at the end when it needs them.

### Hash of a name

```python
def name_hash(name: str) -> int:
    value = 0
    for char in name.lower().encode("ascii"):
        value = (value * 0x183 + char) & 0xFFFFFFFF
    return value
```

The same hash is used for menus and texts. All the names below were found by calculating it on the names in the game: none is guessed from its position.

### Values

| Place | Name | Type | New profile | Meaning |
| --- | --- | --- | --- | --- |
| 0 | `_ARCADE_EASY` | 0 or 1 | 1 | Arcade, Easy is open |
| 1, 2 | `_ARCADE_MEDIUM`, `_ARCADE_HARD` | 0 or 1 | 0 | Arcade, Medium and Hard are open |
| 3 | `_ENDARCADE` | 0 or 1 | 0 | Arcade finished: opens Extreme |
| 4 to 12 | `_STORY02` to `_STORY10` | 0 or 1 | 0 | That bomb of the story is open. It also opens the challenge **before** it: `_STORY02` opens Challenge 1 |
| 13 | `_ENDSTORY` | 0 or 1 | 0 | Story finished: opens Special |
| 14 to 23 | `HISCORE_STORY01` to `10` | points | 1000 | Record |
| 24 to 33 | `HISCORE_CHALLENGE01` to `10` | milliseconds | 10 minutes for 1 to 3, 15 for 4 and 5, 20 for 6 and 7, 25 for 8 to 10 | Best time |
| 34 to 37 | `HISCORE_ARCADEEASY`, `MEDIUM`, `HARD`, `EXTREME` | points | 1000 | Record |
| 38 to 40 | `HISCORE_SPECIAL01` to `03` | points | 1000 | Record: Evasion, Follow Sequence, Deflector |
| 41 to 48 | `HISCORE_SPECIAL04` to `11` | milliseconds | 30 minutes | Best time: Ball, Wires, Robot, Maze Chase, Train, Mirror, Pulley, Detonator Lasers |
| 49 | `_LANGUAGE` | number | 0 | Language. Only 0 seen, in English |
| 50, 51 | `_MUSIC`, `_SFX` | float | 1.0 | Volumes. Only 1.0 seen |
| 52 and after | `tutorialwirestile`, `tutorialball`... | 0 or 1 | missing | That explanation was already shown |

- There is room for 256 values. The game has about 50 explanations, so it should never fill.
- The HIGH SCORES page puts the three profiles together and shows the best one with its name. The initial values appear under the name `CORE`.
- Challenge 10 should open with `_ENDSTORY`, because no `_STORY11` exists. With every value at 1 it is open; `_ENDSTORY` alone was not looked at closely.

## In memory

While the game runs, `0x0897EA8C` points to the object that holds the profiles (class `0x08986330` at `+0x20`). From `+0x2C` it has three pointers, one for each profile, to a table of values like the one above. Changing a value there has effect at once. The copy for the file is another one: do not touch it, or the MD5 will not match.

## What was checked

| Change | Result |
| --- | --- |
| One byte changed, old MD5 | "Load failed" |
| Places 0 to 13 set to 1, new MD5 | Everything is open, and every mode starts |
| Only `_ENDSTORY` | Special is open; Challenge is not |
| Only `_ENDARCADE` | Extreme is open; Medium, Hard, Challenge and Special are not |
| Only `_STORY02` | Challenge 1 is open |
| `_STORY02` to `_STORY04` | Challenges 1 to 3 are open |
| Second profile, 7,777 points and 123,456 in Challenge 1 | HIGH SCORES shows its name, 007777 and 02:03.4 |
| Bomb 1 finished in the game | The game itself wrote `_STORY02`, the record and six explanations |
