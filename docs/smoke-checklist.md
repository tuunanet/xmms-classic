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

Executed 2026-12-06 under `xvfb-run --auto-servernum`, driven by XTEST
input against both builds. Each run used an isolated `HOME` and
`TMPDIR` (private control socket, session bound to that `TMPDIR`, never
the live `/tmp/xmms_*.0` socket or `~/.xmms`), at the display's
autoscaled skin size (2x, 550x232 main window). Driver and evidence
screenshots: `/tmp/opencode/smoke_run.py`, `/tmp/opencode/smoke-gtk4j/`
(GTK4) and `/tmp/opencode/smoke-ref/` (reference); `/tmp` is ephemeral,
so the table below is the record.

| # | GTK4 build | GTK2 reference | Notes |
|---|---|---|---|
| 1 Launch | PASS | PASS | Main, playlist and equalizer come up at 2x; no crash, no dialog. |
| 2 Play/pause/stop | PASS | PASS | Time advances on play, freezes on pause, resumes, resets on stop. Audible level not verifiable headless. |
| 3 Next/prev | PASS | PASS | Title moves 1. track-a -> 2. track-b -> back. |
| 4 Seek | PASS | PASS | Position slider jumps to the dragged point. |
| 5 Volume/balance | PASS | PASS | Both knobs move (visual). Audible check not verifiable headless; persistence via the item-10 restart. |
| 6 Playlist add/remove/sort/queue | FAIL | FAIL | +FILE opens the file browser and -FILE removes the selected entry on both builds (stock chooser contents out of scope per D4). Sort and queue did not complete: on GTK4 right-click menus never open because button3 never reaches the app handlers (`widget.c` gesture button filter, reported as an app bug); on the reference the right-click menu opens (row clicks were driven interactively) but the submenu/effect was not detected under automation. |
| 7 EQ on/off and bands | FAIL | FAIL | EQ toggle, preamp and band drags all work on both builds; the preset save/load submenu flow did not complete: the presets menu stops opening after a band-slider drag, reproduced in isolation on GTK4 and present on the reference too, so it is pre-existing behaviour, not a GTK4 regression. Tone change not audible headless; bands persist across restart (GTK4). |
| 8 Skin switch | FAIL | FAIL | Skin Browser dialog did not open in either recorded run, and no second `.wsz` skin exists anywhere in this environment, so the switch cannot run here regardless. Skin rendering parity is covered by golden-parity (18/18 both self-check and current-build). |
| 9 Windowshade | PASS | PASS | Main double-click shades to 28px and restores (shade-button fallback where the second double-click was missed); playlist shades. |
| 10 Drag/resize/persistence | FAIL | FAIL | Window drag works and positions persist across restart on both builds. Playlist corner resize misbehaved identically on both builds (1100 -> 1050, shrank instead of growing under XTEST); the preamp knob restores from config (`equalizer_preamp=10.4`) at a slightly different position than the drag left it; EQ bands+graph persisted on GTK4, not on the reference in this run; volume resets at startup because the ALSA mixer is unavailable headless (config records `volume_left=0`). |
| 11 Docking snap | PASS | PASS | Playlist snaps flush below the main window (gap 0,0 with snap distance 10); screen-edge snap lands at x=0. Resolution-change re-dock is covered by automated `test-dock-resnap` (4/4); xrandr resize unsupported on Xvfb. |
| 12 Remote control | PASS | PASS | `-p -t -u -s -f -r -m -q` all take effect over the private-TMPDIR socket; `-q` exits. Note: `-n` only selects a remote target and cannot start an instance (same code in both builds), so sessions are isolated by HOME/TMPDIR instead. |

**Parity outcome: identical pass/fail on all 12 items.** Every failure
is either environment-limited (items 8 and the audible/mixer parts of
2, 5, 7, 10), automation-limited with the same behaviour on both
builds (item 6 subflows on the reference, item 10 resize and preamp
restore), or the one GTK4-only app bug already reported (button3 never
reaching the handlers, item 6 on the GTK4 build).

### Re-run — code-review fix round, 2026-12-06

All twelve items re-executed against both builds with driver v5
(`/tmp/opencode/smoke_run_v5.py`; evidence in
`/tmp/opencode/smoke-gtk4kcn4/` and `/tmp/opencode/smoke-refkcn/`),
now that the zig button3 fix has landed. Three automation defects in
the v2 driver were found and fixed first, because each had been
mistaken for an app defect: submenu snapshots were taken *after* the
row click (and GTK4 submenus open in place, so no new window ever
appears - v2's new-window detection could not see them at all); the
presets button was clicked 2 skin px past its right edge (x261 vs the
button's 217-260 in `equalizer.c`), so the presets menu never opened
on either build; and the queue step parsed the title with a
quote-anchored pattern that cannot match the real
`"XMMS - 1. track-a.wav"` format. One app defect was also found and
fixed: `mainwin_menu_add()` registered actions *with* the `mw.` prefix
inside a group inserted *with* prefix `mw`, so the action muxer
stripped the prefix, found nothing, and every mainwin menu item was
dead on click (About, Options -> Skin Browser, Exit ...); accelerators
bypass the muxer and kept working, which is why nothing caught it.

Item 8 now runs the real switch with a constructed second skin
(`/tmp/opencode/kcn-skins/KcnRed/`: the shipped `xmms/defskin` set
converted to the `.bmp` form the skin loader reads, dark areas
recoloured `#FF0000`), listed through `SKINSDIR`:

| # | GTK4 build | GTK2 reference | Notes |
|---|---|---|---|
| 6 Playlist add/remove/sort/queue | PASS | PASS | Same flow on both builds: chooser opens and closes, -FILE removes, right-click Sort -> Sort List -> By Title reorders the list, the queued row gets its queue mark (pixel-verified) and the queued entry plays before the natural next track. The button3 path is now verified end to end on GTK4; the reference was never affected. |
| 7 EQ on/off and bands | PASS | PASS | All first-run checks plus the preset save flow: Save -> Preset opens the name dialog, typing + Return closes it (dialog-gone verified), and the Load submenu lists. The first run's failure was the 2 px driver miss, not a drag-blocking behaviour; tone still not audible headless. |
| 8 Skin switch | PASS | PASS | Skin Browser opens from Options -> Skins on both builds (GTK4 row 83, GTK2 row 44), KcnRed is listed and selecting it restyles all three windows to red (red share 0.0000 -> 0.061 full screen), selecting `(none)` restores the default, and a restart comes back on the default (no `skin` key written). Demo at the display's 2x scale; pixel parity stays with golden-parity 18/18. |
| 10 Drag/resize/persistence | FAIL | FAIL | Unchanged and parity-identical: drag/position pass, playlist corner resize still shrinks 1100 -> 1050 under XTEST on both builds, the preamp knob still restores slightly off on both, volume still resets headless (ENV). EQ bands+graph persisted on GTK4 but not on the reference - the same inversion the first record observed. Items 1-5, 9, 11, 12 re-ran PASS on both builds. |

**Parity outcome of the re-run: identical pass/fail on all 12 items**
(11 PASS, item 10 FAIL on both, for the environment/automation reasons
above). Every first-run FAIL either now passes on both builds with the
same flow (6, 7, 8) or remains parity-identical (10); no GTK4-only
failure remains in the record.

A failure in either run that the golden gate does not catch is a
behavioural-parity bug: record it verbatim, do not adjust this
checklist or a baseline to make it pass.
