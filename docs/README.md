# Stratium Engine documentation

**Language:** English · [Türkçe](tr/README.md)

English is the primary documentation language. Turkish guides are collected in [`tr/`](tr/README.md). Alpha is used as a Lua-first Runtime/Framework: projects provide `main.lua` and are started by `StratiumEngine.Runtime.exe`, not through the Editor UI.

## Runtime/Framework guides

- [Lua Runtime/Framework guide](LUA_GUIDE.md): `main.lua` lifecycle, `stratium.*` modules, quotas, and diagnostics.
- [Building and testing](BUILDING.md): Windows setup, Runtime sample launch, CMake/Ninja presets, and tests.
- [Learning and C++ API guide](USER_GUIDE.md): module architecture, Core concepts, and optional low-level API examples.
- [Asset formats](ASSET_FORMATS.md): CPU OBJ/MTL import boundaries and image decoding coverage.
- [Roadmap](ROADMAP.md): completed foundations and planned work.
- [Contributing](CONTRIBUTING.md): project scope, standards, and contribution workflow.

## Editor (Beta / separate branch)

- [Editor guide](EDITOR_GUIDE.md): historical project hub, scene workflow, and panels; Editor source is preserved on `editor-dev`, frozen until Beta, and not part of `main`.
- [Editor integration and current status](EDITOR_PREPARATION.md): architecture, ownership, and scene-format contracts.

## Project references

- [Bilingual development history](DEVELOPMENT_HISTORY.md): implementation milestones and current project direction.
- [Third-party notices](THIRD_PARTY_NOTICES.md): notices for bundled dependencies and imported content.

Read the [contribution guide](CONTRIBUTING.md) before submitting work, and the [build guide](BUILDING.md) to set up a Windows development environment.
