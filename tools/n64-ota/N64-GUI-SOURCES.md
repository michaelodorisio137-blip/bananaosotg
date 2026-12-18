# Nintendo 64 wordmark

- Nintendo original N64 hardware page: https://www.nintendo.co.jp/n01/n64/hardware/index.html
- Wordmark GIF (352×85): https://www.nintendo.co.jp/n01/n64/hardware/h_logo.gif
  SHA-256 `651d56eebc3f0bee569a624135f6b1ed221721d49f3f1467967a538ad025f216`.
  The top 352×55 region keeps the complete NINTENDO 64 wordmark; its separate Japanese subtitle is omitted. No recoloring or tracing.
- The C include is a deterministic encoding of palette runs. Place `h_logo.gif` alongside `generate-official-assets.py`, then run `python3 generate-official-assets.py`. Source availability is not a grant of redistribution rights; no ROM assets are used.
