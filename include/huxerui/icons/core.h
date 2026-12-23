#pragma once

/// @file
/// @brief Core vector icon types, theme styling, VectorAsset conversion, and the declarative Icon View for HuxerUI.
///
/// Include <huxerui/icons.h> and link HuxerUI::Icons to access both core APIs and all Lucide icon identifiers.
/// Include <huxerui/icons/core.h> directly in headers that only require type declarations without pulling in
/// icon identifier declarations. No application installation hook or packaged resource bundle is required.

#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <string_view>

#include <huxerui/color.h>
#include <huxerui/resource.h>
#include <huxerui/theme.h>
#include <huxerui/vector.h>
#include <huxerui/view.h>

namespace huxerui::icons {

/// @brief Decoding and stroke configuration used when converting an IconData descriptor into a VectorAsset.
///
/// All geometry values use logical device-independent pixels (DIPs). When absolute_stroke_width is true,
/// stroke_width is scaled by (view_box_size / intrinsic_size) so visual stroke thickness remains constant
/// across icon sizes.
/// @code{.cpp}
/// using namespace huxerui::icons;
/// const VectorOptions options{
///     .intrinsic_size = 18.0F,
///     .stroke_width = 1.5F,
///     .absolute_stroke_width = true,
/// };
/// const huxerui::VectorAsset asset = ToVectorAsset(search, options);
/// @endcode
struct VectorOptions {
  /// Default logical drawing extent in DIPs; must be finite and strictly positive.
  float intrinsic_size = 24.0F;
  /// Stroke width in source icon units, or in logical DIPs when absolute_stroke_width is true; must be finite and non-negative.
  float stroke_width = 2.0F;
  /// Compensates stroke_width for intrinsic_size so optical stroke thickness stays uniform across sizes.
  bool absolute_stroke_width = false;
  /// Cap shape applied to open stroke endpoints.
  StrokeCap stroke_cap = StrokeCap::Round;
  /// Join shape applied where consecutive stroke segments meet.
  StrokeJoin stroke_join = StrokeJoin::Round;
  /// Base solid color recorded into the vector asset; Image::Tint() and themed controls override this color.
  Color base_color = Color::Black();

  bool operator==(const VectorOptions& other) const = default;
};

/// @brief Immutable descriptor for one built-in vector icon encoded as compact fixed-point bytecode.
///
/// Built-in icons are exposed as independent `extern const IconData` symbols across sharded translation units,
/// allowing link-time dead-stripping to discard unreferenced icons automatically. Converting an IconData to
/// VectorAsset decodes the bytecode on demand and reuses a process-wide thread-safe cache.
/// @code{.cpp}
/// using namespace huxerui;
/// namespace icons = huxerui::icons;
///
/// View button = IconButton(icons::search, "Search").OnClick([] {});
/// VectorAsset thin = icons::settings.WithStrokeWidth(1.5F);
/// @endcode
struct IconData final {
  /// Canonical kebab-case icon identifier, such as "arrow-left".
  std::string_view name{};
  /// Pointer to the static read-only micro-path bytecode buffer, or nullptr for an empty descriptor.
  const std::uint8_t* bytecode = nullptr;
  /// Length of the bytecode payload in bytes.
  std::uint16_t bytecode_size = 0;
  /// Square source coordinate box extent in icon units (24 for Lucide icons).
  std::uint16_t view_box_size = 24;
  /// Reserved bitfield for icon metadata flags.
  std::uint8_t flags = 0;

  /// @brief Checks whether this descriptor contains no drawable bytecode.
  /// @return True when bytecode is null or bytecode_size is zero, otherwise false.
  constexpr bool IsEmpty() const noexcept {
    return bytecode == nullptr || bytecode_size == 0;
  }

  /// @brief Decodes this icon into an immutable VectorAsset using the supplied options, reusing the internal cache.
  /// @param options Intrinsic size, stroke geometry, and base color applied during decoding.
  /// @return A cached or newly recorded VectorAsset representing this icon.
  /// @throws std::invalid_argument If the descriptor is empty, view_box_size is zero, or options contain invalid geometry.
  VectorAsset ToVectorAsset(const VectorOptions& options = {}) const;

  /// @brief Decodes this icon into a cached VectorAsset with a customized stroke width.
  /// @param stroke_width Finite non-negative stroke width in icon units (or visual DIPs if absolute_stroke_width is true).
  /// @param absolute_stroke_width When true, keeps optical stroke thickness constant relative to intrinsic size.
  /// @return A cached VectorAsset ready for Image, IconButton, Chip, Tabs, TextField, or PaintContext.
  /// @throws std::invalid_argument If this icon is empty or stroke_width is negative or non-finite.
  VectorAsset WithStrokeWidth(float stroke_width, bool absolute_stroke_width = false) const;

  /// @brief Implicitly converts this descriptor into a cached default VectorAsset.
  ///
  /// Enables passing any IconData directly to HuxerUI APIs accepting VectorAsset or ImageVariant,
  /// including IconButton, Chip, TabItem, SegmentedButtonItem, NavigationItem, TextField, ComboBox,
  /// TreeView, Image, VisualFill, and PaintContext::DrawImage().
  /// @return A cached VectorAsset decoded with default VectorOptions.
  /// @throws std::invalid_argument If this descriptor is empty or malformed.
  operator VectorAsset() const;

  constexpr bool operator==(const IconData& other) const noexcept {
    return bytecode == other.bytecode && bytecode_size == other.bytecode_size && view_box_size == other.view_box_size;
  }
};

/// @brief Converts an IconData descriptor into a cached VectorAsset.
/// @param icon Built-in or custom IconData descriptor to decode.
/// @param options Decoding and stroke customization options.
/// @return A cached or newly created VectorAsset.
/// @throws std::invalid_argument If icon is empty, view_box_size is zero, or options are invalid.
VectorAsset ToVectorAsset(const IconData& icon, const VectorOptions& options = {});

/// @brief Releases all decoded VectorAsset entries currently held in the internal thread-safe cache.
///
/// Existing VectorAsset values already returned to callers remain valid because VectorAsset shares
/// immutable storage by reference count.
void ClearAssetCache();

/// @brief Semantic logical icon sizes aligned with built-in HuxerUI component styles.
enum class IconSize : std::uint8_t {
  /// 14 DIP, suitable for badges and compact inline status markers.
  ExtraSmall,
  /// 16 DIP, matching ChipStyle and SegmentedButtonStyle icon_size.
  Small,
  /// 20 DIP default size, matching IconButtonStyle icon_size.
  Medium,
  /// 24 DIP, matching the native 24x24 design grid, section headers, and navigation items.
  Large,
  /// 32 DIP, suitable for empty states and prominent feature highlights.
  ExtraLarge,
};

/// @brief Semantic icon color roles resolved dynamically against the active ThemeSpec::colors.
enum class IconTone : std::uint8_t {
  /// Resolves to theme.colors.on_surface (default).
  Primary,
  /// Resolves to theme.colors.on_surface_variant.
  Secondary,
  /// Resolves to theme.colors.primary.
  Accent,
  /// Resolves to theme.colors.on_primary.
  OnAccent,
  /// Resolves to theme.colors.error.
  Error,
  /// Resolves to theme.colors.inverse_on_surface.
  Inverse,
};

/// @brief Environment-backed default appearance for Icon views.
///
/// Satisfies huxerui::EnvironmentValue so applications can override icon defaults globally through
/// ThemeDefinition::Set(IconStyle{...}) or locally through ProvideEnvironment(IconStyle{...}, subtree).
/// @code{.cpp}
/// using namespace huxerui;
/// ThemeDefinition theme = HuxerThemeDefinition();
/// theme.Set(icons::IconStyle{
///     .size = 18.0F,
///     .stroke_width = 1.75F,
///     .absolute_stroke_width = true,
/// });
/// @endcode
struct IconStyle {
  /// Explicit tint color; when absent, Icon resolves its tint from tone and the active ThemeSpec.
  std::optional<Color> color{};
  /// Semantic color role evaluated against ThemeSpec::colors when color is absent.
  IconTone tone = IconTone::Primary;
  /// Default square logical icon extent in DIPs; must be finite and positive.
  float size = 20.0F;
  /// Default stroke width for built-in vector icons; must be finite and non-negative.
  float stroke_width = 2.0F;
  /// When true, adjusts stroke width proportionally so optical thickness stays consistent across sizes.
  bool absolute_stroke_width = false;
  /// Stroke endpoint cap applied to built-in vector icons.
  StrokeCap stroke_cap = StrokeCap::Round;
  /// Stroke join style applied to built-in vector icons.
  StrokeJoin stroke_join = StrokeJoin::Round;

  /// @brief Returns the default IconStyle baseline used when no override is present in Environment.
  /// @return A default-initialized IconStyle (20 DIP, 2.0 stroke width, IconTone::Primary).
  static IconStyle Default();

  bool operator==(const IconStyle& other) const = default;
};

/// @brief Resolves an IconSize preset to its logical extent in DIPs.
/// @param size Semantic icon size preset.
/// @return Logical extent in DIPs (14, 16, 20, 24, or 32).
constexpr float ResolveIconSize(IconSize size) noexcept {
  switch (size) {
    case IconSize::ExtraSmall:
      return 14.0F;
    case IconSize::Small:
      return 16.0F;
    case IconSize::Medium:
      return 20.0F;
    case IconSize::Large:
      return 24.0F;
    case IconSize::ExtraLarge:
      return 32.0F;
  }
  return 20.0F;
}

/// @brief Resolves an IconTone role against a ThemeSpec color palette.
/// @param theme Active light or dark ThemeSpec supplying semantic colors.
/// @param tone Semantic icon color role to resolve.
/// @return Resolved Color from theme.colors.
Color ResolveIconTone(const ThemeSpec& theme, IconTone tone) noexcept;

namespace detail {
struct IconConfig;
} // namespace detail

/// @brief Declarative, theme-aware vector icon View.
///
/// Reads ThemeSpec and IconStyle from the active composition Environment, adapting automatically to
/// HuxerTheme, HuxerDarkTheme, MaterialTheme, and MaterialDarkTheme switches. Configure Icon-specific
/// fluent methods before calling View::With() or View::Key().
/// @code{.cpp}
/// using namespace huxerui;
/// namespace icons = huxerui::icons;
///
/// View banner = Row {
///     icons::Icon(icons::circle_x).Tone(icons::IconTone::Error).Size(icons::IconSize::Small),
///     Text("Network unreachable"),
/// }.With(Spacing(8.0F), CrossAlign(CrossAxisAlignment::Center));
/// @endcode
class Icon final : public View {
public:
  /// @brief Creates an Icon View from a built-in IconData descriptor.
  /// @param icon Read-only icon descriptor to decode and render during composition.
  explicit Icon(const IconData& icon);

  /// @brief Creates an Icon View wrapping an external HuxerUI ImageVariant.
  ///
  /// VectorAsset sources are tinted using the resolved Icon color; ImageResource sources are tinted
  /// when an explicit color, tone, or IconStyle::color override is active; raster sources are fitted
  /// into the configured square frame without tinting.
  /// @param image Packaged image resource, VectorAsset, ImageAsset, or Bitmap to display.
  explicit Icon(ImageVariant image);

  /// @brief Overrides both logical width and height of this Icon in DIPs.
  /// @param logical_size Finite positive square extent in DIPs.
  /// @return Updated Icon declaration for fluent chaining.
  /// @throws std::invalid_argument If logical_size is non-finite or not strictly positive.
  Icon Size(float logical_size) &&;

  /// @brief Overrides logical size using a semantic IconSize preset.
  /// @param preset Semantic icon size preset.
  /// @return Updated Icon declaration for fluent chaining.
  Icon Size(IconSize preset) &&;

  /// @brief Sets an explicit tint color, overriding any inherited or prior IconTone on this declaration.
  /// @param tint Explicit RGBA tint color applied to the icon.
  /// @return Updated Icon declaration for fluent chaining.
  Icon Color(huxerui::Color tint) &&;

  /// @brief Sets a theme-derived semantic color role, clearing any prior explicit Color() on this declaration.
  /// @param tone Semantic tone resolved against the active ThemeSpec during composition.
  /// @return Updated Icon declaration for fluent chaining.
  Icon Tone(IconTone tone) &&;

  /// @brief Overrides stroke width for built-in IconData vector rendering.
  /// @param width Finite non-negative stroke width in icon units (or visual DIPs if absolute stroke width is enabled).
  /// @return Updated Icon declaration for fluent chaining.
  /// @throws std::invalid_argument If width is negative or non-finite.
  Icon StrokeWidth(float width) &&;

  /// @brief Controls whether optical stroke thickness is compensated for the rendered icon size.
  /// @param enabled True to compensate stroke width by (view_box_size / size), false to scale stroke proportionally.
  /// @return Updated Icon declaration for fluent chaining.
  Icon AbsoluteStrokeWidth(bool enabled = true) &&;

  /// @brief Replaces the inherited Environment IconStyle for this single Icon declaration.
  /// @param style Complete IconStyle snapshot; individual fluent overrides on this Icon still take precedence.
  /// @return Updated Icon declaration for fluent chaining.
  Icon Style(IconStyle style) &&;

  /// @brief Publishes an accessible image label for assistive technologies.
  ///
  /// Icons without a semantic label remain purely decorative and do not add redundant accessibility announcements.
  /// @param label Literal text or localized StringResource describing the icon's meaning.
  /// @return Updated Icon declaration for fluent chaining.
  Icon SemanticLabel(StringVariant label) &&;

private:
  explicit Icon(std::shared_ptr<const detail::IconConfig> config);

  template <class Function> Icon Change(Function&& update);

  std::shared_ptr<const detail::IconConfig> config_;
};

} // namespace huxerui::icons
