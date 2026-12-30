# Context menus and hover actions

A plan, written on 2026-12-30 for Venule 0.2.0. All seven phases are
built, but for the drag grip on variable rows. In search results, the
folders nearest the top give way first when the path is long. Undo lasts
until the note is closed or another page opens, or for 10 or 30 seconds if
Settings, General says so. A right-click, Shift+F10 or F2 on a row first
opens it, as a click does, so the menu's lines are those of its page. Fold
all is one button that turns into Unfold all once everything is folded.

## Where things stand

- A row in the side list does one thing: it opens. Everything else about it
  is in the open page's More menu (`App.page_deeds` in `places.blood`), so a
  request has to be opened before it can be duplicated or deleted.
- Delete takes two clicks ("Click again to delete") and can't be undone.
- Nothing answers a right-click. The UI library reports the right button
  (`ui.Button.Right` in `ui.InputKind.Down`), so no new library work is needed.
- The only hover feedback is the row's `hover_bg` and the icon tips.

## Rules that keep the current look

1. **One menu look.** Every new menu is drawn by `menu_items` in
   `view_menu.blood`: `PANEL` background, `EDGE` border, radius 7, rows of
   `HIT` (28), icons at 30 from the left, and the Trash line last behind a
   rule. `ui.kit.menu_with` has a look of its own, so it isn't used.
2. **One list of actions per kind of thing.** Each kind gets one function
   that returns its `Doing` lines, for example `App.request_deeds(id)`. The
   right-click menu, the hover "..." menu and the page's More menu all call
   it, so they never disagree. `page_deeds` becomes a call into these.
3. **Actions name their target.** A menu opened on a row acts on that row,
   not on the open page. `Menu` gets a case such as `Row(Node)` that carries
   it.
4. **Hover buttons take no room.** They appear at the right end of a row, in
   the space the name already fills (`.Fill`), and only on hover, on the
   selected row and on the focused row. The indent, the fold arrow, the icon
   and the method tag don't move. At most two buttons a row, 12 to 14 point
   icons from `icons.blood`, drawn with `bare_sized`.
5. **Where a menu opens.** A right-click opens it under the row, lined up
   with the pointer if the overlay allows it, otherwise with the row's right
   edge as the More menu is. The "..." button opens it under the button.
6. **Shortcuts show in the menu,** right-aligned in `QUIET`, as the Find box
   shows its keys. They live in `DEEDS` (`keys.blood`), so the Shortcuts page
   can change them.
7. **Before and after pictures.** Each phase compares the pictures from
   `tests/drive-linux.sh` before and after. Apart from the new menu or
   button, nothing may move by a pixel.

## Surfaces

"Hover" lists what shows on hover. "Menu" lists what the right-click and the
"..." menus hold, in order. Delete is always last.

| Surface | Code today | Hover | Menu | Why |
|---|---|---|---|---|
| Collections header | `side` in `view.blood` | Fold all / Unfold all | (the + menu as now) | A large import opens fully unfolded, and folding 50 folders one by one is slow |
| Collection row | `node_cells` | + (new request), ... | New request, New folder, Run, Rename, Duplicate, Move to..., Fold everything inside, Export (Postman, OpenAPI, HAR, curl), Make a mock server, Delete | Everything done to a collection today needs it opened first. Move to... is the only way into another workspace |
| Folder row | `node_cells` | + (new request), ... | New request, New folder, Run, Rename, Duplicate, Move to..., Fold everything inside, Export, Delete | Same as a collection. Running one folder of a big collection is common |
| Request row | `node_cells` | ... | Open in a new tab, Send, Rename, Duplicate, Move to..., Copy as cURL, Copy address, Delete | Copying and tidying requests without opening each one. |
| Search result row | `node_cells` (flat) | ... | Show in folder, then the request menu | Results don't show where a request lives (A11) |
| Workspace menu | `drop_menu` in `bar` | | Rename, Duplicate, Delete (added to `workspace_deeds`) | Today a workspace is renamed and deleted only from its settings page |
| Environments header | `side` | | + New environment, Import | Environment files can only be imported through Collections (A7) |
| Environment row | `environment_row` | Use / Stop using | Use, Rename, Duplicate, Copy to workspace, Add variables from..., Export, Delete | Switching and copying environments without opening them |
| Globals, Workspace variables rows | `page_row` | | Export, Add variables from... | These can't be deleted, but can be filled from elsewhere |
| Variable row (environments, folders, globals, workspace) | `one_row` in `view_request.blood` | Drag grip in the left padding | Move up, Move down, Move to top, Move to bottom, Move to..., Copy to..., Duplicate, Make secret / Make plain, Turn on / Turn off, Delete | Long lists need order and a way to move a value between environments (A10) |
| Query, header and form rows | `one_row` | Drag grip | Move up, Move down, Duplicate, Turn on / Turn off, Delete | The same rows, so they get the same actions for free |
| Variable list | `rows` | | Filter field above the rows: by name or value, and on or off | Finding one of 80 variables (A10) |
| Tab | the tab strip in `view_request.blood` | Close (as now) | Close, Close others, Close to the right, Close all, Duplicate, Show in collections, Copy address | Many open tabs after a run or an import |
| Reply pane | `pane` with `.Reply` | | Copy, Copy all, Save to a file, Find, Save value as a variable, Open in Preview | The reply already has these as buttons. A menu puts them where the eye is |
| Code panes (body, scripts) | `pane` | | Cut, Copy, Paste, Select all | What every text field offers on a right-click |
| History row | `visit_row` | Diff (as now) | Open, Save to a collection, Copy as cURL, Diff, Delete this one | Saving a sent request without retyping it |
| Mock server row | `mock_row` | Start / Stop | Start, Stop, Rename, Duplicate, Delete | Starting a mock without opening it |
| Plugin row | `tool_row` | | Turn on / Turn off, Rename, Delete | Same reason |

## Shortcuts

They act on the focused row of the side list, or on the open page when no
row has focus.

| Keys | Does |
|---|---|
| Shift+F10, or the Menu key | Opens the menu of the focused row |
| F2 | Rename |
| cmd+D | Duplicate (the `Duplicate` deed, which has no keys today) |
| Delete, or cmd+Backspace on macOS | Delete, with the same confirm |
| cmd+C on a request row | Copy as cURL |
| Alt+click on a fold arrow, or Alt+Left and Alt+Right | Fold or unfold everything below |
| cmd+shift+F | Filter the variables of the open list |
| Middle click on a tab | Close it |

## Deleting

- **Confirm** stays as it is in menus: the Delete line turns into "Click
  again to delete". For a folder or collection the line says what goes with
  it, for example "Delete Billing and 12 requests".
- **Undo** comes in the note line, "Deleted Billing. Undo", for 10 seconds.
  It reuses what Duplicate already uses: `db.gather` keeps a copy before the
  delete, and `db.import_under` puts it back in its place. Tabs that were on
  it open it again.
- Deleting a variable row needs no confirm, as now, but gets the same Undo.

## Phases

Each phase is small enough to ship alone, and keeps the rules above.

1. **Right-click menus on side rows.** Collections, folders and requests,
   with the actions that exist today (New request, New folder, Run,
   Duplicate, Export, Make a mock server, Delete), acting on the row. Split
   `page_deeds` into one list per kind. Rename with F2.
2. **Hover buttons and folding.** "+" and "..." on folder rows, "..." on
   request rows, Fold all and Unfold all in the header, Alt+click on an
   arrow.
3. **Tabs, reply and code panes.** The tab menu, middle click, and the pane
   menus, which only call what the buttons already do.
4. **Moving.** Move to... within a workspace, then to another workspace with
   the collection's own environments. Copy as cURL from a row (the code
   writer already makes it).
5. **Environments and variables.** Row menus, Import in the header, Copy to
   workspace, Add variables from..., the drag grip, Move and Copy to, and
   the filter.
6. **Undo.** The note line with Undo for rows, folders, collections,
   environments and variables.
7. **Search shows where.** The folder path in results, and Show in folder.

Every phase adds tests to `app_tests.blood` and `layout_tests.blood` for the
new messages, and pictures to `tests/drive-linux.sh` for one open menu.
