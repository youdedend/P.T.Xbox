# Xbox UI previews

`gate1-*` are the Gate 1 dashboard tile and splash-art sheets. `gate2-*` are four 1920x1080
layout previews for the Xbox bootstrap home screen, storage browser, settings, and diagnostics.
Gate 2 images are documentation renders using the packaged fonts, backdrop, prompt sprites, and
layout from `src/main.cpp`; they are **not captures from a running Xbox console**. Values shown in
diagnostics and storage examples are representative only.

Regenerate the committed assets and all preview sheets from the repository root:

```sh
python3 -m pip install -r tools/ci/requirements-uwp-assets.txt
python3 tools/ci/make_uwp_assets.py --previews
```
