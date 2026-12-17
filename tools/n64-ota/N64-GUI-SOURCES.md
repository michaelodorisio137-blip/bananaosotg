# Authentic visual sources
- Nintendo original N64 hardware page: https://www.nintendo.co.jp/n01/n64/hardware/index.html
- Wordmark GIF (352×85): https://www.nintendo.co.jp/n01/n64/hardware/h_logo.gif
  SHA-256 `651d56eebc3f0bee569a624135f6b1ed221721d49f3f1467967a538ad025f216`.
  The top 352×55 region preserves the entire NINTENDO 64 wordmark, including its registered mark; the separate Japanese hardware subtitle below is omitted. No visual synthesis, edits, recoloring or vector tracing.
- Nintendo's 1998 Banjo-Kazooie page: https://www.nintendo.co.jp/n01/n64/software/nus_p_nbkj/index.html
- Official Nintendo / Rare character image (310×179): https://www.nintendo.co.jp/n01/n64/software/nus_p_nbkj/bk1.gif
  SHA-256 `ae2e0235ad367a9724d66609be2a660e53adcffabee8e2fd9c7f1514fb5c5a10`.
  Displayed at an exact-ratio nearest-neighbor size that fits the header, preserving published colors and GIF transparency. Its animation moves only the unmodified raster at whole pixels. Nintendo's original page credits Nintendo and Rare.
- The data include is a deterministic encoding of palette runs. Re-run with `python3 generate-official-assets.py bk-bk1.gif ae2e0235ad367a9724d66609be2a660e53adcffabee8e2fd9c7f1514fb5c5a10`. Source availability is not a grant of redistribution rights; no game ROM or extracted ROM assets used.
