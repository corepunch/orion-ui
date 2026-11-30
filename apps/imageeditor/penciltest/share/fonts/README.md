# PencilTest CJK font subsets

The regular Japanese, Korean, and Simplified Chinese faces are from
Noto Sans CJK 2.004 at revision
`523d033d6cb47f4a80c58a35753646f5c3608a78` of
[notofonts/noto-cjk](https://github.com/notofonts/noto-cjk/tree/523d033d6cb47f4a80c58a35753646f5c3608a78/Sans/OTF).
The original faces contain the copyright notices. The font license is
included in `NotoSansCJK-OFL.txt`.

Regenerate each subset when its catalog changes. Run this from the font
directory with the upstream face as the input.

```sh
hb-subset /path/to/upstream/NotoSansCJKjp-Regular.otf \
  --text-file=../locale/ja.xml --output-file=NotoSansCJKjp-Regular.otf
```

Use `kr` and `ko.xml` for Korean, and `sc` and `zh-Hans.xml` for Simplified
Chinese.
