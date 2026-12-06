# Manual smoke checklist — behavioural parity (epic D4)

Parity has two gates (decision D4): pixel parity on the three skinned
windows, automated by `test-golden-parity` inside `make check`, and
behavioural parity — this checklist. Run it **once against the frozen
GTK2 reference** and **once against the GTK4 build**, then record both
runs under [Execution record](#execution-record). Scope follows D5:
default config, default fonts, skin scales 1×/2×/3× where an item says
so; stock GTK dialogs are out of scope.

## Environment

- **X11 required.** From a Wayland session either
  `env -u WAYLAND_DISPLAY` or `GDK_BACKEND=x11` must prefix every
  launch — GTK4 would otherwise pick the Wayland backend and the X11
  code paths this checklist exercises never run.
- **Reference:** `/home/tuunanet/git/tuunanet/xmms-gtk2-reference/xmms/xmms`
  (tag `gtk2-reference`, see `docs/adr/0001-gtk2-reference-frozen-as-tag.md`).
  Never point at `../xmms-gtk2` — different, stale repository.
- **GTK4 build:** `xmms/xmms` from a full `make`.
- Headless: `xvfb-run --auto-servernum env -u WAYLAND_DISPLAY ./xmms/xmms`
  (or `GDK_BACKEND=x11`), but a human at a display is still needed to
  interact — see Execution record.
- Both builds read the same `~/.xmms` config, so settings made in one
  run are visible in the next: that is deliberate (same config on both
  sides is what makes the comparison fair).

## Preconditions

- A playlist of at least four tracks, including one file of five
  minutes or more (for seek) and one with a known artist/title.
- EQ off, shuffle and repeat off, window position saving on.
- Sound output available for the audible items; if the machine has
  none, mark items 5 and 7 "visual only" in the record and note it.

## Checklist

Expected behaviour is "the same on the reference and on the GTK4
build" unless a cell says otherwise. Tick each column per run.

| # | Area | Steps | Expected |
|---|------|-------|----------|
| 1 | Launch | Start the binary. | Main window opens with the default skin at the scale the display asks for; no crash, no dialog. |
| 2 | Play / pause / stop | Press play, let it run ~10 s, pause, resume, stop. | Play: time counter ticks and the position slider advances. Pause: time freezes, resume continues from there. Stop: time resets to 0:00 and the position returns to the start. |
| 3 | Next / prev | Press next twice, then prev. | Each press switches the playing entry; playlist selection and title follow; prev behaves as on the reference (track restart rules included). |
| 4 | Seek | While playing, drag the position slider to the middle of the long file, release. | Playback jumps to that point; the time display matches the new position; the slider does not snap back. |
| 5 | Volume / balance | Drag volume from min to max and back; drag balance full left, centre, full right. | Loudness and stereo image follow the sliders (audible); slider positions persist across a restart. |
| 6 | Playlist add / remove / sort / queue | Add files with `+` and the file browser; remove the selected entry; right-click → sort by title; queue two entries (right-click → queue), let playback reach them. | Added entries appear; removed entry disappears without disturbing playback of another track; sort reorders the list; queued entries are marked, play after the current track, and the mark clears afterwards. |
| 7 | EQ on/off and bands | Open the equalizer (EQ button). Toggle EQ on/off; move the preamp and two band sliders; Presets → save, then load; restart and check. | On/off audibly changes the sound; band and preamp moves change the tone; preset round-trips; settings persist across restart. |
| 8 | Skin switch | Options → Skins → pick another skin; repeat at 1×, 2×, 3× if installed. | All three windows restyle together and stay crisp at each scale (golden parity covers the pixels; this checks the switch itself). |
| 9 | Windowshade | Double-click the main window titlebar; restore; repeat on the playlist window. | Main shades to the 14 px strip at 1× (28/42 px at 2×/3×) and restores to the previous size; same for the playlist window; geometry matches the reference. |
| 10 | Drag / resize | Drag the main window around; resize the playlist with its corner grip; close and reopen the player. | Windows move and resize smoothly; positions are restored on reopen (position saving on). |
| 11 | Docking snap | Drag each window within a few pixels of another XMMS window, then near a screen edge; change the screen resolution and back. | Windows snap edge-to-edge within the snap distance and the group stays inside the screen; after the resolution change they re-dock (automated geometry twin: `tests/test-dock-resnap`). |
| 12 | Remote control | With the player running, run `xmms -p`, `-t`, `-u`, `-s`, `-f`, `-r`, `-m`, `-q` from a terminal. | Each command affects the running instance (play, toggle, pause, stop, next, prev, show main window, quit) and the second instance exits without opening a window. |

## Execution record

Paste completed runs here (or into the epic's gate comment): date, build
commit, operator, per-item ✓/✗ with notes for every ✗.

| Run | Date | Commit | Operator | Result |
|-----|------|--------|----------|--------|
| GTK2 reference | — | — | — | **Not executed yet.** Requires an interactive X display with input synthesis; no input tool (xdotool/xte) exists in the implementer environment. Gate-time activity. |
| GTK4 build | — | — | — | **Blocked:** `xmms/xmms` does not link yet (`xmms/playlist.c` GTK2 calls, qb3/gh9 in flight). Activates at the epic gate. |

A failure in either run that the golden gate does not catch is a
behavioural-parity bug: record it verbatim, do not adjust this
checklist or a baseline to make it pass.
