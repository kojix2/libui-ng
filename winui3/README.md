# WinUI 3 backend

This optional Windows backend supports windows, buttons, boxes, tabs, labels,
entries, checkboxes, groups, forms, grids, separators, multiline entries, numeric
controls, combo boxes, radio buttons, date and time pickers, font and color
buttons, image views, read-only tables, drawing areas, toolbars, menus and
standard dialogs through the C API. Menus use WinUI 3. The synchronous file
and message dialogs reuse the Win32 implementations.

Meson selects the backend at build time. The `windows_backend=win32`
configuration is the default.

## Build and run

Use MSVC x64, a Windows SDK with union metadata, Meson and Ninja. Restore the
NuGet packages `Microsoft.WindowsAppSDK` 2.3.1 and `Microsoft.Windows.CppWinRT`
3.0.260715.1, including transitive dependencies. Install a compatible Windows
App Runtime. Pass the NuGet packages directory to Meson. For example, in PowerShell:

```powershell
meson setup build-winui3 --vsenv -Dlayout=mirror -Dwindows_backend=winui3 "-Dwinui3_nuget_packages=$env:USERPROFILE/.nuget/packages"
meson compile -C build-winui3
.\build-winui3\winui3\winui3-controlgallery.exe
.\build-winui3\winui3\winui3-stepping.exe
```

The mini gallery follows the three-column layout of the
[UIng Control Gallery](https://github.com/kojix2/uing/blob/main/examples/crimage/control_gallery.cr).
The File, Edit and Help menus provide file pickers, checkable and disabled
items, a Preferences window centered over the gallery and a Quit confirmation
check. The WinUI toolbar sits below the menu bar. The gallery places basic
controls on the left, the Area, ImageView and Table in the center, and the
Numbers, Lists and Tabs on the right. The preview and status appear below
the columns.
The Area uses the shared Direct2D and DirectWrite drawing APIs. Its WinUI 3
host renders into a bitmap for display and redraws on resizing and DPI changes.
The ImageView embeds the [same Crys PNG as UIng](https://github.com/kojix2/uing/blob/main/examples/gallery/crys.png)
and preserves its aspect ratio when the window is resized. Crys is the mascot
of the [Crystal programming language](https://crystal-lang.org/media/).
The sample uses the public ImageView API. It supports Center and Fit and
retains the pixel representations after the source image is freed.
The table binds to a C model for its text, progress bars and row colors.
Selecting a row displays the item and progress in the preview.
The implementation uses a WinUI `ListView` with aligned column headers and
row layouts. Its supported cell types are read-only text and progress bars.
Groups place their headings above the content and use WinUI theme resources
for the panel fill and border.
The date, time and combined pickers report their selected local date and time.
The time picker edits hours and minutes and preserves seconds supplied by the C API.
The font button opens the Windows font dialog and returns the selected
family, point size and DirectWrite style to the C caller.
The color button opens a picker for red, green, blue and alpha with OK and Cancel.
The toolbar uses UIng's New, Open, Pinned and Help icons at 16 and 32 pixels
with their original tool tips. See [the UIng license](toolbar-icons.LICENSE)
for the toolbar artwork. Pinned holds the preview, New clears the basic fields,
Open displays the file picker, and Help opens the Help dialog and Page 3.
The sample uses the public Toolbar API. A toolbar detaches when its window
is destroyed, and its owner then frees it with `uiFreeToolbar()`.
The spinbox and slider both update the progress bar.

Run `meson test -C build-winui3 --suite winui3` to check the C API contracts
for the controls, including detaching and reattaching children and suppressing
callbacks on programmatic changes. A destroy requested from a control callback
is completed after returning to the UI loop. The destroyed callback runs
after the native resources are released.

Before displaying its window, the stepping sample runs `uiMainStep(0)`. It then calls
`uiMainStep(1)` in a loop. Clicking the button prints a message from the C
callback and calls `uiQuit()`. Closing the window also exits the loop. In both
cases the sample prints a message after `uiMainStep()` returns zero.

The backend uses `WindowsXamlManager` to initialize XAML on the caller's
STA thread and creates a `Microsoft.UI.Xaml.Window` on that thread. Child
controls have no dedicated HWND. The legacy `controlgallery` target, Win32
custom controls and the general libui test suite require the Win32 configuration.
The unmodified [UIng Crystal gallery](https://github.com/kojix2/uing/blob/519a2be7fd59da988e0d26a3ab8c09e6481007b0/examples/crimage/control_gallery.cr)
can also link and run with this backend's `libui.lib` and `libui.dll`.

## Verification

Both the WinUI 3 and Win32 configurations were built with MSVC x64. The WinUI 3
Meson suite passed, including toolbar attachment and deferred destruction.
Windows UI Automation exercised the C and Crystal galleries, including
window resizing, tabs, table selection, menus, dialogs and clean shutdown.
The stepping example was checked through its click and window-close paths.
