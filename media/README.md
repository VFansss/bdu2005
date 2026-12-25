# Media

| File | Content |
| --- | --- |
| [`banner.svg`](banner.svg) | `1280×440` `README.md` header banner styled after the laboratory theme in [DESIGN.md](../DESIGN.md) |
| [`logo.svg`](logo.svg) | Master logo (`BDU`). Copied as `icon.svg` when staging the web page, and used to generate the Windows icon (`packaging/windows/bomb2k5.ico`) and Android drawables (`android/app/src/main/res/drawable/logo.xml`, `ic_bomb.xml`, `ic_bomb_plain.xml`) |
| [`social-preview.svg`](social-preview.svg) → [`social-preview.png`](social-preview.png) | `1280×640` GitHub social preview (upload `social-preview.png` in **Settings → General → Social preview**) |
| [`screenshots/`](screenshots) | Six 480 x 272 PNG pictures of `bomb2k5` running with a user-supplied copy of *Smart Bomb* (`ULUS-10016`), shown in the `README.md`: main menu, options, gears, mirrors, circuit, marbles |
| [`minigames/`](minigames) | One picture for each of the 16 minigames, same size and origin, shown in [COMPATIBILITY.md](../docs/COMPATIBILITY.md) and [TOUCH.md](../docs/TOUCH.md) |

To regenerate the Windows and Android icons after editing `logo.svg`:

```
py build.py project icons
```

To regenerate `social-preview.png` after editing `social-preview.svg`, render it at `1280×640` with a headless Chromium-based browser (Microsoft Edge or Chromium):

```powershell
$edge = "C:\Program Files (x86)\Microsoft\Edge\Application\msedge.exe"
Start-Process -FilePath $edge -ArgumentList `
  "--headless=new","--disable-gpu","--no-first-run",`
  "--force-device-scale-factor=1","--hide-scrollbars",`
  "--window-size=1280,640",`
  "--screenshot=social-preview.png","social-preview.svg" -Wait
```

Screenshots were taken in the Windows version with software drawing, seed 1234 and the simulated clock, through `--remote` (see [BUILDING.md](../BUILDING.md)).
