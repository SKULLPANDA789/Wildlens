# WILDLENS — Controls

All bindings below are read directly from the single source of truth in [bindings.cpp](../src/core/bindings.cpp) and [controls.cpp](../src/ui/controls/controls.cpp). The in-game Controls panel (`H` or `F1`) renders from the same table.

## Movement

| Action | Key | Notes |
|---|---|---|
| Walk forward | `W` | 2.5 m/s |
| Walk backward | `S` | |
| Step left | `A` | |
| Step right | `D` | |
| Sprint | `Left Shift` | Hold together with `W` (6.5 m/s). Disabled while crouching or with camera raised. |
| Crouch | `Left Ctrl` or `C` | Slower (0.85 m/s), quieter, steadier camera |

## Camera

| Action | Key / Input | Notes |
|---|---|---|
| Raise or lower camera | `Right mouse button` | Look through the viewfinder (walking speed capped at 1.05 m/s) |
| Look around | `Mouse` | Moves view/aim |
| Zoom in | `E` or `Mouse wheel up` | Camera raised |
| Zoom out | `Q` or `Mouse wheel down` | Camera raised |
| Change lens | `L` | Cycles available lenses |

## Focus

There is **no autofocus**, no target lock, and no subject tracking.

| Action | Key | Notes |
|---|---|---|
| One-shot focus | `F` | Camera raised. Measures depth once under the centre reticle and pulls focus there; stays locked until `F` or focus ring is used again. Sky or too-close subject fails without moving focus. |
| Fine-tune focus nearer | `,` | Manual focus ring |
| Fine-tune focus farther | `.` | Manual focus ring |

## Exposure

| Action | Key | Notes |
|---|---|---|
| Exposure mode cycle | `X` | Manual, Aperture Priority, Shutter Priority |
| Faster shutter | `Up arrow` | |
| Slower shutter | `Down arrow` | |
| Wider aperture | `Left arrow` | |
| Narrower aperture | `Right arrow` | |
| Higher ISO | `Page Up` | |
| Lower ISO | `Page Down` | |
| Exposure compensation up | `=` | |
| Exposure compensation down | `-` | |
| White balance warmer | `]` | |
| White balance cooler | `[` | |
| Toggle clipped highlights | `Z` | Clip warning overlay |

## Photography

| Action | Key / Input | Notes |
|---|---|---|
| Take photograph | `Left mouse button` | Camera raised (shutter does **not** focus) |
| Cycle photograph size | `R` | Standard (1800×1200), High (3000×2000), 4K long-edge (3840×2560) |
| Review photographs | `Tab` | Opens review screen |
| Field journal | `J` | Species notes, sightings, credits |

## Finding Wildlife & Navigation

| Action | Key | Notes |
|---|---|---|
| Open / close reserve map | `M` | Click an animal or objective to track it |
| Track next objective | `T` | Cycles unfinished objectives, then off |
| Find nearest animal | `G` | Cycles nearest animal by species |
| Minimap mode | `N` | Heading-up or north-up |

## Sound & Screens

| Action | Key | Notes |
|---|---|---|
| Mute / unmute all sound | `K` | Also available via the top-right speaker button |
| Show / hide controls panel | `H` or `F1` | Also available via the top-right `?` button |
| Pause menu | `Esc` | Closes open map or controls panel first |
| Performance overlay | `F3` | Shows frame/GPU/pass timings |
| End expedition | `F10` | Shows expedition summary |
