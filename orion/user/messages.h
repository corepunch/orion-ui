#ifndef __UI_MESSAGES_H__
#define __UI_MESSAGES_H__

#include "config.h"  // Tunable framework parameters

#include <platform/platform.h>  // AX_PLATFORM_TOUCH

typedef enum {
  TOOLTIP_PLACE_ABOVE, TOOLTIP_PLACE_BELOW, TOOLTIP_PLACE_LEFT, TOOLTIP_PLACE_RIGHT
} tooltip_placement_t;

// Window messages
enum {
  evCreate,
  evDestroy,
  evShowWindow,
  evNCPaint,          // wparam=0 fill panel; wparam=1 chrome only (keep baked client)
  evNCLeftButtonDown,
  evNCLeftButtonUp,
  evPaint,
  evRefreshStencil,
  evPaintStencil,
  evThemeChanged,   // wparam = theme_style_t; broadcast by set_theme() before invalidate
  evMouseActivate,
  evActivate,
  evDeactivate,
  evSetFocus,
  evKillFocus,
  evHitTest,
  evNcHitTest,        // wparam = MAKEDWORD(screen_x, screen_y); return an HT_* code, or 0 for the default (≈ WM_NCHITTEST)
  evChildHitTest,     // parent viewport point in wparam; return a direct child to override default child hit-testing, or 0
  // Sent to a parent before selected mouse/key events are delivered to a
  // child window, analogous to WinAPI WM_PARENTNOTIFY but consumable.
  // wparam = 0; lparam = parent_notify_t*. Return true to consume the event.
  evParentNotify,
  evCommand,
  evTextInput,
  evWheel,
  evGesture, // wparam: local centroid; lparam: ax_gesture_t*, local content coordinates.
  evPointerCancel, // Abort the current pointer interaction without committing it.
  evMouseMove,
  evMouseLeave,
  evLeftButtonDown,
  evLeftButtonUp,
  evLeftButtonDoubleClick,
  evRightButtonDown,
  evRightButtonUp,
  evResize,
  evDisplayChange,
  evGetWorkspaceRect, // lparam: irect16_t*, initialized to available screen bounds
  evKeyDown,
  evKeyUp,
  evJoyButtonDown,
  evJoyButtonUp,
  evJoyAxisMotion,
  evStatusBar,
  // Sent to a window when its built-in horizontal/vertical scrollbar position
  // changes (analogous to WinAPI WM_HSCROLL / WM_VSCROLL).
  // wparam = new scroll position; lparam = NULL.
  evHScroll,
  evVScroll,
  // Sent when the user clicks the close (X) button on a non-dialog window.
  // Analogous to WM_CLOSE in WinAPI.
  // Return true  to cancel the close (e.g. show "unsaved changes?" dialog).
  // Return false to allow the default action (hide the window).
  evClose,
  // Delivered to a window when a timer registered with axSetTimer fires.
  // wparam = timer ID returned by axSetTimer.  lparam = userdata.
  // Analogous to WM_TIMER in WinAPI.
  evTimer,
  // Query a window for tooltip text at a given client position.
  // wparam = MAKEDWORD(client_x, client_y) — position inside the window's
  //          client area (same coordinate system as evMouseMove).
  // lparam = char[256] output buffer — write the NUL-terminated tooltip text
  //          here and return true; return false if no tooltip at that position.
  // Hover lookup continues through ancestors until one supplies nonempty text;
  // that ancestor also owns the tooltip anchor.
  evGetTooltipText,
  // Optional preferred side for this tooltip and its descendants. wparam is
  // the pointer in content coordinates; lparam is tooltip_placement_t*.
  evGetTooltipPlacement,
  // Query a window for the desired cursor shape at a given client position.
  // wparam = MAKEDWORD(client_x, client_y) — position inside the window's
  //          client area (same coordinate system as evMouseMove).
  // Return a curArrow .. curNotAllowed value; return curArrow for default.
  evGetCursor,
  // Measure / arrange messages for auto-layout containers.
  // evMeasure: lparam = layout_measure_t*; handler writes desired_w/desired_h
  //            into the struct and returns true. Return value is ignored.
  // evArrange: lparam = layout_arrange_t*; handler positions itself according
  //            to the provided rect.
  evMeasure,
  evArrange,
  // Query whether a component can be parented to a target window.
  // wparam = 0; lparam = window_t *target_parent.
  // Return true to reject the target parent; false to allow it.
  evCanParent,
  // Ask a container to create its default child structure.
  // wparam = 0; lparam = NULL.
  evInitChildren,
  // Set a database context on a window. Database-aware controls may consume
  // this to populate themselves; other recipients ignore it.
  // wparam = 0; lparam = database_t *.
  evSetDatabase,
  // Sent before a finger press over scrollable content is delivered, to the
  // window under the finger and then each ancestor up to the scrollable one.
  // wparam = MAKEDWORD(x, y) in content space (as evLeftButtonDown).
  // Return DRAG_NOW when a drag starting there belongs to the window (drawing,
  // sliders): it gets the press at once and the content does not scroll.
  // Return DRAG_AFTER_HOLD for items that are picked up by touch-and-hold
  // (drag-and-drop out of a list): a swipe scrolls, a tap clicks, and holding
  // for TOUCH_LONG_PRESS_MS delivers the press and hands the drag over.
  // Return DRAG_NONE (false) to let a swipe scroll and a tap click.
  evQueryDrag,
  // Opt in to a stationary press-and-hold at the content point; evLongPress
  // is delivered at that same point after the delay unless the pointer moves.
  evQueryLongPress,
  evLongPress,
  // Optional tooltip anchor: wparam is the queried content point; lparam is
  // irect16_t* in this window's content space. Default is the whole control.
  evGetTooltipRect,
  // A file was dropped on the window (≈ WM_DROPFILES), one message per file.
  // wparam = MAKEDWORD(x, y) in content space; lparam = const char* path, valid
  // only during the call. Delivered to the deepest window under the drop point
  // and bubbled to its parents; return true to consume it. Unconsumed drops go
  // to ui_open_file().
  evDropFile,
  // Optional intrinsic scroll measurement: layout_measure_t*, unpadded available
  // viewport in, unpadded content dimensions out. Must not change layout or scroll state.
  evMeasureScrollContent,
  evMiddleButtonDown, // wparam = MAKEDWORD(x, y) in content space.
  evMiddleButtonUp,
  // Ctrl+wheel: wparam is the local point before the content-view transform,
  // including built-in scroll offsets; lparam is const float* incremental scale.
  // One-shot request, independent of evGesture's begin/update/end lifetime.
  evMouseZoom,
  evMove,             // frame origin changed by move_window(); dimensions are unchanged
  evMDIActivate,      // wparam=bool active; lparam=the other document
  // Posted by request_animate(): advance animations to ui_animation_time(), then request another
  // while still moving (≈ ORCA Object.Animate). Coalesced, so at most one per window per frame.
  evAnimate,
  // Sent by a running tutorial to the window a step points at (tutorial_anchor_t *lparam, wparam = step
  // index). Return true after narrowing anchor->rect (client coordinates) or setting anchor->window
  // to the descendant that is the step's anchor->part, e.g. the selected item.
  evGetTutorialAnchor,
  evModifiersChanged, // Focused control receives the current AX_MOD_* mask in wparam.
  evUser = 1000
};

enum { DRAG_NONE, DRAG_NOW, DRAG_AFTER_HOLD };

// Non-client hit-test codes (≈ HT*) returned by window_nc_hit_test() and evNcHitTest handlers.
enum {
  HT_NOWHERE   = 0,
  HT_CLIENT    = 1,   // client area, or a toolbar item: the pointer goes to the client or the toolbar
  HT_CAPTION   = 2,   // draggable caption, toolbar grip, or empty caption-toolbar space
  HT_GROWBOX   = 4,   // bottom-right resize corner
  HT_MAXBUTTON = 9,
  HT_CLOSE     = 20,
};

// Compatibility alias: callers that use evLayout map to evArrange.
#define evLayout evArrange

// Control messages
enum {
  btnSetCheck = evUser,
  btnGetCheck,
  btnSetImage,       // wparam = icon index (iBitmap); lparam = bitmap_strip_t*
  btnSetIconName,    // wparam = 0; lparam = const char* SVG base name (NULL to clear)
  btnSetTooltip,     // wparam = 0; lparam = const char* hover text (copied; NULL clears)
  cbAddString = evUser + 6,  // preserve the message IDs after the retired button face colour slot
  cbGetCurrentSelection, // returns index; if lparam=int* also writes index (or kComboBoxError)
  cbGetCurrentValue,     // returns value_field data (e.g., ID) for foreign key binding
  cbSetCurrentSelection,
  cbGetListBoxText,
  cbClear,            // clear all items and reset title
  cbSetCurrentValue,  // wparam = value_field data (e.g. ID); unknown value clears the selection
  cbSetSource,        // wparam = table id, lparam = database_t* (NULL keeps it); repopulates, drops the filter
  sbAddWindow,
  tbSetStrip,         // wparam=0, lparam=bitmap_strip_t* (or NULL to clear)
  sbSetInfo,        // lparam = scrollbar_info_t*
  sbGetPos,         // returns current scroll position
  slSetRange,       // lparam = slider_range_t* (min/max)
  slGetRange,       // lparam = slider_range_t* out (optional)
  slSetCount,       // wparam = handle count (1..4)
  slSetPos,         // wparam = handle index (0..3), lparam=(void*)(intptr_t)pos
  slGetPos,         // wparam = handle index (0..3), lparam=int* out(optional)
  tbSetButtonSize,    // wparam=square button size in pixels (0 resets to TB_SPACING)
  tbSetOrientation,   // wparam=toolbar_orientation_t
  tbDrawItem,         // paint-only callback: wparam=ident, lparam=toolbar_draw_item_t*
  tbSetStyle,         // wparam=TOOLBAR_STYLE_* flags
  tbSetItems,         // wparam=count; lparam=toolbar_item_t* — set toolbar item list (owner-drawn)
  // Fired via evCommand when the user clicks the dropdown arrow of a TOOLBAR_ITEM_DROPDOWN button.
  // LOWORD(wparam) = button ident; HIWORD(wparam) = tbDropdown; lparam = toolbar window.
  // A plain click is evCommand with HIWORD(wparam) = btnClicked, LOWORD = button ident, lparam = toolbar window.
  tbDropdown,
  // Text edit getter/setter messages (single-line and multiline controls).
  // Getter pattern is WinAPI-like: return value in result_t and optionally
  // mirror it to lparam when non-NULL.
  edGetText,        // wparam=buf_size; lparam=char* dst → copies text, returns length
  edSetText,        // wparam=0; lparam=const char* src → replaces text
  edSetPlaceholder, // lparam=const char* cue text shown while the field is empty (EM_SETCUEBANNER)
  edGetPlaceholder, // returns const char* cue text, "" when none (EM_GETCUEBANNER)
  // List (popup) messages
  lstSetItem,             // wparam=item index to pre-select in the dropdown list
  // Individual desktop-style icon control (commctl/icon.c).
  icSetImage,         // wparam=0; lparam=icon_image_t* (copied, texture not owned)
  icSetStatusImage,   // wparam=0; lparam=icon_image_t* (copied, NULL clears; drawn beside label)
  icSetBadge,         // wparam=slot; lparam=icon_badge_t* (copied, NULL clears)
  icClearBadges,      // clear every badge slot
  icSetSelected,      // wparam=0/1
  icGetSelected,      // returns 0/1
  icSetItemData,      // lparam=opaque application-owned pointer
  icGetItemData,      // returns opaque application-owned pointer
  // Gradient bar control (commctl/gradient.c)
  grSetColors,        // wparam=left_rgba; lparam=(void*)(uintptr_t)right_rgba
  // Async HTTP messages (analogous to WinInet/WinHTTP notifications).
  // Delivered to the window_t* registered with http_request_async() when the
  // request transitions through the following states:
  //
  //   evHttpDone     — request completed (success or failure).
  //     wparam = http_request_id_t (request handle).
  //     lparam = http_response_t*  (caller owns; free with http_response_free).
  //
  //   evHttpProgress — download progress update (optional, posted
  //     only when Content-Length is known).
  //     wparam = http_request_id_t.
  //     lparam = http_progress_t*  (framework-owned; valid only during
  //              message processing; do NOT retain or free).
  //
  // The request handle is returned by http_request_async().  A return value of
  // HTTP_INVALID_REQUEST indicates an immediate error (bad URL, OOM, etc.).
  evHttpDone,
  evHttpProgress,
  cbSyncMaster,       // wparam=changed control id (0 on load), lparam=form root; apply the master filter
};

// Control notification messages
enum {
  edUpdate = 100,
  btnClicked,
  cbSelectionChange,
  // Dialog Data Exchange normalized data-change notification.
  // Sent via evCommand when dialog state was updated regardless of the
  // originating control type. LOWORD(wparam)=source control id (if known),
  // HIWORD(wparam)=ddxDataChanged, lparam=pointer to dialog state/model.
  ddxDataChanged,
  sbChanged,  // wparam: MAKEDWORD(scrollbar_id, sbChanged); lparam: (void*)(intptr_t)new_pos
  // Icon notifications. lparam is the source icon window.
  icnClicked,
  icnSelectionChange,
  icnOpen,
  // Slider notifications sent via evCommand from win_slider.
  // LOWORD(wparam)=control id, HIWORD(wparam)=sliderValueChanged + handle_index.
  // handle 0 => sliderValueChanged, handle 1 => sliderValueChanged1, etc.
  // lparam = (void *)(intptr_t)new_value for the changed handle.
  sliderValueChanged,
  sliderValueChanged1,
  sliderValueChanged2,
  sliderValueChanged3,
  sliderValueChanged4,

  // Splitter notifications (win_splitter → parent via evCommand).
  //
  // spnDragStart — user pressed the mouse button on a splitter bar.
  //   wparam = MAKEDWORD(win->id, spnDragStart)
  //   lparam = MAKEDWORD(parent_local_x, parent_local_y)  (packed uint16_t coords)
  //
  // spnMoved — splitter position changed (sent on every mouse-move while dragging).
  //   Not sent by win_splitter itself; parent may use it to notify grandparents.
  spnDragStart,
  spnMoved,
  tbItemDrop,         // evCommand notification: MAKEDWORD(target ident, tbItemDrop), lparam=toolbar_drop_item_t*
  // Text edit → parent (evCommand) after every user edit of the text (EN_CHANGE).
  // edUpdate still goes to the root on commit (Enter / Tab). lparam = edit window.
  ednChange,
  btnDoubleClicked, // SpriteButton with SPRITE_BUTTON_DOUBLECLICK: lparam = source control
  awnFinished,      // animate_window() ended: LOWORD = window id, lparam = the window
};

// Button state
enum {
  btnStateUnchecked,
  btnStateChecked
};

// WM_ACTIVATE state codes (wparam for evActivate)
#define WA_INACTIVE    0
#define WA_ACTIVE      1
#define WA_CLICKACTIVE 2

// Error codes
#define kComboBoxError -1

// Window flags
#define WINDOW_NOTITLE      (1 << 0)
#define WINDOW_TRANSPARENT  (1 << 1)
#define WINDOW_VSCROLL      (1 << 2)
#define WINDOW_HSCROLL      (1 << 3)
#define WINDOW_NORESIZE     (1 << 4)
#define WINDOW_NOFILL       (1 << 5)
#define WINDOW_ALWAYSONTOP  (1 << 6)
#define WINDOW_ALWAYSINBACK (1 << 7)
#define WINDOW_HIDDEN       (1 << 8)
#define WINDOW_NOTRAYBUTTON (1 << 9)
#define WINDOW_DIALOG       (1 << 10)
#define WINDOW_TOOLBAR      (1 << 11)
#define WINDOW_TITLETOOLBAR (1ull << 32) // with WINDOW_TOOLBAR: caption and actions share one band
#define WINDOW_NOCOLLAPSE   (1ull << 33) // with WINDOW_TITLETOOLBAR: no collapse/restore button; dock_collapse refuses
#define WINDOW_STATUSBAR    (1 << 12)
// Button style flags (analogous to WinAPI BS_* styles)
// BUTTON_PUSHLIKE: button stays visually pressed while win->value == true (like a toggle/check button)
// BUTTON_AUTORADIO: clicking auto-clears all sibling AUTORADIO buttons and sets this one checked
// BUTTON_DEFAULT: analogous to BS_DEFPUSHBUTTON — drawn with a black outline; triggered by Enter
// Bitmap/image buttons are a separate window class (win_toolbar_button), not a flag on win_button.
// Use btnSetImage on a win_toolbar_button window to assign an icon from a bitmap_strip_t.
#define BUTTON_PUSHLIKE     (1 << 13)
#define BUTTON_AUTORADIO    (1 << 14)
#define BUTTON_DEFAULT      (1 << 15)
// Bit 16 controls close-button visibility.
#define WINDOW_NOACTIVATE   (1 << 17)  // do not steal keyboard focus when shown
#define WINDOW_NOTABSTOP    (1 << 18)  // exclude from Tab-key focus cycle (WS_TABSTOP equivalent)
#define WINDOW_STACK_HORIZONTAL (1 << 19)  // auto-layout stack flows left-to-right
#define WINDOW_FLEXSPACE    (1 << 20)  // space/spring child that absorbs leftover horizontal room
#define WINDOW_AUTO_LAYOUT  (1 << 21)  // enable automatic measure/arrange for children
#define WINDOW_LAYOUT_CONTAINER (1 << 22)  // window arranges children (stack/grid/flow/column)
#define WINDOW_NOCLOSE      (1 << 16)  // movable palette without a close button
#define SLIDER_VERTICAL     (1 << 13)  // slider values increase upward
#define SLIDER_TROUGH       (1 << 14)  // theme-shaped trough filling the control; slider.* metrics in theme_t
#define SLIDER_JOG          (1 << 15)  // relative notched jog: drag left to increase one value per notch
#define WINDOW_NODRAG       (1 << 23)  // fixed chrome/panel: never initiate a window drag
#define WINDOW_TOOLWINDOW   (1u << 31) // WinAPI WS_EX_TOOLWINDOW: compact palette/tool window
#define WINDOW_STACK_VERTICAL   0

// Runtime window state bits stored in window_t.flags. Bits 29-30 hold the
// CONTROL_SIZE_* style; the remaining upper bits are transient state.
#define WINDOW_STATE_HOVERED   (1u << 24)
#define WINDOW_STATE_EDITING   (1u << 25)
#define WINDOW_STATE_PRESSED   (1u << 26)
#define WINDOW_STATE_VISIBLE   (1u << 27)
#define WINDOW_STATE_DISABLED  (1u << 28)
// Extended window bits (32+): states and styles that do not fit the low word.
#define WINDOW_STATE_MAXIMIZED (1ull << 34)  // ≈ WS_MAXIMIZE
#define LABEL_COLLAPSE_EMPTY    (1ull << 38)  // omit an empty Label or BUTTON_COMMANDLINK and its spacing from auto-layout
#define SPRITE_BUTTON_DOUBLECLICK (1ull << 39) // send btnDoubleClicked instead of a second btnClicked
#define BUTTON_COMMANDLINK     (1ull << 40)  // ≈ BS_COMMANDLINK: flat, bulleted, left-aligned choice (balloon label)
#define TEXTEDIT_PASSWORD     (1ull << 42)  // TextBox only: display a mask; expose no generic text
#define WINDOW_DRAWS_DISABLED  (1ull << 41)  // window procedure paints its own disabled state
#define WINDOW_MAXIMIZEBOX     (1ull << 35)  // ≈ WS_MAXIMIZEBOX: caption exposes a restore/maximize command
#define WINDOW_NOFOCUS         (1ull << 36)  // ≈ WS_EX_NOACTIVATE: a click never moves keyboard focus here; skipped by Tab
#define WINDOW_EXTEND_SAFE_AREA (1ull << 43) // maximized toolbar window: extend top chrome and bottom client through the vertical safe area

// Auto-layout alignment values used by layout_measure_t / layout_arrange_t.
// Zero delegates to the container. Explicit stretch always fills the available space.
enum {
  LAYOUT_ALIGN_DEFAULT = 0,
  LAYOUT_ALIGN_START   = 1,
  LAYOUT_ALIGN_CENTER  = 2,
  LAYOUT_ALIGN_END     = 3,
  LAYOUT_ALIGN_STRETCH = 4,
};

// Scroll bar constants (WinAPI-style, used with set_scroll_info / get_scroll_info)
#define SB_HORZ  0   // horizontal scroll bar
#define SB_VERT  1   // vertical scroll bar
#define SB_BOTH  3   // both scroll bars

#define SIF_RANGE  0x0001   // nMin and nMax are valid
#define SIF_PAGE   0x0002   // nPage is valid
#define SIF_POS    0x0004   // nPos is valid
#define SIF_ALL    (SIF_RANGE | SIF_PAGE | SIF_POS)

// Visibility mode constants for win_sb_t::visible_mode
// SB_VIS_AUTO: visibility is managed by set_scroll_info() auto show/hide heuristic
// SB_VIS_HIDE: bar is explicitly hidden (show_scroll_bar(false))
// SB_VIS_SHOW: bar is explicitly shown  (show_scroll_bar(true))
#define SB_VIS_AUTO  ((int8_t)-1)
#define SB_VIS_HIDE  ((int8_t) 0)
#define SB_VIS_SHOW  ((int8_t) 1)

// Width of a built-in scrollbar strip in logical pixels (also height of arrow buttons)
#define SCROLLBAR_WIDTH  17
#define SCROLLBAR_THUMB_WIDTH 11
// Scroll distance applied per arrow-button click (one logical unit).
#define SB_ARROW_STEP    1
// Pixel size (width and height) of an icon8 glyph
#define ICON8_SIZE       8

// When a window has both WINDOW_HSCROLL and WINDOW_STATUSBAR, the horizontal
// scrollbar is merged into the status-bar row.  The left fraction (%) is
// reserved for status text; the right fraction hosts the scrollbar thumb.
// This macro must be used by both the drawing code (draw_impl.c) and the
// hit-testing code (message.c) to guarantee they agree on the split point.
#define SB_STATUS_SPLIT_X(win_w)  ((win_w) * 20 / 100)

// Scroll info struct (analogous to WinAPI SCROLLINFO).
// Passed to set_scroll_info() / get_scroll_info().
typedef struct {
  uint32_t fMask;  // SIF_* flags indicating which fields are valid
  int      nMin;   // minimum scroll position
  int      nMax;   // maximum scroll position
  int      nPage;  // page size (viewport dimension along the scroll axis)
  int      nPos;   // current scroll position
} scroll_info_t;

// Chrome height constants — derived from FONT_SIZE (defined in kernel/kernel.h).
// FONT_SIZE: 12 at UI_WINDOW_SCALE==1, 8 at scale>=2 (the chrome's text height).
// FONT_SIZE_SMALL: 12 at UI_WINDOW_SCALE==1, 8 at scale>=2 (rows).
// Content heights (list rows, column-view entries) use FONT_SIZE_SMALL;
// see commctl/columnview.h.  All values are usable in static initializers.
// +5 instead of +4 keeps the height odd at both scales so that 9x9 theme
// icons centre with equal integer padding on every side.
#define SYSICON_SIZE      24              // canonical size of sysicon/toolbar SVG tiles
#define TITLEBAR_HEIGHT   (FONT_SIZE + 15)
#ifdef AX_PLATFORM_TOUCH
#define TOOLBAR_HEIGHT    42
#define BUTTON_HEIGHT     40
#define TOOLBAR_ACTION_ICON_SIZE  28
#define SEGMENTED_ICON_SIZE       22
#else
#define TOOLBAR_HEIGHT    38
#define BUTTON_HEIGHT     25
#define TOOLBAR_ACTION_ICON_SIZE  0  // use the ordinary sysicon size
#define SEGMENTED_ICON_SIZE       16
#endif
#define STATUSBAR_HEIGHT  SCROLLBAR_WIDTH
#define CONTROL_HEIGHT_MINI     13
#define CONTROL_HEIGHT_SMALL    16
#define CONTROL_HEIGHT_REGULAR  BUTTON_HEIGHT
#define CONTROL_HEIGHT_LARGE    24
#define WINDOW_PADDING 4
#define LINE_PADDING 5
#define CONTROL_HEIGHT 14

// macOS-style intrinsic sizes for button-like controls.  These are styles,
// not dimensions: Button, TextEdit, and ComboBox own their height.
// Regular is zero so existing callers receive the platform default.
#define CONTROL_SIZE_REGULAR  (0u << 29)
#define CONTROL_SIZE_SMALL    (1u << 29)
#define CONTROL_SIZE_MINI     (2u << 29)
#define CONTROL_SIZE_LARGE    (3u << 29)
#define CONTROL_SIZE_MASK     (3u << 29)

#define TB_SPACING              TOOLBAR_HEIGHT  // equals TOOLBAR_HEIGHT so toolbar buttons are square
#define TOOLBAR_PADDING         2               // pixels of margin between toolbar border and button area (all sides)
#define TOOLBAR_SPACING         1               // minimal pixel gap between consecutive toolbar elements
#define TOOLBAR_SPACING_GAP_WIDTH  4            // pixels of gap inserted by a TOOLBAR_ITEM_SPACER entry
#define TOOLBAR_BEVEL_WIDTH     1               // width of the bevel border drawn around the toolbar button area (each side)
#define TOOLBAR_BAND_HEIGHT     (TB_SPACING + 2 * (TOOLBAR_PADDING + TOOLBAR_BEVEL_WIDTH))
#define TOOLBAR_LABEL_PADDING           8       // horizontal padding added to auto-computed label width (left+right)
#define TOOLBAR_COMBOBOX_DEFAULT_WIDTH_MULT  3  // default combobox width = button_size * this multiplier
// Toolbar item state (≈ TBSTATE_*): changes at runtime through tbSetState / tbCheckButton / tbEnableItem.
#define TBSTATE_CHECKED  (1u << 0)
#define TBSTATE_DISABLED (1u << 1)
// Toolbar item style (≈ TBSTYLE_*): fixed by the descriptor.
#define TBSTYLE_CHECK      BUTTON_PUSHLIKE  // the toolbar toggles TBSTATE_CHECKED on each click
#define TBSTYLE_CHECKGROUP BUTTON_AUTORADIO // clicking checks this button and clears its group (consecutive CHECKGROUP buttons)
// Toolbar messages.  Notifications travel as evCommand(MAKEDWORD(ident, code), toolbar) to the owner.
enum {
  tbEnableItem = evUser + 950, // wparam=item ident, lparam=(void *)(intptr_t)enabled
  tbSetColumns,                // vertical toolbar grid (1..4 columns); non-button items occupy a full row
  tbSetItemIcon,               // wparam=item ident, lparam=icon name (NULL clears); preserves embedded controls
  edSetLeadingIcon,            // lparam=SVG icon name (copied, NULL clears); inside the text field before its text
  tbSetItemColor,              // wparam=item ident, lparam=uint32_t* SVG tint (NULL restores theme foreground)
  tbFitItem,                   // wparam=ident of an embedded control; re-measures it and lays the toolbar out again (TB_AUTOSIZE)
  tbCheckButton,               // wparam=button ident, lparam=(void *)(intptr_t)checked (TB_CHECKBUTTON); checking a CHECKGROUP button clears its group
  tbGetState,                  // wparam=item ident; returns TBSTATE_* bits, or -1 when absent (TB_GETSTATE)
  tbSetState,                  // wparam=item ident, lparam=(void *)(uintptr_t)TBSTATE_* bits (TB_SETSTATE)
  tbSetButtonInfo,             // lparam=toolbar_button_info_t* (TB_SETBUTTONINFO): applies the fields named by mask
  tbGetButtonInfo,             // lparam=toolbar_button_info_t* (TB_GETBUTTONINFO): fills the fields named by mask
  tbModifyStyle,               // wparam=TOOLBAR_STYLE_* mask, lparam=(void *)(uintptr_t)new bit values; other bits keep (TB_SETEXTENDEDSTYLE)
  tbGetIdealSize,              // lparam=isize16_t* receives the unwrapped band size that fits every item (TB_GETMAXSIZE)
  tbGetItemRect,               // wparam=item ident, lparam=irect16_t* in toolbar-band coordinates (TB_GETITEMRECT)
  edSetList,                   // wparam=control id of a list in the same window (0 unlinks): the field drives it, as a
                               // command palette's does: up/down move its selection, Enter opens the selected row
                               // while the text is unchanged since it was submitted
  edGetList,                   // returns the id of the list the field drives, 0 for none (and from other controls)
};
// PageHost selection: wparam = command ID, lparam = selected page.
enum { evPageChanged = evUser + 920 };
// Page asks its app to handle a standard pane action; true suppresses the default.
enum { evPaneAction = evUser + 921 }; // wparam=PANE_ACTION_*, lparam=TabView*
// Synchronous lifecycle notifications to ancestors; lparam = descendant window.
enum { evDescendantFocus = evUser + 930, evDescendantDestroy, evDescendantDetach };

// Dock host notifications.
enum {
  evDockChanged = evUser + 910,
  evDockOrient,                // wparam: true for a vertical menu or floating snap toolbar
  evDockMeasure,               // lparam: ipoint16_t preferred menu size
};
#define TOOLBAR_ITEM_FLAG_REORDERABLE (1u << 2) // drop onto another reorderable item
// Half-size cell: consecutive custom items pack two per row in a vertical palette.
#define TOOLBAR_ITEM_FLAG_SMALL      (1u << 4)
#define TOOLBAR_ITEM_FLAG_FLEXSPACE  (1u << 5) // spacer or slider shares the remaining length along the toolbar axis
// Slim row: a custom item half a cell tall and a whole cell wide in a single-column vertical
// toolbar, for a one-word choice or a readout. Four of them take the height of two buttons.
#define TOOLBAR_ITEM_FLAG_SLIM       (1u << 6)
#define TOOLBAR_ITEM_FLAG_CENTER     (1u << 8) // anchor an item at the toolbar center between two flexible spaces
#define TOOLBAR_STYLE_GRIP           (1u << 1) // draggable grip on a floating toolbar
#define TOOLBAR_STYLE_COMPACT        (1u << 2) // menu-bar background, icon-only items
#define TOOLBAR_STYLE_TRANSPARENT    (1u << 3) // retain the parent's surface behind toolbar items (TBSTYLE_TRANSPARENT)
#define TOOLBAR_STYLE_WRAPABLE       (1u << 7) // vertical toolbar flows into a new column at the window height (≈ TBSTYLE_WRAPABLE)
#ifdef AX_PLATFORM_TOUCH
#define TOOLBAR_COMPACT_ICON_SIZE   20
#else
#define TOOLBAR_COMPACT_ICON_SIZE   16
#endif
#define TOOLBAR_STYLE_SHOW_LABELS    (1u << 0) // WinAPI-style text below button icons
#define TOOLBAR_STYLE_LIST           (1u << 8) // text right of button icons; a vertical bar's buttons share its width (TBSTYLE_LIST)
#define TOOLBAR_STYLE_SIDEBAR        (1u << 9) // band paints THEME_PART_SIDEBAR: a navigation rail beside content (ActivityBar)

typedef enum {
  TOOLBAR_HORIZONTAL = 0,
  TOOLBAR_VERTICAL,
} toolbar_orientation_t;

// Toolbar item types used with tbSetItems.
typedef enum {
  TOOLBAR_ITEM_BUTTON    = 0,  // icon-only button (owner-drawn)
  TOOLBAR_ITEM_LABEL     = 1,  // static text label (owner-drawn)
  TOOLBAR_ITEM_COMBOBOX  = 2,  // drop-down combobox (embedded child window)
  TOOLBAR_ITEM_TEXTEDIT  = 3,  // single-line text input (embedded child window)
  TOOLBAR_ITEM_SEPARATOR = 4,  // narrow visual separator (owner-drawn)
  TOOLBAR_ITEM_SPACER    = 5,  // invisible gap (owner-drawn, no interaction)
  TOOLBAR_ITEM_DROPDOWN  = 6,  // split button: left half fires btnClicked, right arrow fires tbDropdown
  TOOLBAR_ITEM_CUSTOM,        // drawn by the owner during tbDrawItem
  TOOLBAR_ITEM_SLIDER,        // embedded Slider; defaults to three icon slots; w overrides length
  TOOLBAR_ITEM_SEGMENTED,     // embedded SegmentedControl; text = "One|Two|Three", w = 0 fits the labels
  TOOLBAR_ITEM_TITLE,         // the window's title in the caption font, its subtitle below; starts past panes docked on the left edge
  // A merged title row's tracking separator (≈ NSTrackingSeparatorToolbarItem): the items before it lie
  // over the pane docked on the left edge and the band behind them paints as that sidebar; the rest start past it.
  TOOLBAR_ITEM_SIDEBAR_SEPARATOR,
} toolbar_item_type_t;

// Descriptor for a single toolbar item (used with tbSetItems).
typedef struct {
  toolbar_item_type_t type;   // item type
  int                 ident;  // command ID / button identifier
  const char         *icon;   // SVG base name; TEXTEDIT uses it as a leading icon; NULL = none
  int                 w;      // width, or slider length along toolbar orientation (0 = automatic)
  uint32_t            style;  // TBSTYLE_CHECK / TBSTYLE_CHECKGROUP, BUTTON_DEFAULT, TOOLBAR_ITEM_FLAG_*, CONTROL_SIZE_*
  const char         *text;   // label text, or combobox/textedit initial text
  const char         *tooltip; // tooltip text shown on hover; NULL = none
  uint32_t            color;  // packed 0xAABBGGRR SVG icon tint; 0 uses theme default
  const char         *checked_icon; // shown instead of icon while TBSTATE_CHECKED
  uint32_t            state;  // initial TBSTATE_* bits; live state is read back through tbGetState
  int                 alt_ident; // alternate command while Alt is held; 0 disables
  const char         *alt_icon, *alt_tooltip;
} toolbar_item_t;

// Per-item extras addressed by `ident`; `mask` selects the valid fields (≈ TBBUTTONINFO).
#define TBIF_IMAGE        (1u << 0) // icon
#define TBIF_STYLE        (1u << 1)
#define TBIF_STATE        (1u << 2)
#define TBIF_TOOLTIP      (1u << 3)
#define TBIF_CHECKEDIMAGE (1u << 4) // checked_icon
#define TBIF_COLOR        (1u << 5)
#define TBIF_SIZE         (1u << 6) // w
typedef struct {
  uint32_t    mask;
  int         ident;
  const char *icon;          // copied on set (NULL or "" clears); borrowed on get
  uint32_t    style, state;
  const char *tooltip;       // copied on set; borrowed on get
  const char *checked_icon;  // copied on set; borrowed on get
  uint32_t    color;
  int         w;
} toolbar_button_info_t;

// Tab control messages and notifications (WinAPI TCM_*/TCN_* analogues).
enum {
  tcGetSelection = evUser + 340,
  tcSetSelection,
  tcnSelChange,
  tcSetStyle,       // wparam = TAB_STYLE_* flags
  tcSetImageStrip,   // lparam = bitmap_strip_t*; sets shared icon strip for all tabs
  tcSetTabIcon,      // wparam = tab_index; lparam = (void*)(intptr_t)icon_index in the strip; -1 = clear
  tcAdjustRect,      // lparam = irect16_t* control rect, rewritten to the page area inside it (TCM_ADJUSTRECT)
  tcGetCount,        // returns the number of pages (TCM_GETITEMCOUNT)
  tcGetPage,         // wparam = page index; returns the page window_t*, or NULL when out of range
  tcDeletePage,      // wparam = index; destroys that page and selects a surviving neighbor
  tcGetTabRect,      // wparam = index; lparam = irect16_t* in TabView coordinates
  tcGetStyle,
  tcnBeginDrag,      // evCommand; lparam = tab_drag_t*, synchronous, parent takes capture
  tcMovePage,        // wparam = source index; lparam = tab_move_t*, preserves the content window
  tcSetToolbar,     // wparam=count, lparam=toolbar_item_t*; copied, right-aligned in TabBar
  tcGetToolbar,     // returns the toolbar owner window, or NULL
  tcnAction,        // evCommand; lparam=tab_action_t*, synchronous pane action
  tcHidePage,       // wparam=index; retain the content window but remove its tab
  tcShowPages,      // restore hidden tabs, preserving their content and icons
  tcGetHiddenCount,
  tcHideSingleTab = evUser + 361, // wparam=bool; hide single-tab chrome, retaining pane actions
  tcSetItems,       // wparam=count, lparam=tab_item_t*; copied; header-only tabs, no pages (TCM_INSERTITEM)
  tcGetItemData,    // wparam=index; returns the item's data
  tcSetPageGlyph,   // wparam=page index; lparam=const segment_glyph_t* (names copied); NULL clears
};
enum {
  svGetPane = evUser + 360, // wparam = 0 (left/top) or 1 (right/bottom); returns window_t*
  svSetPaneMargin,         // wparam = shared leaf-pane margin; resize band includes both margins + theme spacing
};
// Card / Badge / TileGrid messages, in the spirit of NSCollectionView / UICollectionView items.
enum {
  lbSetStyle = evUser + 380, // lparam = label_create_params_t*: colour role, font role, single-line truncation
  bdSetColor,                // wparam = sys_color_idx_t
  cdSetEdgeColor,            // lparam = (void *)(uintptr_t) packed colour; alpha 0 = no accent edge
  cdSetState,                // wparam = ctrl_state_t bits (CTRL_SELECTED | CTRL_FOCUSED)
  cdnClicked,                // card -> parent (evCommand): LOWORD = card id, lparam = card
  cdnActivated,              // card -> parent (evCommand): double-click
  tgSetMinTileWidth,         // wparam = minimum tile width in pixels
  tgGetSelection,            // returns the selected tile index or -1
  tgSetSelection,            // wparam = tile index (-1 clears); does not notify
  tgClear,                   // destroys every tile and clears the selection
  tgnSelChange,              // tile grid -> root (evCommand): LOWORD = tile index, lparam = grid
  tgnActivate,               // tile grid -> root (evCommand): Enter or double-click on a tile
  bbSetTailOffset,           // SpeechBubble: wparam = tail x position in local pixels (0 = centered)
  bbSetTailSide,             // SpeechBubble: wparam = TOOLTIP_TAIL_TOP or TOOLTIP_TAIL_BOTTOM
};
// Segmented control messages (NSSegmentedControl / auto-radio group analogue).
// Segment labels are separated by '|' in the window title or sgSetSegments.
enum {
  sgSetSegments = evUser + 400, // lparam = const char* "One|Two|Three"; replaces every segment
  sgAddSegment,                 // lparam = const char* label; returns the new index or -1
  sgGetCount,                   // returns the number of segments
  sgGetSelection,               // returns the selected index or -1
  sgSetSelection,               // wparam = index (-1 clears); does not notify
  sgGetSegmentRect,             // wparam = index; lparam = irect16_t* out, in control coordinates
  sgSetImageStrip,              // lparam = bitmap_strip_t* (copied, texture not owned); shared by every segment
  sgSetSegmentIcon,             // wparam = index; lparam = (void*)(intptr_t)icon index in the strip; -1 = clear
  sgSetStyle,                   // wparam = SEGMENTED_STYLE_* flags
  sgSetSegmentColor,            // wparam = index; lparam = (void*)(uintptr_t)color dot drawn before the label; 0 clears
  sgnSelChange,                 // control -> parent (evCommand): LOWORD = control id, lparam = control
  sgSetSegmentGlyph,            // wparam = index; lparam = const segment_glyph_t* named icons (copied); NULL clears
  sgGetSegmentText,             // wparam = index; lparam = char[SEGMENTED_LABEL_MAX] out
};
// SwatchGrid: a palette of colour swatches, one selected.
enum {
  swSetColors = evUser + 580,   // wparam = count; lparam = const uint32_t* colours (copied)
  swSetSel,                     // wparam = index, -1 for none; shows the page that holds it
  swGetSel,                     // returns the selected index, or -1
  swnSelChange,                 // control -> parent (evCommand): LOWORD = control id, lparam = control
};
// Ribbon messages (≈ the Windows Ribbon framework's IUIFramework). Commands are addressed by
// their ident, wherever they sit; a command placed twice keeps one state.
enum {
  rbSetRibbon = evUser + 600,   // lparam = const ribbon_def_t* (borrowed: static data, as menus are)
  rbGetActiveTab,               // returns the active tab's index
  rbSetActiveTab,               // wparam = tab index
  rbGetState,                   // wparam = command ident; returns TBSTATE_* bits, or -1 when absent
  rbSetState,                   // wparam = command ident, lparam = (void *)(uintptr_t)TBSTATE_* bits
  rbGetLayout,                  // returns ribbon_layout_t
  rbSetLayout,                  // wparam = ribbon_layout_t
  rbGetMinimized,               // nonzero while only the tab row shows
  rbSetMinimized,               // wparam = nonzero hides the command panel (≈ Ctrl+F1)
  rbGetItemRect,                // wparam = command ident; lparam = irect16_t* out, in control coordinates; false when not shown
  rbGetTabRect,                 // wparam = tab index, -1 = the application-menu button; lparam = irect16_t* out; false for a hidden contextual tab
  rbGetContexts,                // returns the mask of contexts whose tabs show
  rbSetContexts,                // wparam = mask of ribbon_tab_t.context bits; lparam nonzero opens the first tab this reveals
  rbGetBadge,                   // wparam = command ident; returns the count, or -1 when absent
  rbSetBadge,                   // wparam = command ident; lparam = (void *)(intptr_t) count; 0 hides the badge
  rbGetControl,                 // wparam = ident of a RIBBON_ITEM_CONTROL; returns its hosted window_t*, or 0
  rbSetValue,                   // wparam = ident of a RIBBON_ITEM_CONTROL; lparam = const char* readout (copied); NULL restores the declared one
  rbUpdateLayout,               // a hosted control now measures differently: lay the tab out again
  rbGetRowMenuRect,             // wparam = menu index, lparam = irect16_t* out; false if it does not fit
};
// Sprite controls (SpriteButton / SpriteSlider): bitmap-skinned variants of Button and Slider.
// SpriteSlider also answers slSetRange / slSetPos / slGetPos and notifies with sliderValueChanged,
// exactly like Slider; SpriteButton toggles with btnSetCheck / btnGetCheck and notifies btnClicked.
// SPRITE_BUTTON_DOUBLECLICK enables btnDoubleClicked and consumes the second release.
enum {
  spbSetSprites = evUser + 500,   // lparam = sprite_button_t* (copied, assets stay caller-owned)
  spsSetSprites,                  // lparam = sprite_slider_t* (copied; the bitmap stays caller-owned)
  spsSetThumbVisible,             // wparam = 0 hides the thumb (e.g. no track loaded), nonzero shows it
  spsIsDragging,                  // returns nonzero while the thumb is held
  spsnReleased,                   // slider -> parent (evCommand): LOWORD = control id, lparam = slider; the thumb was let go
  spbSetModel,                    // lparam = borrowed skinned_sprite_t*, NULL clears
  spbGetModelBounds,              // lparam = irect16_t*, posed geometry in client space
};
// A segment's named icon, drawn in the segment's own colour; checked_icon (or NULL) shows while it is selected.
typedef struct { const char *icon, *checked_icon; } segment_glyph_t;
#define SEGMENTED_MAX_SEGMENTS 24
#define SEGMENTED_STYLE_ICONS_ONLY (1u << 0) // a segment with an icon shows it alone; its label becomes the tooltip
#define SEGMENTED_STYLE_SINGLE_ROW (1u << 1) // keep icons and captions in one row even at tall heights
#define SEGMENTED_LABEL_MAX    128
#define SEGMENTED_PADDING      8  // horizontal label padding inside one segment
#define SEGMENTED_INSET        2  // track margin around the segments
#define TAB_CONTROL_HEIGHT (ui_px("TabView::tab", "height"))
#define TAB_STYLE_ICONS_ONLY (1u << 0) // show tab icons without page-title labels
#define TAB_STYLE_DRAG_TABS (1u << 3) // notify parent after a TabBar drag threshold
#define TAB_STYLE_RESTORE_FOCUS (1u << 2) // restore each page's focused descendant on selection
#define TAB_STYLE_SIDEBAR    (1u << 1) // tabs as a vertical list down the left edge; pages fill the rest
#define TAB_STYLE_HIDE_SINGLE_TAB (1u << 4)
#define TAB_STYLE_PANE (1u << 5) // Page pane: selected tab meets the pane's top edge
#define TAB_SIDEBAR_ROW_HEIGHT 24

// Analogous to WinAPI CW_USEDEFAULT: pass as x or y to create_window() /
// create_window_from_form() to let the framework auto-position the window.
#define CW_USEDEFAULT  (-32768)

// Icon enumerations for UI controls
typedef enum {
  icon8_minus,
  icon8_collapse,
  icon8_maximize,
  icon8_dropdown,
  icon8_checkbox,
  icon8_editor_helmet,
  // Scrollbar arrow icons (indices 9–12) and resize-corner icon (index 13).
  // Pixels for these slots were added to icons.c at their respective positions.
  icon8_scroll_up    = 9,
  icon8_scroll_right = 10,
  icon8_scroll_down  = 11,
  icon8_scroll_left  = 12,
  icon8_resize_br    = 13,
  icon8_count,
} icon8_t;

// System color indices — analogous to WinAPI GetSysColor(nIndex).
// Access via get_sys_color(brXxx); change via set_sys_colors().
typedef enum {
  brTransparent          = 0,   // fully transparent / no fill
  brControlBg            = 1,   // dialog, panel face, active tab, and tab pane
  brWindowDarkBg         = 2,   // dark secondary panel background
  brWorkspaceBg          = 3,   // document / canvas workspace area
  brActiveTitlebar       = 4,   // focused window title bar background
  brActiveTitlebarText   = 5,   // focused window title bar text
  brInactiveTitlebar     = 6,   // unfocused window title bar background
  brInactiveTitlebarText = 7,   // unfocused window title bar text
  brStatusbarBg          = 8,   // status bar background
  brLightEdge            = 9,   // highlight edge of beveled elements
  brDarkEdge             = 10,  // shadow edge of beveled elements
  brFlare                = 11,  // corner flare of beveled elements
  brAccent               = 12,  // focus, selection, and active-state accent
  brButtonInner          = 13,  // inner fill of button
  brButtonHover          = 14,  // button hover state
  brTextNormal           = 15,  // standard text
  brTextDisabled         = 16,  // disabled / inactive text
  brTextError            = 17,  // error message text
  brTextSuccess          = 18,  // success message text
  brBorderFocus          = 19,  // focused item dark outline
  brBorderActive         = 20,  // active item border
  brFolderText           = 21,  // folder entry text in file lists
  brColumnViewBg         = 22,  // report/icon column view background
  brModalOverlay         = 23,  // modal owner dimming overlay (ARGB with alpha)
  brToolbarForeground    = 24,  // toolbar icons, labels, and dropdown arrows
  brPanelDark            = 25,  // inactive tabs; one step below the face
  brPanelDarker          = 26,  // toolbar chrome and Page background, outside the panes
  brTextWarning          = 27,  // attention needed but not an error (uncommitted, pending)
  brTextInfo             = 28,  // neutral informational status (to push, to pull)
  brTextSecondary        = 29,  // readable de-emphasised text (subtitles, metadata); brTextDisabled is for inactive controls
  brTextOnColor          = 30,  // dark ink on vivid gradient cards and other bright tinted surfaces
  brSelectionTop         = 31,  // selection gradient endpoints (sRGB)
  brSelectionBottom      = 32,
  brTabBarBg             = 34,  // tab strip: between Page background and inactive tab face
  brAccentText           = 35,  // text and icons on accent fills: selection, default button, hovered menu item
  brDesktopBg            = 36,  // desktop behind root windows (UI_INIT_DESKTOP)
  brInfoBackground       = 37,  // informational speech balloon surface
  brInfoText             = 38,  // text on the informational balloon
  brTooltipBackground    = 39,  // ordinary hover tooltip surface
  brTooltipText          = 40,  // text on the hover tooltip
  brCount                = 41
} sys_color_idx_t;

// Runtime-accessible theme table (defined in user/theme.c).
extern uint32_t g_sys_colors[brCount];

// Inline color lookup — equivalent to WinAPI GetSysColor(nIndex).
static inline uint32_t get_sys_color(sys_color_idx_t idx) {
  return g_sys_colors[idx];
}

// Macros for creating rectangles
#define MAKERECT(X, Y, W, H) (&(irect16_t){X, Y, W, H})

// Macros for extracting DWORD parts
#ifndef LOWORD
# define LOWORD(l) ((uint16_t)(l & 0xFFFF))
#endif

#ifndef HIWORD
# define HIWORD(l) ((uint16_t)((l >> 16) & 0xFFFF))
#endif

#ifndef MAKEDWORD
# define MAKEDWORD(low, high) ((uint32_t)(((uint16_t)(low)) | ((uint32_t)((uint16_t)(high))) << 16))
#endif

#ifndef MAKEWPARAM
# define MAKEWPARAM(lo, hi) MAKEDWORD(lo, hi)
#endif

// Helper macros
#ifndef MAX
# define MAX(a, b) ((a) > (b) ? (a) : (b))
#endif

#ifndef MIN
# define MIN(a, b) ((a) < (b) ? (a) : (b))
#endif


#endif
