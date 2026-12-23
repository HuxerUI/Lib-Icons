# Lib-Icons

Lib-Icons is a C++20 standard vector icon library for [HuxerUI](https://github.com/HuxerUI/HuxerUI). It bundles the
[Lucide](https://lucide.dev) icon set (v1.91.0, 2,194 icons) as compact fixed-point vector bytecode with automatic
link-time dead-stripping, zero packaged resource overhead, theme-aware styling, and direct interoperability with
`huxerui::VectorAsset` and `huxerui::ImageVariant`. Applications link `HuxerUI::Icons` and use the
`huxerui::icons` namespace.

## Showcase

![The icon browser filters Lucide icons by folder, changes the size and stroke, and scrolls through the results in dark mode.](docs/showcase/icon-browser.webp)

Search for `folder` in the [icon browser](examples/preview), then adjust the size and stroke width.
Switch from **Accent** to **Primary** and toggle dark mode to see the same icons against a darker background.

## Integration

Use CMake 3.20 or later with an installed HuxerUI SDK (`find_package(HuxerUI CONFIG REQUIRED)`), or use `mcpp`
with C++23 modules. No application installation hook is required.

### CMake (Git tag)

Set `LIB_ICONS_TAG` to a published [Lib-Icons Git tag](https://github.com/HuxerUI/Lib-Icons/tags). Add this call
after creating your application target with `huxerui_add_app(...)`.

```cmake
huxerui_use_library(my_app
    TARGET HuxerUI::Icons
    URL "https://github.com/HuxerUI/Lib-Icons.git"
    TAG "${LIB_ICONS_TAG}"
)
```

### CMake (Git commit)

To pin a specific revision before or between tagged releases, pass the full 40-character commit SHA.

```cmake
huxerui_use_library(my_app
    TARGET HuxerUI::Icons
    URL "https://github.com/HuxerUI/Lib-Icons.git"
    COMMIT "<full-commit-sha>"
)
```

### mcpp (C++23 modules)

Declare the package dependency in `mcpp.toml`:

```toml
[dependencies]
huxerui.icons = "0.1.0"
```

Import the module alongside `huxerui`:

```cpp
import huxerui;
import huxerui.icons;
```

## Quick start

Include `<huxerui/icons.h>` to use both the declarative `Icon` view and any Lucide icon identifier directly in
built-in HuxerUI controls.

```cpp
#include <huxerui/huxerui.h>
#include <huxerui/icons.h>

using namespace huxerui;
namespace icons = huxerui::icons;

[[huxerui::composable]]
View Toolbar() {
    auto query = UseState(TextEditingValue{});

    return Row {
        icons::Icon(icons::sparkles)
            .Tone(icons::IconTone::Accent)
            .Size(icons::IconSize::Large),
        TextField(query)
            .Placeholder("Filter items")
            .LeadingIcon(icons::search)
            .OnChanged([query](const TextEditingValue& value) { query = value; }),
        IconButton(icons::settings.WithStrokeWidth(1.5F), "Settings")
            .OnClick([] {}),
        Chip(icons::check, "Active", true),
    }.With(Spacing(8.0F), CrossAlign(CrossAxisAlignment::Center));
}
```

### Theme styling

`Icon` reads `ThemeSpec` and `IconStyle` from the active composition `Environment`, adapting automatically to
`HuxerTheme`, `HuxerDarkTheme`, `MaterialTheme`, and `MaterialDarkTheme`. Override defaults globally or per subtree
through `ThemeDefinition::Set()` or `ProvideEnvironment()`:

```cpp
ThemeDefinition theme = HuxerThemeDefinition();
theme.Set(icons::IconStyle{
    .size = 18.0F,
    .stroke_width = 1.75F,
    .absolute_stroke_width = true,
});
```

### Optional runtime name lookup

Include `<huxerui/icons/registry.h>` only when icons must be resolved dynamically from strings (for example from
configuration files or an icon picker):

```cpp
#include <huxerui/icons/registry.h>

if (const huxerui::icons::IconData* icon = huxerui::icons::FindByName("arrow-left")) {
    return huxerui::icons::Icon(*icon).Size(huxerui::icons::IconSize::Medium);
}
```

## Headers and API overview

| Header | Contents |
| --- | --- |
| [`<huxerui/icons.h>`](include/huxerui/icons.h) | Umbrella header exposing core APIs and all Lucide icon declarations. |
| [`<huxerui/icons/core.h>`](include/huxerui/icons/core.h) | Core types only (`IconData`, `VectorOptions`, `IconStyle`, `IconSize`, `IconTone`, `Icon`, `ToVectorAsset()`, `ClearAssetCache()`). |
| [`<huxerui/icons/lucide.h>`](include/huxerui/icons/lucide.h) | Generated `extern const IconData` declarations for all 2,194 Lucide icons in `snake_case` (`delete_` and `import_` are suffixed to avoid C++ keyword collisions). |
| [`<huxerui/icons/registry.h>`](include/huxerui/icons/registry.h) | Opt-in runtime lookup (`FindByName()`, `AllIcons()`), isolated in its own translation unit. |

## Binary size and dead-stripping

Lib-Icons does not package 2,194 SVGs into HuxerUI's `resources.bin`, because resource bundles are merged in full
into every application package. Instead:

- Each icon is pre-encoded offline into a compact fixed-point bytecode stream (~89 B/icon average, 191 KiB total
  for the entire catalog) decoded by one shared decoder into cached `huxerui::VectorAsset` instances.
- Every icon is defined as an independent `extern const IconData` symbol split across 25 sharded translation units,
  with no global static registration table in the default link path.
- Under HuxerUI's release optimization flags (`/Gw /OPT:REF`, `-fdata-sections --gc-sections`, `-dead_strip`, and
  `wasm-ld` GC), unreferenced icons are discarded at link time. Only calling `FindByName()` or `AllIcons()` links
  the full catalog.

## Platform support

Lib-Icons is implemented entirely in standard C++20 on top of HuxerUI's cross-platform `VectorAsset`, `Image`,
`ThemeSpec`, and `Environment` APIs, with no platform-specific native dependencies.

| Platform | CMake (`HuxerUI::Icons`) | mcpp (`huxerui.icons`) | Automated tests |
| --- | --- | --- | --- |
| Windows | Supported | Supported | Contract, UI (`UiTest`), and dead-stripping size probe via `ctest` |
| Linux | Supported | Supported | Contract, UI (`UiTest`), and dead-stripping size probe via `ctest` |
| macOS | Supported | Supported | Contract, UI (`UiTest`), and dead-stripping size probe via `ctest` |
| Android | Supported | Supported | Cross-compiled native contract, UI (`UiTest`), and size probe binaries |
| iOS | Supported | Supported | Cross-compiled contract, UI (`UiTest`), and size probe targets |
| Web (Emscripten) | Supported | Supported | Compiled WASM contract, UI (`UiTest`), and size probe with Node.js and browser harnesses |

## Preview and tests

The [preview app](examples/preview) provides a virtualized browser for all 2,194 icons with real-time search,
clipboard copy of C++ identifiers, Flat and Material light/dark theme switching, and live size, stroke width,
absolute-stroke, and tone controls. Run it from the repository root on any platform supported by your SDK:

```sh
huxerui run windows
```

### Running the test suite

Build and execute the test suite on desktop hosts (Windows, Linux, macOS):

```sh
cmake -S . -B build/tests -G Ninja \
    -DHUXERUI_HOME=/path/to/huxerui-sdk \
    -DHUXERUI_ICONS_BUILD_TESTS=ON \
    -DCMAKE_BUILD_TYPE=Release
cmake --build build/tests
ctest --test-dir build/tests --output-on-failure
```

For Web (Emscripten), configure with the Emscripten CMake toolchain and run via Node.js (`ctest`) or open the
generated `web_tests.html` in a browser. For Android and iOS, configure with the respective NDK or iOS CMake
toolchain and `-DHUXERUI_ICONS_BUILD_TESTS=ON` to build the target-architecture test binaries.

### Updating upstream Lucide icons

```sh
python tools/generate_icons.py --lucide-dir /path/to/lucide --version <lucide-version>
```

## License

Lib-Icons is distributed under the [MIT License](LICENSE). Bundled Lucide icon data is governed by the ISC and
MIT licenses documented in [THIRD_PARTY_LICENSES.md](THIRD_PARTY_LICENSES.md).
