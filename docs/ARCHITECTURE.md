## Architecture

`xmms/` contains GTK4 UI code and playback glue.
`libxmms/` provides shared helpers and Unix-socket remote control.
Input, Output, Effect, Visualization, and General plugins load dynamically.
`tests/`, `packaging/`, and `tools/` protect build and release boundaries.
