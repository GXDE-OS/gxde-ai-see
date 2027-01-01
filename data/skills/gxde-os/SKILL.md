---
name: gxde-os
description: Use when the user asks about GXDE OS system load, memory, Control Center navigation, desktop wallpaper, or package management and system update/upgrade. Includes the safe gxde-ai-controller CLI, MCP tools, and aptss-first package management guidance.
---

# GXDE OS desktop operations

Use the dedicated `gxde_system` MCP tools for desktop queries and navigation. If a model or session cannot call MCP reliably, invoke the bounded `gxde-ai-controller` CLI with one of the documented subcommands below. Never replace these tools with arbitrary shell commands, `gsettings` writes, or arbitrary D-Bus calls.

## Capabilities

- `get_system_status` / `gxde-ai-controller status`: read Linux load averages (1, 5, and 15 minutes), runnable/total process counts, and memory values from procfs. Report byte units clearly; load averages are not percentages.
- `get_wallpaper` / `gxde-ai-controller wallpaper`: report the current wallpaper (`uri`, decoded `localPath`, `fileExists`), the per-workspace entries in `workspaces`, and the GXDE slideshow state in `slideshow` (`mode`: `single` / `directory-random` / `directory` / `fixed-list`; `source`, `sourceType`, `sourceDirectory` or `category`, `order`, `policy` / `intervalSeconds`, `lockFollow`, `folders`, `showed` history, `lastChange` / `lastFile`). Slideshow settings live in `~/.config/GXDE/gxde-wallpaper-chooser/` (`slideshow.json`, `slideshow-state.json`); read them through this tool and do not write them with `gsettings` or by hand.
- `open_control_center(module)` / `gxde-ai-controller open-control-center MODULE`: open a Control Center section without changing settings. Allowed module IDs: `accounts`, `cloudsync`, `display`, `defapp`, `personalization`, `network`, `bluetooth`, `sound`, `datetime`, `power`, `mouse`, `keyboard`, `wacom`, `update`, `systeminfo`.
- `set_wallpaper(path)` / `gxde-ai-controller set-wallpaper PATH`: changes the desktop wallpaper to a readable local image. This is a system write. Explain the selected image and use the active AI Core approval policy; never try to bypass its permission decision. Afterward report whether the controller verified the resulting URI.

The controller rejects unknown tools and Control Center module IDs and accepts no arbitrary command or D-Bus method. If a command or service is unavailable, report that clearly; do not claim the operation succeeded without the controller's result.

## Package management and system update

GXDE OS ships `aptss` as the preferred package manager. For every package management operation (installing, removing, or upgrading packages, refreshing package metadata, or updating/upgrading the system), select the tool in this order of preference:

1. `aptss` — preferred on GXDE OS; always try this first.
2. `apt` — use only when `aptss` is unavailable or cannot perform the operation.
3. `apt-get` — use only as a last resort, when neither `aptss` nor `apt` is available or suitable.

Fall back to a lower-priority tool only when the higher-priority one is genuinely unavailable or fails for that operation, and state the reason for the fallback. Do not silently default to `apt`/`apt-get` out of habit. Use each tool's documented subcommands; do not fabricate `aptss` flags. Package writes and system updates still follow the active AI Core approval policy — explain the action and never bypass a permission decision.
