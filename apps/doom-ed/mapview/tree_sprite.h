#pragma once
#include <mapview/sprites.h>

// One indexed silhouette. The spring cherry and fruiting apple share the branches.
static const char tree_pixels[40][33] = {
  "             ######",
  "          ###++++++##",
  "        ##++**+***+++#",
  "       #+****++*+ooo++##",
  "     ##++**+ooo++oo+oo++#",
  "    #+**++ooo+o+**+o==++##",
  "   #+**++o==oo++***++=oo++#",
  "   #+*+oo=+rRoo++*+++oo+*+#",
  "  #++ooo==+RRo==++oo=++**++#",
  "  #+oo==oo+r===ooo===oo+*+o#",
  "  #o==o++ooo==+o==ooo=rR+oo##",
  " ##o=+**+==++**++oo==+RR=oo++#",
  "#+++**++oo+**+*++o=oo+r=o+**+#",
  "#+**++o=o+**++oo=oo++oo++*++o#",
  "#+++oo===+++oo==o++**+===oo+o=#",
  "#oo+rR=o++oo==rRo+**++oo=ooo==#",
  " #o+RR=ooo===+RRoo++oo==o==oo#",
  " #==r=o==oo=oor==ooo=rR==oo=o#",
  " #=oo=o+++oo==o==oo=+RR=o===#",
  "  #=o++*++oo==oo++o==r=oo==#",
  "   #=+++o=o=oo=++ooo==o==##",
  "    #=oo===oo==oo===oo==#",
  "     ##==#bb#===#b#==###",
  "       ## #tb###bt#b#",
  "           #tb#tbbt#",
  "           #btbtbb#",
  "            #ttbb#",
  "             #htb#",
  "             #httb#",
  "             #httb#",
  "             #ttbb#",
  "             #htbb#",
  "             #httb#",
  "            #thttbb#",
  "            #hhttbb#",
  "          =#htttbbbb#o",
  "        o=#ttbttbbbtb#=o",
  "       =oohb#bthbb#bbbo=o",
  "         ===#ttb#======",
  "            ==== "
};

static void upload_tree(sprite_t *sprite, bool cherry, bool picked) {
  static const char keys[] = "#=o+*rRbth";
  static const uint32_t colors[][10] = {
    {0x172b22,0x235038,0x387a39,0x70a939,0xafd950,0xb51c21,0xff4630,0x542e21,0x96512b,0xcb8746},
    {0x381e37,0x833957,0xc75478,0xf0889b,0xffd0bb,0x8e123b,0xb91d4f,0x4c2630,0x834040,0xc47258}
  };
  uint8_t rgba[40][32][4] = {0};
  for (int y = 0; y < 40; y++) {
    for (int x = 0; x < 32 && tree_pixels[y][x]; x++) {
      const char *key = strchr(keys, tree_pixels[y][x]);
      if (!key) continue;
      if (picked && (*key == 'r' || *key == 'R')) key = keys + 2;
      uint32_t c = colors[cherry][key - keys];
      uint8_t *p = rgba[y][x];
      p[0] = c >> 16;
      p[1] = c >> 8;
      p[2] = c;
      p[3] = 255;
    }
  }
  R_GpuGenTextures(1, &sprite->texture);
  R_GpuBindTexture(GL_TEXTURE_2D, sprite->texture);
  R_GpuTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
  R_GpuTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
  R_GpuTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, 32, 40, 0, GL_RGBA, GL_UNSIGNED_BYTE, rgba);
}
