# Playlist text is drawn with our own bitmap-font loader, not Pango

Pixel parity on the three skinned windows is a hard acceptance gate, and
playlist rows are the one place it is not free: `playlist_list.c` draws them
with a `GdkFont` X core font defaulting to
`-misc-fixed-medium-r-semicondensed--12-110-75-75-c-60-iso10646-1` (6×12
bitmap), which GTK4 has no API for. We load the same BDF/PCF glyph data
ourselves and blit cells through the same path the skin font already uses,
rather than adopting Pango.

## Considered options

- **Pango/Cairo** — the idiomatic GTK4 answer, portable and maintainable, but
  it will not reproduce X core font rasterization, so playlist text would
  silently fall out of the pixel-parity gate.
- **Direct Xlib core-font drawing** on the X11 backend — pixel-identical, but
  X11-only, and it fights GTK4's redraw model: GTK4 owns the surface, so raw
  Xlib writes are clobbered unless round-tripped through `XGetImage`.

## Consequences

- We own a small font loader and must reimplement the 25–400% scale ladder
  that previously came free from XLFD name rewriting.
- Custom `playlist_font` values are limited to bitmap fonts (BDF/PCF); a
  scalable TTF cannot be rendered this way. The preferences font picker is
  therefore a list of available bitmap fonts rather than `GtkFontDialog`.
- Parity is only required at default fonts (the approved scope covers skin
  scale and shade state, not user-chosen fonts), so a fallback path remains
  available for non-default configurations.
