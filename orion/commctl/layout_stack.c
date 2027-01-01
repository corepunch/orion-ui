#include <orion/user/user.h>
#include <orion/user/messages.h>
#include "commctl_internal.h"

extern void layout_grid_measure_window(window_t *win, layout_measure_t *m);
extern void layout_grid_arrange_window(window_t *win, const irect16_t *rect);
extern void layout_flow_measure_window(window_t *win, layout_measure_t *m);
extern void layout_flow_arrange_window(window_t *win, const irect16_t *rect);

void layout_stack_measure_window(window_t *win, layout_measure_t *m) {
  irect16_t cr = get_client_rect(win);
  if (m) {
    if (m->avail_w > 0) cr.w = m->avail_w;
    if (m->avail_h > 0) cr.h = m->avail_h;
  }
  irect16_t content = layout_content_rect(win, cr);
  int content_w = content.w;
  int content_h = content.h;
  int count = 0;
  int desired_w = 0;
  int desired_h = 0;
  int gap = layout_spacing_for(win);

  for (window_t *child = win ? win->children : NULL; child; child = child->next) {
    if (layout_child_is_collapsed(child)) continue;
    layout_measure_t cm = layout_measure_child(child, content_w, content_h);
    if (layout_is_horizontal(win)) {
      if (count > 0) desired_w += gap;
      desired_w += cm.desired_w;
      if (cm.desired_h > desired_h) desired_h = cm.desired_h;
    } else {
      if (count > 0) desired_h += gap;
      desired_h += cm.desired_h;
      if (cm.desired_w > desired_w) desired_w = cm.desired_w;
    }
    count++;
  }

  if (m) {
    irect16_t pad = layout_padding_for(win);
    m->desired_w = MAX(1, desired_w + pad.x + pad.w);
    m->desired_h = MAX(1, desired_h + pad.y + pad.h);
  }
}

void layout_stack_arrange_window(window_t *win, const irect16_t *rect) {
  irect16_t cr = rect ? *rect : get_client_rect(win);
  irect16_t content = layout_content_rect(win, cr);
  int gap = layout_spacing_for(win);
  
  // Debug: main window and content stack layout
  // (Removed unused child_count tracking)

  if (layout_is_horizontal(win)) {
    int total_fixed = 0;
    int stretch_count = 0;
    for (window_t *child = win ? win->children : NULL; child; child = child->next) {
      if (layout_child_is_collapsed(child)) continue;
      layout_measure_t cm = layout_measure_child(child, content.w, content.h);
      bool stretchable = (child->flags & WINDOW_FLEXSPACE) != 0;
      if (stretchable) stretch_count++;
      else total_fixed += cm.desired_w;
    }
    int total_gap = layout_horizontal_gap_total(win ? win->children : NULL, gap);
    int remaining = content.w - total_fixed - total_gap;
    if (remaining < 0) remaining = 0;
    int stretch_share = stretch_count > 0 ? remaining / stretch_count : 0;
    int x = content.x;
    bool placed_child = false;
    for (window_t *child = win ? win->children : NULL; child; child = child->next) {
      if (layout_child_is_collapsed(child)) continue;
      if (placed_child) x += gap;
      layout_measure_t cm = layout_measure_child(child, content.w, content.h);
      bool stretchable = (child->flags & WINDOW_FLEXSPACE) != 0;
      int cw = stretchable ? stretch_share : cm.desired_w;
      int ch = layout_definite_h(child) ? MIN(cm.desired_h, content.h) : layout_apply_alignment(content.h, cm.desired_h, child->layout.v_align);
      int cy = content.y;
      if (child->layout.v_align == LAYOUT_ALIGN_CENTER)
        cy += (content.h - ch) / 2;
      else if (child->layout.v_align == LAYOUT_ALIGN_END)
        cy += content.h - ch;
      layout_arrange_child(child, R(x, cy, cw, ch));
      x += cw;
      placed_child = true;
    }
  } else {
    int total_fixed = 0;
    int stretch_count = 0;
    int count = 0;
    
    for (window_t *child = win ? win->children : NULL; child; child = child->next) {
      if (layout_child_is_collapsed(child)) continue;
      layout_measure_t cm = layout_measure_child(child, content.w, content.h);
      bool stretchable = (child->flags & WINDOW_FLEXSPACE) != 0;
      if (stretchable) stretch_count++;
      else total_fixed += cm.desired_h;
      count++;
    }
    int total_gap = (count > 0) ? gap * (count - 1) : 0;
    int remaining = content.h - total_fixed - total_gap;
    if (remaining < 0) remaining = 0;
    int stretch_share = stretch_count > 0 ? remaining / stretch_count : 0;
    
    int y = content.y;
    for (window_t *child = win ? win->children : NULL; child; child = child->next) {
      if (layout_child_is_collapsed(child)) continue;
      if (y > content.y) y += gap;
      layout_measure_t cm = layout_measure_child(child, content.w, content.h);
      int cw = layout_definite_w(child) ? MIN(cm.desired_w, content.w) : layout_apply_alignment(content.w, cm.desired_w, child->layout.h_align);
      bool stretchable = (child->flags & WINDOW_FLEXSPACE) != 0;
      int ch = stretchable ? stretch_share : cm.desired_h;
      int cx = content.x;
      if (child->layout.h_align == LAYOUT_ALIGN_CENTER)
        cx += (content.w - cw) / 2;
      else if (child->layout.h_align == LAYOUT_ALIGN_END)
        cx += content.w - cw;
      layout_arrange_child(child, R(cx, y, cw, ch));
      y += ch;
    }
  }
}

static void stack_arrange(window_t *win, bool measure_scroll) {
  if ((win->flags & WINDOW_VSCROLL) && !layout_is_horizontal(win)) {
    if (measure_scroll)
      window_set_scroll_content(win, 0, 0, layout_padding_for(win), (irect16_t){0});
    irect16_t viewport = get_client_rect(win);
    viewport.h = MAX(viewport.h, win->vscroll.max_val);
    viewport = window_scroll_rect_to_client(win, viewport);
    layout_stack_arrange_window(win, &viewport);
    return;
  }
  layout_stack_arrange_window(win, NULL);
}

void layout_flow_horizontal(window_t *first, int start_x, int gap) {
  int cur_x = start_x;
  bool placed_child = false;
  for (window_t *child = first; child; child = child->next) {
    if (layout_child_is_collapsed(child)) continue;
    if (placed_child) cur_x += gap;
    child->frame.x = cur_x;
    cur_x += child->frame.w;
    placed_child = true;
  }
}

result_t win_stack(window_t *win, uint32_t msg, uint32_t wparam, void *lparam) {
  switch (msg) {
    case evCreate: {
      win->flags |= WINDOW_AUTO_LAYOUT | WINDOW_LAYOUT_CONTAINER;
      win->flags &= ~WINDOW_STACK_HORIZONTAL;
      win->layout.layout_spacing = 4;
      win->layout.layout_padding = (irect16_t){0, 0, 0, 0};
      win->layout.layout_margin = (irect16_t){0, 0, 0, 0};
      win->layout.layout_sheet = LAYOUT_SHEET_ALL;
      win->layout.h_align = LAYOUT_ALIGN_STRETCH;
      win->layout.v_align = LAYOUT_ALIGN_STRETCH;
      
      if (lparam) {
        // Try form_ctrl_def_t* first (from create_window_from_form)
        const form_ctrl_def_t *cd = (const form_ctrl_def_t *)lparam;
        // Check if class_name field looks like a realistic pointer (not a small integer/flag)
        // Real pointers are typically > 16MB on modern systems; flags like WINDOW_STACK_HORIZONTAL (0x80000) are much smaller
        if (cd->class_name && (uintptr_t)cd->class_name > 0x1000000) {
          // Parse as form_ctrl_def_t*
          if (cd->flags & WINDOW_STACK_HORIZONTAL)
            win->flags |= WINDOW_STACK_HORIZONTAL;
          if (cd->layout_spacing > 0)
            win->layout.layout_spacing = cd->layout_spacing;
          win->layout.layout_padding = cd->padding;
          win->layout.layout_margin = cd->margin;
          win->layout.layout_sheet = cd->layout_sheet;
        } else {
          // Parse as legacy layout_view_config_t* (from direct create_window)
          const layout_view_config_t *cfg = (const layout_view_config_t *)lparam;
          if (cfg->orientation & WINDOW_STACK_HORIZONTAL)
            win->flags |= WINDOW_STACK_HORIZONTAL;
          if (cfg->spacing > 0)
            win->layout.layout_spacing = cfg->spacing;
          win->layout.layout_padding = cfg->padding;
          win->layout.layout_margin = cfg->margin;
          win->layout.layout_sheet = cfg->spacing > 0 ? 0 : LAYOUT_SHEET_SPACING;
        }
      }
      layout_style_resolve(win, "StackView", LAYOUT_GAP_MAIN);
      layout_update_ink(win, THEME_PART_STACK_VIEW);
      return true;
    }
    case evMeasure: {
      layout_measure_t *m = (layout_measure_t *)lparam;
      if (!m)
        return MAKEDWORD(1, 1);
      layout_stack_measure_window(win, m);
      layout_measure_empty(win, m);
      if (m->desired_w < 1) m->desired_w = 1;
      if (m->desired_h < 1) m->desired_h = 1;
      return MAKEDWORD((uint16_t)m->desired_w, (uint16_t)m->desired_h);
    }
    case evMeasureScrollContent: {
      layout_measure_t *m = lparam;
      if (!m || layout_is_horizontal(win)) return false;
      irect16_t pad = layout_padding_for(win);
      layout_measure_t full = {MAX(1, m->avail_w + pad.x + pad.w), 1, 0, 0};
      layout_stack_measure_window(win, &full);
      m->desired_w = 0;
      m->desired_h = MAX(0, full.desired_h - pad.y - pad.h);
      return true;
    }
    case evArrange: {
      layout_arrange_t *a = (layout_arrange_t *)lparam;
      if (a) {
        win->frame = a->rect;
        stack_arrange(win, true);
      }
      return MAKEDWORD((uint16_t)MAX(1, win->frame.w),
                       (uint16_t)MAX(1, win->frame.h));
    }
    case evResize:
      stack_arrange(win, true);
      return true;
    case evVScroll:
      if (!(win->flags & WINDOW_VSCROLL) || layout_is_horizontal(win)) return false;
      stack_arrange(win, false);
      invalidate_window(win);
      return true;
    case evKeyDown:
      if (!win->vscroll.visible || layout_is_horizontal(win) || ui_get_mod_state()) return false;
      switch (wparam) {
        case AX_KEY_PGUP:     send_message(win, evVScroll, MAX(0, win->vscroll.pos - win->vscroll.page), NULL); return true;
        case AX_KEY_PGDN:     send_message(win, evVScroll, win->vscroll.pos + win->vscroll.page, NULL); return true;
        case AX_KEY_HOME:     send_message(win, evVScroll, 0, NULL); return true;
        case AX_KEY_END:      send_message(win, evVScroll, win->vscroll.max_val, NULL); return true;
      }
      return false;
    case evDestroy:
      layout_backdrop_clear(win);
      return false;
    case evPaint:
      layout_paint(win, THEME_PART_STACK_VIEW);
      return true;
    case evThemeChanged:
      layout_update_ink(win, THEME_PART_STACK_VIEW);
      layout_style_refresh(win, "StackView", LAYOUT_GAP_MAIN);
      return false;
    case evCommand:
    case evParentNotify:
      return win->parent ? send_message(win->parent, msg, wparam, lparam) : false;
    default:
      return false;
  }
}

result_t win_stackview(window_t *win, uint32_t msg, uint32_t wparam, void *lparam) {
  return win_stack(win, msg, wparam, lparam);
}
