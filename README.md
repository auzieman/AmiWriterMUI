# AmiWriterMUI

AmiWriterMUI is a minimal MUI-based text editor for AmigaOS 4.1 that uses
TextEditor.mcc. It supports open/save, copy/paste/undo, and a first-pass C
syntax colorizer.

## Requirements (target)
- AmigaOS 4.1
- MUI (muimaster.library)
- TextEditor.mcc installed (usually `MUI:Libs/mui/TextEditor.mcc`)

## Build (cross-compile with docker)
This project expects the OS4 SDK inside the docker image. Run:

```
sudo docker run --rm -v /home/auzieman/Projects:/Projects \
  rolfkopman/os4env /bin/bash -lc "cd /Projects/AmiWriterMUI && make clean && make"
```

The output binary is:

```
AmiWriterMUI/AmiWriterMUI
```

## Run (target)
Copy `AmiWriterMUI` and the `include` folder if you need it for headers in
future builds (not required to run) to your target machine. Launch the binary
from Workbench or Shell.

## Features
- File open/save via ASL requester
- Copy/Paste/Undo
- Basic C syntax coloring (keywords, strings, comments, numbers, types, constants, preprocessor lines)
- Manual `Recolor` action in the Edit menu

## Notes
- Coloring is applied on file load and when you use `Edit -> Recolor`.
- The palette is VSCode Dark+ inspired; background follows your MUI theme.
- Syntax highlighting is best-effort and intentionally simple.
- If TextEditor.mcc is missing, the app will not open its editor gadget.

## Troubleshooting
- If the build fails with missing `exec/types.h`, you are compiling outside
  the OS4 SDK environment. Use the docker command above.
