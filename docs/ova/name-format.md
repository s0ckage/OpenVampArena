# Player name formatting

The palette codes `^0` through `^9` and the OSP controls `^xRRGGBB`, `^B`, `^b`, `^F`, `^f`, `^N` and `^n` keep their existing meanings. Color components accept six hexadecimal digits in either case.

| Code | Applies to |
| --- | --- |
| `^#RRGGBB` | Foreground from this point |
| `^YRRGGBB` | Background from this point |
| `^yRRGGBB` | Background of the next displayed Unicode character |
| `^Z` | Clear background and any pending one-character background |

`^N` also clears backgrounds. A name segment boundary resets all formatting. A space consumes a one-character background and draws a colored cell. For example, `^#FFFFFF^Y16304FOpen^Z^y760B22Vamp` places a blue background behind `Open` and a red background behind `V`.

Scoreboard, MVP and spectator views can display the OSP effect phases. Other name views use a fixed glyph run, with both flash branches visible. Chat and the native console use the established palette formatting for incoming messages. The killfeed uses team colors.
