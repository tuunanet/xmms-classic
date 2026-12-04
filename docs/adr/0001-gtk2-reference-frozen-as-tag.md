# The GTK2 reference is frozen as a tag, not kept in the tree

The GTK4 migration needs a GTK2 baseline to compare against, but `xmms/` is
not self-contained: it shares toolkit-bound code with the plugin trees (21
dialog files, 9,345 lines) and with `libxmms` (`dirbrowser.c`, `xentry.c`,
1,208 lines, where `dirbrowser.h` is an installed header used by plugins). One
source file cannot compile as GTK2 in one build tree and GTK4 in another, so a
*live* in-tree reference would have required holding roughly 10,500–22,000
lines in two toolkits at once. We instead froze the last GTK2 state at tag
`gtk2-reference` (`5f67e1a`), build and run it from its own worktree
(`git worktree add ../xmms-gtk2-reference gtk2-reference`), and port the live
tree to
GTK4 in place — `xmms/` becomes the GTK4 frontend rather than sitting beside a
`gui-gtk4/` copy.

## Considered options

- **Live dual stack** — `xmms/` untouched and built alongside a new GTK4
  directory. Rejected: every plugin dialog and `libxmms` widget would need a
  second maintained copy for as long as the reference exists.
- **Shared core behind an observer interface** — halves that duplication by
  breaking the ~90 core→UI call sites (`playlist.c` 53, `controlsocket.c` 27).
  Rejected: it modifies the very oracle the migration is judged against.
- **`gui-gtk4/` as a full mirror** — rejected: it duplicates ~11,600 lines of
  non-UI code and the directory name misrepresents a tree that is only ~40%
  UI.

## Consequences

- The runnable reference is one command away but not in the working tree; the
  old source is not diffable side-by-side with the new without checking the
  worktree out.
- Porting in place keeps `xmms/` wired into the makefiles, translation lists,
  tests, packaging and docs, so none of those paths had to be rewritten.
- Removing the reference later is the maintainer's decision alone, made at a
  time of their choosing. No ticket and no milestone triggers it.
