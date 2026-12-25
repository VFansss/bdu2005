# Third-party licenses

One entry per upstream whose code or data is used or adapted here.

| Project | Author | License | Used for | Files |
| --- | --- | --- | --- | --- |
| [hell2k](https://github.com/VFansss/hell2k) | VFansss | AGPL-3.0-only, parts MIT | PSP runtime: system calls, graphics, audio | `src/third_party/hell2k` (submodule); `src/game/session.cpp` is adapted from its `src/host/main.cpp`; `patches/` changes some of its files; the Windows program is linked with its `memory_card_sync.cpp` (MIT); the Android app takes its Java files for disc images, Memory Card Sync (MIT) and access to the saves while building, and its launcher follows the structure of hell2k's, and the page's structure (`web/index.html`) and ZIP functions (`web/saves.js`) are adapted from its web portal, `web/storage.js` is adapted from its `web/scripts/storage.js` (MIT), and the published site includes its `portal.css` and `memory_card.js` (MIT); its `TouchOverlayView.java` is adapted in `android/app/src/main/java/org/bomb2k5/app/` |
| [SDL 3](https://github.com/libsdl-org/SDL) | Sam Lantinga and contributors | zlib | window, input, sound | downloaded by the build; `SDL3.dll` in the Windows package, `libSDL3.so` and its Java part in the Android one |
| [Vite](https://github.com/vitejs/vite) and [plugin-basic-ssl](https://github.com/vitejs/vite-plugin-basic-ssl) | VoidZero and contributors | MIT | tries the page while developing (`vite.config.mjs`, adapted from hell2k's) | installed by `npm ci`; not in the packages |
| [Gradle wrapper](https://github.com/gradle/gradle) | Gradle and contributors | Apache-2.0 | builds the Android app | `android/gradlew`, `android/gradlew.bat`, `android/gradle/wrapper/`; not in the packages |

hell2k brings more upstream code: PSPRecomp, psp-web-recomp and at3_standalone among others. Their notices are in `src/third_party/hell2k/THIRD_PARTY_LICENSES.md`, which must be shipped with every package that links the runtime.
