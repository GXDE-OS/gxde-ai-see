---
name: gxde-os
description: Use when the user asks about GXDE OS system load, memory, Control Center navigation, or desktop wallpaper. Includes the safe gxde-ai-controller CLI and MCP tools.
---

# GXDE OS desktop operations

Use the dedicated `gxde_system` MCP tools for desktop queries and navigation. If a model or session cannot call MCP reliably, invoke the bounded `gxde-ai-controller` CLI with one of the documented subcommands below. Never replace these tools with arbitrary shell commands, `gsettings` writes, or arbitrary D-Bus calls.

## Capabilities

- `get_system_status` / `gxde-ai-controller status`: read Linux load averages (1, 5, and 15 minutes), runnable/total process counts, and memory values from procfs. Report byte units clearly; load averages are not percentages.
- `get_wallpaper` / `gxde-ai-controller wallpaper`: report the current wallpaper URI and whether its local file exists.
- `open_control_center(module)` / `gxde-ai-controller open-control-center MODULE`: open a Control Center section without changing settings. Allowed module IDs: `accounts`, `cloudsync`, `display`, `defapp`, `personalization`, `network`, `bluetooth`, `sound`, `datetime`, `power`, `mouse`, `keyboard`, `wacom`, `update`, `systeminfo`.
- `set_wallpaper(path)` / `gxde-ai-controller set-wallpaper PATH`: changes the desktop wallpaper to a readable local image. This is a system write. Explain the selected image and use the active AI Core approval policy; never try to bypass its permission decision. Afterward report whether the controller verified the resulting URI.

The controller rejects unknown tools and Control Center module IDs and accepts no arbitrary command or D-Bus method. If a command or service is unavailable, report that clearly; do not claim the operation succeeded without the controller's result.
