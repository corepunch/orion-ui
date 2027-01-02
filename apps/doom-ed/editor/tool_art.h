#ifndef __EDITOR_TOOL_ART_H__
#define __EDITOR_TOOL_ART_H__

#include <editor/items.h>

// The drawing tools stand among monsters and items, so they are pixel pictures in the colours of Doom.
enum { TOOL_ART_SIZE = 19 };
static const char tool_colors[] = "#ksSLHbBOfFGyYr";
static const uint32_t tool_palette[] = {
  0x17120f, 0x2f2923, 0x4b4640, 0x6b645b, 0x938a7d, 0xbdb3a2, 0x4f2f1b, 0x7a4b2b,
  0xa56f43, 0x3b4a2c, 0x566b3c, 0x7b9150, 0xffc83d, 0xfff0a0, 0xd0281c
};

static const char *const tool_art[][TOOL_ART_SIZE] = {
  [ItemRoom] = {
    "###################",
    "#kkkkkkkkkkkkkkkkk#",
    "#Sssssssssssssssss#",
    "#Skkkkkkkkkkkkkkss#",
    "#kSSsssssssssssskk#",
    "#SSSSOOObOOObOkkss#",
    "#SSSkBBBbBBBbBssss#",
    "#SkkSbbbbbbbbbssss#",
    "#kSSSObOOObOOOsskk#",
    "#SSSSBbBBBbBBBkkss#",
    "#SSSkbbbbbbbbbssss#",
    "#SkkSOOObOOObOssss#",
    "#kSSSffFFffGFFsskk#",
    "#SSSFFFffGFFfffkss#",
    "#SSFFFfGfFFFFfGfss#",
    "#SkffGFFFfffGFFFss#",
    "#kfGffFFFfGffFFFFk#",
    "#GFFFfffGFFFFFfGff#",
    "###################",
  },
  [ItemDoor] = {
    ".#################.",
    ".#HHHHHHHHHHHHHHH#.",
    ".#HSSSSSSSSSSSSHS#.",
    ".#HS###########HS#.",
    ".#ss#LLLL#LLLL#ss#.",
    ".#HS#LSrr#LrrS#HS#.",
    ".#HS#LSSS#LSSS#HS#.",
    ".#HS#kkkk#kkkk#HS#.",
    ".#HS#LLLL#LLLL#HS#.",
    ".#ss#LSSS#LSSS#ss#.",
    ".#HS#LSSS#LSSS#HS#.",
    ".#HS#kkkk#kkkk#HS#.",
    ".#HS#LLLL#LLLL#HS#.",
    ".#HS#LSSS#LSSS#HS#.",
    ".#ss#LSSS#LSSS#ss#.",
    ".#HS###yy##yy##HS#.",
    ".#HS##yy##yy###HS#.",
    ".#HS#yy##yy##y#HS#.",
    ".#################.",
  },
  [ItemCorners] = {
    "...................",
    ".#####...#####.....",
    ".#Yyy#####Yyy#.....",
    ".#yyy#HHH#yyy#.....",
    ".#yyy#####yyy#.....",
    ".#####BBB######....",
    "..#H#BbbbBBB######.",
    "..#H#BbbbBBBb#Yyy#.",
    "..#H#BbbbBBBb#yyy#.",
    "..#H#bBBBbbbB#yyy#.",
    "..#H#bBBBbbbB#####.",
    "..#H#bBBBbbbBB#H#..",
    "..#H#BbbbBBBbb#H#..",
    ".#####bbbBBBb#####.",
    ".#Yyy#########Yyy#.",
    ".#yyy#HHHHHHH#yyy#.",
    ".#yyy#########yyy#.",
    ".#####.......#####.",
    "...................",
  },
};

#endif
