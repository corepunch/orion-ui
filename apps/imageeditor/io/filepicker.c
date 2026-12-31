// File picker dialog — thin wrapper around the framework's
// get_open_filename() / get_save_filename().
// Pencil Test saves layered PTF projects; indexed imports also accept PCX/BMP.
// RGBA editing saves PNG, with separate GIF/APNG exports.

#include "imageeditor.h"

// Wrapper kept for backward compatibility with win_menubar.c.
bool show_file_picker(window_t *parent, bool save_mode,
                      char *out_path, size_t out_sz) {
  openfilename_t ofn = {0};
  ofn.lStructSize  = sizeof(ofn);
  ofn.hwndOwner    = parent;
  ofn.lpstrFile    = out_path;
  ofn.nMaxFile     = (uint32_t)out_sz;
#if IMAGEEDITOR_INDEXED
  ofn.lpstrFilter  = "Animation and Image Files\0*.ptf;*.flc;*.fli;*.pcx;*.bmp\0"
                     "Pencil Test Project\0*.ptf\0"
                     "FLC Animation\0*.flc\0"
                     "PCX Files\0*.pcx\0"
                     "BMP Files\0*.bmp\0"
                     "All Files\0*.*\0";
#else
  ofn.lpstrFilter  = "Image Files\0*.png;*.jpg;*.jpeg;*.bmp\0"
                     "PNG Files\0*.png\0"
                     "JPEG Files\0*.jpg;*.jpeg\0"
                     "All Files\0*.*\0";
#endif
  if (save_mode) {
    const char *ext = strrchr(out_path, '.');
    if (ext && !strcasecmp(ext, ".gif")) ofn.lpstrFilter = "GIF Animation\0*.gif\0";
    else if (ext && !strcasecmp(ext, ".png")) ofn.lpstrFilter = "PNG Image\0*.png\0";
#if IMAGEEDITOR_BW
    else ofn.lpstrFilter = "Pencil Test Project\0*.ptf\0";
    if (!out_path[0]) snprintf(out_path, out_sz, "Untitled.ptf");
#if IMAGEEDITOR_RIBBON
    // An unsaved project's default location is the same app-owned Projects
    // directory used by the welcome gallery; other destinations still work.
    if (!strchr(out_path, '/')) {
      char dir[MAX_FILENAME], name[MAX_FILENAME];
      if (pencil_project_directory(dir,sizeof(dir)) &&
          snprintf(name,sizeof(name),"%s/%s",dir,out_path)<(int)sizeof(name) &&
          strlen(name)<out_sz) snprintf(out_path,out_sz,"%s",name);
    }
#endif
#elif !IMAGEEDITOR_INDEXED
    else ofn.lpstrFilter = "PNG Image\0*.png\0";
    if (!out_path[0]) snprintf(out_path, out_sz, "Untitled.png");
#endif
  }
  ofn.nFilterIndex = 1;
  ofn.Flags        = save_mode ? OFN_OVERWRITEPROMPT : OFN_FILEMUSTEXIST;

  if (save_mode)
    return get_save_filename(&ofn);
  else
    return get_open_filename(&ofn);
}

// Picture picker for backgrounds: the Photos library on iOS, else the
// Open dialog starting in the user's Pictures folder.
bool show_image_picker(window_t *parent, char *out_path, size_t out_sz) {
  if (!out_path || !out_sz) return false;
  const char *home = getenv("HOME");
  struct stat st;
  char pictures[MAX_FILENAME];
  if (home && snprintf(pictures, sizeof(pictures), "%s/Pictures", home) < (int)sizeof(pictures) &&
      !stat(pictures, &st) && S_ISDIR(st.st_mode))
    snprintf(out_path, out_sz, "%s/", pictures);
  else out_path[0] = '\0';
  openfilename_t ofn = {0};
  ofn.lStructSize  = sizeof(ofn);
  ofn.hwndOwner    = parent;
  ofn.lpstrFile    = out_path;
  ofn.nMaxFile     = (uint32_t)out_sz;
  ofn.lpstrFilter  = "Pictures\0*.jpg;*.jpeg;*.png;*.bmp\0"
                     "JPEG Files\0*.jpg;*.jpeg\0"
                     "PNG Files\0*.png\0"
                     "All Files\0*.*\0";
  ofn.nFilterIndex = 1;
  ofn.Flags        = OFN_FILEMUSTEXIST;
  return get_open_image_filename(&ofn);
}
