# Gaps to fill in Venule

Noted on 2026-12-30 with Venule 0.2.0, while importing a Postman export of
2213 requests. "Seen" means it happened in a test; "from the tool list" means
the MCP schema or the usage text has no such option; "from the code" means
the app's source has no way to do it.

## Venule MCP

| # | Gap | Effect on this export | Suggested change |
|---|---|---|---|
| M1 | No tool creates a collection or folder (tool list) | All requests sit flat in "From AI" | `create_folder(name, parent, workspace)` |
| M2 | No import or export tool (tool list) | The Postman file can only be imported by hand | `import_file(path, workspace)`, `export_collection(collection, path)` |
| M3 | No tool creates or changes environments or variables (tool list) | `base_url`, `sessionid` and the rest must be typed in the app | `create_environment`, `set_variable`, with a secret flag |
| M4 | No update, move or delete tool (tool list) | A rerun of the export would add duplicates, and mistakes need the app | `update_request`, `move_request`, `delete_request`; or create-or-update by a stable key |
| M5 | `create_request` takes the body as text only (tool list) | 43 upload requests have no file field | Structured form fields, including files |
| M6 | `create_request` has no description (tool list) | View name, source line and notes are lost | A `description` argument, returned by `get_request` |
| M7 | `create_request` has no sign-in and can't use secret variables (tool list) | The session cookie and tokens must be plain variables | Allow a sign-in that refers to a secret variable by name; ask the person once |
| M8 | Query parameters can't be added switched off (tool list) | Optional filters are sent empty, e.g. `?page=` | A `query` list with `on` and `off` |
| M9 | One request per call (seen: 2,212 calls took 98 s) | Large imports are slow | `create_requests` taking a list, saved in one transaction |

## Venule app and command line

| # | Gap | What happened | Suggested change |
|---|---|---|---|
| A1 | `venule run` sends unresolved variables as they are (seen) | 669 requests went out with a literal `{{name}}` in the URL and counted as PASS | Fail or skip with "record_id has no value"; add a flag to allow it |
| A2 | An empty file field gives an unclear error (seen) | The 43 uploads failed with "Failed to open/read local data from file/application" | Name the field: "Choose a file for upload_file" |
| A3 | No dry run, and no way to choose a folder or method (usage text) | Checking an import means sending every request, including ones that change data | `--dry-run`, `--folder`, `--method GET` |
| A4 | A database that can't be opened gives an internal error (seen) | "blood failure: bsqlite.Error" when its folder was not writable | Say which file can't be written, and why |
| A5 | `venule run --help` fails (seen) | "--help needs a value" | Print the usage; also support `--version` |
| A6 | Folders can't all be folded at once (from the code) | Each folder folds only by its own arrow or the Left key, one at a time (`Msg.Fold` in `app.blood`, `node_cells` in `view.blood`). A big import opens fully unfolded | "Fold all" and "Unfold all" beside the + in the Collections header; Alt+click on a folder's arrow folds or unfolds everything below it |
| A7 | Environments can't be imported or copied from other environments (from the code) | The Environments header has only "New environment". A Postman environment file imports only through Collections, Import. Duplicate copies an environment within its own workspace (`App.duplicate`) | Import in the Environments header; "Copy to workspace"; "Add variables from another environment", with keep, replace or skip for each name, as the import page does |
| A8 | No context menu and no hover actions (from the code) | A row in the side list only opens on click. Delete, duplicate and export are in the open page's More menu (`App.page_deeds`), so a request must be opened before it can be deleted, then deleted with two clicks. Nothing answers a right-click, though the UI library reports one | A right-click menu and a few hover buttons on each kind of row. Plan in [context-menus.md](context-menus.md) |
| A9 | A collection can't be moved into another collection or another workspace (from the code) | Within a workspace a collection can be dragged into another one, but only while the search is empty, and no command does it (`drop_at`, `move_to` in `organize.blood`). Nothing moves anything between workspaces | "Move to..." on collections, folders and requests, choosing a workspace, then a collection or folder. A move to another workspace takes the collection's own environments along, and says so |
| A10 | Environment variables can't be moved, put in order or filtered (from the code) | The rows have on, name, value, secret and remove only (`one_row` in `view_request.blood`). New ones go at the end, and a long list has to be read through | Drag to reorder, plus Move up and Move down; "Move to" and "Copy to" another environment; a filter by name or value above the list. The same rows serve query, headers, form fields and folder variables, so all of them get it |
| A11 | Search results don't show the folder a request is in (from the code) | Matches are listed flat with method and name only (`App.arrange`), so two requests of the same name can't be told apart | The folder path after the name, quieter and cut from the left when long, on the same line; "Show in folder" clears the search and opens the folders down to it |
| A12 | The file dialog sometimes opens but no file can be picked (seen, cause not confirmed) | Venule starts another program for the dialog (`pick.blood`): osascript on macOS, zenity on Linux. On macOS 14 and later, `activateIgnoringOtherApps` can be ignored, so the dialog may open without becoming the active window. Also, while one dialog is open a second Choose press is dropped without a word (`Engine.dialogs`), so a dialog left behind the window makes Choose look dead | On macOS, have Venule give way to the dialog before starting it, or open the panel from `native/venule.c`. When Choose is pressed with a dialog open, bring it forward or say "A file dialog is already open" |
| A13 | No way to switch the theme (from the code) | Venule is dark only. The colours are constants in `style.blood`, checkboxes ask for `.Dark`, and a few colours are written in place (`main_button` in `view_menu.blood`, `view_pane.blood`) | A Theme setting under Settings, General: Dark, Light or the system's. Colours come from one palette, and the dark palette keeps today's values exactly |

### Not checked yet

- [ ] Import through the app's Import button. Only `venule run FILE` was tested, which reads the same file but does not save it.
- [ ] Whether an import keeps folder nesting and descriptions. `get_request` returns no description, so they may be dropped.
- [ ] Whether switched-off query parameters and environment variables stay visible, and off, after an import. They were correctly not sent.
- [ ] Which system the file dialog fails on, and in which folder. If only in Desktop, Documents or Downloads on macOS, privacy settings may be hiding the files from the dialog.
- [ ] Whether "import environments from environments" means a Postman environment file, another workspace's environments, or another environment's variables. A7 covers all three.
