# Sourced assets

Everything in the game is made for it (code, procedural geometry and shaders, the Blender-script ant, synthesised
sounds) except what is listed here. Only CC0 material is allowed (`CLAUDE.md`).

| Asset | Where in the repo | Source | Licence | Notes |
|---|---|---|---|---|
| Button prompt icons: 17 light keyboard and mouse keys, 11 Xbox Series buttons (28 in all) | `Content/Leafline/UIRaw/Key_*.pngraw`, `Pad_*.pngraw` | "Xelu's FREE Controller Prompts" by Nicolae (Xelu) Berbece, updated by Paul Paun (2021), https://thoseawesomeguys.com/prompts/ (downloaded 13 Nov 2026; the G key, for the bird's drop action, on 14 Nov from `Keyboard & Mouse/Light/G_Key_Light.png`; the right mouse button, for the puff shot's cancel, on 29 Nov from `Keyboard & Mouse/Light/Mouse_Right_Key_Light.png`, the page and the pack's `Readme.txt` still stating CC0) | CC0 1.0 (public domain), stated on the page and in the pack's `Readme.txt` | Chosen by the owner (13 Nov). Transparent borders trimmed, resized to 64 px tall (Lanczos), saved without metadata (checked with `Tools/strip_image_metadata.py`) and renamed `.pngraw` so the editor does not import them. No PlayStation icons: every pad shows the Xbox-style buttons. Loaded at runtime by `UI/PromptIcons.cpp`. Crediting is optional; the pages credit the pack anyway. |
