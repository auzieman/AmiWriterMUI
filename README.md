# AmiWriterMUI

AmiWriterMUI is a minimal MUI-based text editor for AmigaOS 4.1 that uses
TextEditor.mcc. It supports open/save, copy/paste/undo, and a first-pass C
syntax colorizer. This repo is intentionally small and approachable so you can
use it as a template or tutorial for your own MUI apps.

![Current screenshot](screenshot.png)

## Requirements (target)
- AmigaOS 4.1
- MUI (muimaster.library)
- TextEditor.mcc installed (usually `MUI:Libs/mui/TextEditor.mcc`)

## Build (cross-compile with docker)
This project expects the OS4 SDK inside the docker image.

1. Start the build:

```
sudo docker run --rm -v /home/auzieman/Projects:/Projects \
  rolfkopman/os4env /bin/bash -lc "cd /Projects/AmiWriterMUI && make clean && make"
```

2. The output binary is:

```
AmiWriterMUI/AmiWriterMUI
```

## Run (target)
1. Copy `AmiWriterMUI` to your AmigaOS 4.1 machine.
2. Ensure `TextEditor.mcc` is installed in `MUI:Libs/mui/`.
3. Launch from Workbench or Shell.

If the editor gadget fails to open, the class is usually missing.

## What This Example Shows
- Creating a MUI application and window
- Wiring a GadTools-style menu into MUI
- Using TextEditor.mcc for editable text
- Handling menu actions and the MUI input loop
- Using ASL for open/save
- Applying basic C syntax coloring

## Features
- File open/save via ASL requester
- Copy/Paste/Undo
- Basic C syntax coloring (keywords, strings, comments, numbers, types, constants, preprocessor lines)
- Manual `Recolor` action in the Edit menu

## Notes
- Coloring is applied on file load and when you use `Edit -> Recolor`.
- The palette is VSCode Dark+ inspired; background follows your MUI theme.
- Highlighting is intentionally simple and meant as a starting point.
- Syntax highlighting is best-effort and intentionally simple.
- If TextEditor.mcc is missing, the app will not open its editor gadget.

## Quick Code Walkthrough
- `open_libraries()` opens `muimaster.library`, `intuition.library`, and `asl.library` and grabs interfaces.
- `init_color_map()` sets up a small pen palette and assigns it to `MUIA_TextEditor_ColorMap`.
- The window is created via `ApplicationObject` and `WindowObject`, with `TextEditorObject` as the main editor.
- Menu actions are wired with `MUIM_Notify` and handled in the `MUIM_Application_NewInput` loop.
- `apply_syntax_colors()` scans the editor text and uses `MUIM_TextEditor_SetBlock` to color ranges.

## Troubleshooting
- If the build fails with missing `exec/types.h`, you are compiling outside
  the OS4 SDK environment. Use the docker command above.
- If `Open...` or `Save...` does nothing, verify ASL is available and
  `asl.library` opens successfully on the target.

## Next Steps
- Improve the highlighter (multi-line strings, macros, more keywords)
- Add auto-recolor on idle or after edits
- Add a status bar for line/column and modified state
