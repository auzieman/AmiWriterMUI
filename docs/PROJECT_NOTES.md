# Project Notes

This file records how the project was built and the collaboration patterns
that kept the code simple and stable.

## Setup Snapshot
- Target: AmigaOS 4.1 on A1222.
- UI toolkit: MUI with TextEditor.mcc.
- Cross-compile: `rolfkopman/os4env` docker image + OS4 SDK.
- Target test: real hardware (and occasional emulation for quick checks).

## Collaboration Style
- Keep everything in a single `main.c` until it becomes hard to follow.
- Prefer small, readable helpers over deep abstractions.
- Use SDK examples as primary references (avoid off-platform forks).
- Verify changes on target hardware early, then refine.

## Contribution Notes
- This project was built with iterative prompts, quick builds, and on-device
  validation to stay aligned with AmigaOS 4.1 behavior.
- The AI assistant focused on clean MUI patterns, stable build steps, and
  incremental feature additions while keeping the code approachable.

## Future Cleanups
- If `main.c` grows further, split into a few small modules (UI, file IO,
  syntax coloring).
- Document the syntax color rules more formally.
