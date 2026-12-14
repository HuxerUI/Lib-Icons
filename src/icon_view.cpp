#include <huxerui/icons/core.h>

#include <huxerui/environment.h>
#include <huxerui/modifier.h>
#include <huxerui/semantics.h>

#include <cmath>
#include <stdexcept>
#include <utility>
#include <variant>

namespace huxerui::icons {
namespace detail {

struct IconConfig {
  std::variant<IconData, ImageVariant> source;
  std::optional<IconStyle> style_override{};
  std::optional<float> size_override{};
  std::optional<Color> color_override{};
  std::optional<IconTone> tone_override{};
  std::optional<float> stroke_width_override{};
  std::optional<bool> absolute_stroke_width_override{};
  std::optional<StringVariant> semantic_label{};
};

namespace {

[[huxerui::composable]] View BuildIconView(std::shared_ptr<const IconConfig> config) {
  const auto& theme = UseTheme();
  const IconStyle base_style = config->style_override ? *config->style_override : UseEnvironment<IconStyle>();

  const float size = config->size_override ? *config->size_override : base_style.size;
  if (!std::isfinite(size) || size <= 0.0F) {
    throw std::invalid_argument("Icon size must be finite and positive");
  }

  const float stroke_width =
      config->stroke_width_override ? *config->stroke_width_override : base_style.stroke_width;
  const bool absolute_stroke = config->absolute_stroke_width_override ? *config->absolute_stroke_width_override
                                                                      : base_style.absolute_stroke_width;

  const auto resolve_tint = [&]() -> Color {
    if (config->color_override) {
      return *config->color_override;
    }
    if (config->tone_override) {
      return ResolveIconTone(theme, *config->tone_override);
    }
    if (base_style.color) {
      return *base_style.color;
    }
    return ResolveIconTone(theme, base_style.tone);
  };

  Image image = std::visit(
      [&](const auto& src) -> Image {
        using SourceT = std::decay_t<decltype(src)>;
        if constexpr (std::is_same_v<SourceT, IconData>) {
          const VectorAsset asset = src.ToVectorAsset(VectorOptions{
              .intrinsic_size = size,
              .stroke_width = stroke_width,
              .absolute_stroke_width = absolute_stroke,
              .stroke_cap = base_style.stroke_cap,
              .stroke_join = base_style.stroke_join,
          });
          return Image(asset).Fit(ImageFit::Contain).Tint(resolve_tint());
        } else {
          Image img(src);
          img = std::move(img).Fit(ImageFit::Contain);
          const bool supports_tint =
              std::holds_alternative<VectorAsset>(src) || std::holds_alternative<ImageResource>(src);
          const bool has_explicit_tint =
              config->color_override.has_value() || config->tone_override.has_value() || base_style.color.has_value();
          if (supports_tint && (std::holds_alternative<VectorAsset>(src) || has_explicit_tint)) {
            img = std::move(img).Tint(resolve_tint());
          }
          return img;
        }
      },
      config->source);

  const Frame frame{.width = size, .height = size};
  if (config->semantic_label) {
    return std::move(image).With(frame, Semantics{.role = SemanticRole::Image, .label = *config->semantic_label});
  }
  return std::move(image).With(frame);
}

} // namespace
} // namespace detail

IconStyle IconStyle::Default() {
  return {};
}

Color ResolveIconTone(const ThemeSpec& theme, IconTone tone) noexcept {
  switch (tone) {
    case IconTone::Primary:
      return theme.colors.on_surface;
    case IconTone::Secondary:
      return theme.colors.on_surface_variant;
    case IconTone::Accent:
      return theme.colors.primary;
    case IconTone::OnAccent:
      return theme.colors.on_primary;
    case IconTone::Error:
      return theme.colors.error;
    case IconTone::Inverse:
      return theme.colors.inverse_on_surface;
  }
  return theme.colors.on_surface;
}

Icon::Icon(std::shared_ptr<const detail::IconConfig> config)
    : View(detail::BuildIconView(config)), config_(std::move(config)) {}

Icon::Icon(const IconData& icon)
    : Icon(std::make_shared<const detail::IconConfig>(detail::IconConfig{.source = icon})) {}

Icon::Icon(ImageVariant image)
    : Icon(std::make_shared<const detail::IconConfig>(detail::IconConfig{.source = std::move(image)})) {}

template <class Function> Icon Icon::Change(Function&& update) {
  auto next = std::make_shared<detail::IconConfig>(*config_);
  update(*next);
  config_ = next;
  View::operator=(detail::BuildIconView(next));
  return std::move(*this);
}

Icon Icon::Size(float logical_size) && {
  if (!std::isfinite(logical_size) || logical_size <= 0.0F) {
    throw std::invalid_argument("Icon::Size() requires a finite positive value");
  }
  return Change([&](detail::IconConfig& cfg) { cfg.size_override = logical_size; });
}

Icon Icon::Size(IconSize preset) && {
  return std::move(*this).Size(ResolveIconSize(preset));
}

Icon Icon::Color(huxerui::Color tint) && {
  return Change([&](detail::IconConfig& cfg) {
    cfg.color_override = tint;
    cfg.tone_override.reset();
  });
}

Icon Icon::Tone(IconTone tone) && {
  return Change([&](detail::IconConfig& cfg) {
    cfg.tone_override = tone;
    cfg.color_override.reset();
  });
}

Icon Icon::StrokeWidth(float width) && {
  if (!std::isfinite(width) || width < 0.0F) {
    throw std::invalid_argument("Icon::StrokeWidth() requires a finite non-negative value");
  }
  return Change([&](detail::IconConfig& cfg) { cfg.stroke_width_override = width; });
}

Icon Icon::AbsoluteStrokeWidth(bool enabled) && {
  return Change([&](detail::IconConfig& cfg) { cfg.absolute_stroke_width_override = enabled; });
}

Icon Icon::Style(IconStyle style) && {
  return Change([&](detail::IconConfig& cfg) { cfg.style_override = std::move(style); });
}

Icon Icon::SemanticLabel(StringVariant label) && {
  return Change([&](detail::IconConfig& cfg) { cfg.semantic_label = std::move(label); });
}

} // namespace huxerui::icons
