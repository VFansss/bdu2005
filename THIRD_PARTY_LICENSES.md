# Third-party licenses

One entry per upstream whose code or data is used or adapted here.

| Project | Author | License | Used for | Files |
| --- | --- | --- | --- | --- |
| [hell2k](https://github.com/VFansss/hell2k) | VFansss | AGPL-3.0-only, parts MIT | PSP runtime: system calls, graphics, audio | `src/third_party/hell2k` (submodule); `src/headless/main.cpp` is adapted from its `src/host/main.cpp` |

hell2k brings more upstream code: PSPRecomp, psp-web-recomp and at3_standalone among others. Their notices are in `src/third_party/hell2k/THIRD_PARTY_LICENSES.md`, which must be shipped with every package that links the runtime.
