# AmiWriterMUI Concepts

This file is a guided tour of the core ideas in `main.c` without splitting the
code into multiple modules. The goal is to keep the project approachable while
still making it easy to follow.

## Architecture at a glance
- `main.c` owns all logic and UI.
- MUI objects live as globals so they are easy to reference from handlers.
- The event loop is a single `MUIM_Application_NewInput` loop.

## Tabs (Register group)
- Tabs are implemented with a `RegisterObject`.
- Each tab is a `struct Tab` holding the editor pointer, path, and title.
- `add_tab()` and `close_tab()` manage the Register group and title list.
- `refresh_titles()` rebuilds the `MUIA_Register_Titles` array.

## Editor creation
- `create_editor()` builds a `TextEditorObject` with fixed font, wrap, and the
  background color.
- When a tab is created, the editor is added to the Register group and the
  active page is switched to the new tab.

## File open/save
- `pick_file()` uses ASL to open a file requester.
- `load_file_into_tab()` loads a file into the active editor and updates the
  tab title.
- `save_file_from_tab()` exports text from TextEditor and writes it to disk.

## Clipboard history
- History entries are stored in a `ListObject` inside a `Popobject`.
- `capture_selection_to_history()` only captures a marked selection, not the
  full document.
- `add_history_entry()` keeps the list short and avoids duplicate consecutive
  entries.
- A list selection inserts the text into the active editor.

## Syntax coloring
- `init_color_map()` grabs pens from the current screen ColorMap.
- `apply_syntax_colors()` walks each line and sets colored blocks for:
  keywords, types, constants, strings, comments, numbers, and preprocessor
  lines.
- Highlighting is best-effort and intentionally simple.

## Drag-and-drop
- The window is marked as an AppWindow and routes `AppMessage` to a hook.
- The hook resolves dropped paths and opens them in a tab.

## Where to start editing
- UI tweaks: the layout in `main()` under `WindowContents`.
- Colors: `init_color_map()` and `create_editor()`.
- Editor behavior: `apply_syntax_colors()` and the menu actions.
