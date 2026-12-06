# XMMS

A Linux multimedia audio player whose chrome is drawn from classic WinAmp
skins rather than from stock toolkit widgets.

## Language

**Skin**:
The set of bitmaps and layout data that determines a window's appearance.
_Avoid_: theme, look-and-feel

**Skinned window**:
A window whose chrome is drawn from a skin — the main player, the playlist
editor, and the equalizer.
_Avoid_: main window (ambiguous), themed window

**Widget list**:
The set of interactive regions inside a skinned window.
_Avoid_: control list, hit area

**Reference implementation**:
The GTK2 build retained for comparison during the GTK4 migration
([ADR-0001](docs/adr/0001-gtk2-reference-frozen-as-tag.md)). Its removal
is the maintainer's decision alone, made at a time of their choosing.
_Avoid_: legacy build, old code, scaffolding

**Pixel parity**:
Byte-identical rendered output between two implementations. Held as an
acceptance bar for the three skinned windows.
_Avoid_: visual parity, looks the same
