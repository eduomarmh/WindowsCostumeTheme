# Project rules

## Code

- C++20 and the Windows SDK only. A new dependency needs a reason that is written down in the pull request.
- One responsibility per class. Files in `core` and `render` must not depend on `app`, `desktop` or `ui`.
- Every handle and COM object has an owner that releases it: `ComPtr`, `UniqueHandle` or a destructor.
- Comments explain why something is done. What it does should be clear from the names.
- The build stays free of warnings with `/W4`.

## Performance

- Nothing runs while the wallpaper is not visible. Prefer an event to a timer and a timer to polling.
- No allocations on the path of a normal frame.
- Text and shapes are baked once and reused until they change.

## Security

- The program never asks for administrator rights and never opens a network connection. Links are handed
  to the default browser, and only after a click.
- Libraries are loaded from the system directory only.
- Everything read from disk is validated before use.

## Interface

- Every visible string exists in English and in Arabic. Arabic text is formal and written without diacritics.
- Icons are drawn as vectors. Emoji are not used.
