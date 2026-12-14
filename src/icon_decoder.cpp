#include <huxerui/icons/core.h>

#include <huxerui/paint.h>

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdint>
#include <mutex>
#include <numbers>
#include <stdexcept>
#include <unordered_map>

namespace huxerui::icons {
namespace {

constexpr float kFpInvScale = 1.0F / 256.0F;
constexpr float kRotInvScaleRad = (1.0F / 64.0F) * (std::numbers::pi_v<float> / 180.0F);
constexpr std::size_t kMaxCacheEntries = 4096;

enum Opcode : std::uint8_t {
  kOpMoveTo = 0x01,
  kOpLineTo = 0x02,
  kOpHLineTo = 0x03,
  kOpVLineTo = 0x04,
  kOpQuadTo = 0x05,
  kOpCubicTo = 0x06,
  kOpArcTo = 0x07,
  kOpClose = 0x08,
  kOpLine = 0x09,
  kOpRect = 0x0A,
  kOpRoundRect = 0x0B,
  kOpEllipticalRoundRect = 0x0C,
  kOpCircle = 0x0D,
  kOpFilledCircle = 0x0E,
  kOpEllipse = 0x0F,
};

struct ByteReader {
  const std::uint8_t* ptr = nullptr;
  const std::uint8_t* end = nullptr;

  bool Has(std::size_t count) const noexcept {
    return static_cast<std::size_t>(end - ptr) >= count;
  }

  std::uint8_t ReadU8() {
    if (!Has(1)) {
      throw std::invalid_argument("Truncated icon bytecode stream");
    }
    return *ptr++;
  }

  std::int16_t ReadI16() {
    if (!Has(2)) {
      throw std::invalid_argument("Truncated icon bytecode stream");
    }
    const std::uint16_t lo = ptr[0];
    const std::uint16_t hi = ptr[1];
    ptr += 2;
    return static_cast<std::int16_t>(lo | static_cast<std::uint16_t>(hi << 8U));
  }

  float ReadCoord() {
    return static_cast<float>(ReadI16()) * kFpInvScale;
  }
};

void AppendEllipse(Path& path, float cx, float cy, float rx, float ry) {
  if (rx <= 0.0F || ry <= 0.0F) {
    return;
  }
  path.MoveTo({cx + rx, cy})
      .ArcTo({rx, ry}, 0.0F, ArcSize::Small, ArcDirection::Clockwise, {cx - rx, cy})
      .ArcTo({rx, ry}, 0.0F, ArcSize::Small, ArcDirection::Clockwise, {cx + rx, cy})
      .Close();
}

void AppendRoundedRect(Path& path, float x, float y, float w, float h, float rx, float ry) {
  if (w <= 0.0F || h <= 0.0F) {
    return;
  }
  rx = std::clamp(rx, 0.0F, w * 0.5F);
  ry = std::clamp(ry, 0.0F, h * 0.5F);
  if (rx <= 0.0F || ry <= 0.0F) {
    path.MoveTo({x, y})
        .LineTo({x + w, y})
        .LineTo({x + w, y + h})
        .LineTo({x, y + h})
        .Close();
    return;
  }
  path.MoveTo({x + rx, y});
  if (w > 2.0F * rx) {
    path.LineTo({x + w - rx, y});
  }
  path.ArcTo({rx, ry}, 0.0F, ArcSize::Small, ArcDirection::Clockwise, {x + w, y + ry});
  if (h > 2.0F * ry) {
    path.LineTo({x + w, y + h - ry});
  }
  path.ArcTo({rx, ry}, 0.0F, ArcSize::Small, ArcDirection::Clockwise, {x + w - rx, y + h});
  if (w > 2.0F * rx) {
    path.LineTo({x + rx, y + h});
  }
  path.ArcTo({rx, ry}, 0.0F, ArcSize::Small, ArcDirection::Clockwise, {x, y + h - ry});
  if (h > 2.0F * ry) {
    path.LineTo({x, y + ry});
  }
  path.ArcTo({rx, ry}, 0.0F, ArcSize::Small, ArcDirection::Clockwise, {x + rx, y});
  path.Close();
}

struct CacheKey {
  const std::uint8_t* bytecode = nullptr;
  std::uint16_t bytecode_size = 0;
  std::uint16_t view_box_size = 24;
  std::uint32_t intrinsic_size_bits = 0;
  std::uint32_t stroke_width_bits = 0;
  std::uint32_t color_r_bits = 0;
  std::uint32_t color_g_bits = 0;
  std::uint32_t color_b_bits = 0;
  std::uint32_t color_a_bits = 0;
  std::uint8_t cap = 0;
  std::uint8_t join = 0;
  bool absolute_stroke = false;

  bool operator==(const CacheKey&) const = default;
};

struct CacheKeyHash {
  std::size_t operator()(const CacheKey& k) const noexcept {
    std::size_t h = std::hash<const void*>{}(k.bytecode);
    auto mix = [&](std::size_t v) {
      h ^= v + 0x9e3779b97f4a7c15ULL + (h << 6U) + (h >> 2U);
    };
    mix(static_cast<std::size_t>(k.bytecode_size) | (static_cast<std::size_t>(k.view_box_size) << 16U));
    mix(k.intrinsic_size_bits);
    mix(k.stroke_width_bits);
    mix(k.color_r_bits);
    mix(k.color_g_bits);
    mix(k.color_b_bits);
    mix(k.color_a_bits);
    mix(static_cast<std::size_t>(k.cap) | (static_cast<std::size_t>(k.join) << 8U) |
        (static_cast<std::size_t>(k.absolute_stroke) << 16U));
    return h;
  }
};

struct AssetCache {
  std::mutex mutex;
  std::unordered_map<CacheKey, VectorAsset, CacheKeyHash> entries;
};

AssetCache& SharedAssetCache() {
  static AssetCache cache;
  return cache;
}

VectorAsset DecodeIcon(const IconData& icon, const VectorOptions& options) {
  const float vb = static_cast<float>(icon.view_box_size);
  const float effective_stroke_width =
      options.absolute_stroke_width ? (options.stroke_width * (vb / options.intrinsic_size)) : options.stroke_width;

  return VectorAsset::Create(
      Rect{0.0F, 0.0F, vb, vb},
      Size{options.intrinsic_size, options.intrinsic_size},
      [&](VectorBuilder& builder) {
        Path stroke_path;
        Path fill_path;
        ByteReader reader{icon.bytecode, icon.bytecode + icon.bytecode_size};

        float cx = 0.0F;
        float cy = 0.0F;
        float sx = 0.0F;
        float sy = 0.0F;
        bool contour_open = false;

        const auto ensure_contour = [&]() {
          if (!contour_open) {
            stroke_path.MoveTo({cx, cy});
            sx = cx;
            sy = cy;
            contour_open = true;
          }
        };

        while (reader.Has(1)) {
          const std::uint8_t op = reader.ReadU8();
          switch (op) {
            case kOpMoveTo: {
              const float x = reader.ReadCoord();
              const float y = reader.ReadCoord();
              stroke_path.MoveTo({x, y});
              cx = sx = x;
              cy = sy = y;
              contour_open = true;
              break;
            }
            case kOpLineTo: {
              const float x = reader.ReadCoord();
              const float y = reader.ReadCoord();
              ensure_contour();
              stroke_path.LineTo({x, y});
              cx = x;
              cy = y;
              break;
            }
            case kOpHLineTo: {
              const float x = reader.ReadCoord();
              ensure_contour();
              stroke_path.LineTo({x, cy});
              cx = x;
              break;
            }
            case kOpVLineTo: {
              const float y = reader.ReadCoord();
              ensure_contour();
              stroke_path.LineTo({cx, y});
              cy = y;
              break;
            }
            case kOpQuadTo: {
              const float qx = reader.ReadCoord();
              const float qy = reader.ReadCoord();
              const float x = reader.ReadCoord();
              const float y = reader.ReadCoord();
              ensure_contour();
              stroke_path.QuadraticTo({qx, qy}, {x, y});
              cx = x;
              cy = y;
              break;
            }
            case kOpCubicTo: {
              const float c1x = reader.ReadCoord();
              const float c1y = reader.ReadCoord();
              const float c2x = reader.ReadCoord();
              const float c2y = reader.ReadCoord();
              const float x = reader.ReadCoord();
              const float y = reader.ReadCoord();
              ensure_contour();
              stroke_path.CubicTo({c1x, c1y}, {c2x, c2y}, {x, y});
              cx = x;
              cy = y;
              break;
            }
            case kOpArcTo: {
              const float rx = reader.ReadCoord();
              const float ry = reader.ReadCoord();
              const float rot_rad = static_cast<float>(reader.ReadI16()) * kRotInvScaleRad;
              const std::uint8_t flags = reader.ReadU8();
              const float x = reader.ReadCoord();
              const float y = reader.ReadCoord();
              const ArcSize arc_size = (flags & 1U) != 0U ? ArcSize::Large : ArcSize::Small;
              const ArcDirection arc_dir = (flags & 2U) != 0U ? ArcDirection::Clockwise : ArcDirection::CounterClockwise;
              ensure_contour();
              stroke_path.ArcTo({rx, ry}, rot_rad, arc_size, arc_dir, {x, y});
              cx = x;
              cy = y;
              break;
            }
            case kOpClose: {
              if (contour_open) {
                stroke_path.Close();
                contour_open = false;
              }
              cx = sx;
              cy = sy;
              break;
            }
            case kOpLine: {
              const float x1 = reader.ReadCoord();
              const float y1 = reader.ReadCoord();
              const float x2 = reader.ReadCoord();
              const float y2 = reader.ReadCoord();
              stroke_path.MoveTo({x1, y1}).LineTo({x2, y2});
              sx = x1;
              sy = y1;
              cx = x2;
              cy = y2;
              contour_open = true;
              break;
            }
            case kOpRect: {
              const float x = reader.ReadCoord();
              const float y = reader.ReadCoord();
              const float w = reader.ReadCoord();
              const float h = reader.ReadCoord();
              AppendRoundedRect(stroke_path, x, y, w, h, 0.0F, 0.0F);
              cx = sx = x;
              cy = sy = y;
              contour_open = false;
              break;
            }
            case kOpRoundRect: {
              const float x = reader.ReadCoord();
              const float y = reader.ReadCoord();
              const float w = reader.ReadCoord();
              const float h = reader.ReadCoord();
              const float r = reader.ReadCoord();
              AppendRoundedRect(stroke_path, x, y, w, h, r, r);
              cx = sx = x;
              cy = sy = y;
              contour_open = false;
              break;
            }
            case kOpEllipticalRoundRect: {
              const float x = reader.ReadCoord();
              const float y = reader.ReadCoord();
              const float w = reader.ReadCoord();
              const float h = reader.ReadCoord();
              const float rx = reader.ReadCoord();
              const float ry = reader.ReadCoord();
              AppendRoundedRect(stroke_path, x, y, w, h, rx, ry);
              cx = sx = x;
              cy = sy = y;
              contour_open = false;
              break;
            }
            case kOpCircle: {
              const float px = reader.ReadCoord();
              const float py = reader.ReadCoord();
              const float r = reader.ReadCoord();
              AppendEllipse(stroke_path, px, py, r, r);
              cx = sx = px + r;
              cy = sy = py;
              contour_open = false;
              break;
            }
            case kOpFilledCircle: {
              const float px = reader.ReadCoord();
              const float py = reader.ReadCoord();
              const float r = reader.ReadCoord();
              AppendEllipse(fill_path, px, py, r, r);
              AppendEllipse(stroke_path, px, py, r, r);
              cx = sx = px + r;
              cy = sy = py;
              contour_open = false;
              break;
            }
            case kOpEllipse: {
              const float px = reader.ReadCoord();
              const float py = reader.ReadCoord();
              const float rx = reader.ReadCoord();
              const float ry = reader.ReadCoord();
              AppendEllipse(stroke_path, px, py, rx, ry);
              cx = sx = px + rx;
              cy = sy = py;
              contour_open = false;
              break;
            }
            default:
              throw std::invalid_argument("Unknown icon bytecode opcode");
          }
        }

        if (!fill_path.IsEmpty()) {
          builder.FillPath(std::move(fill_path), Brush(options.base_color));
        }
        if (!stroke_path.IsEmpty()) {
          builder.StrokePath(
              std::move(stroke_path),
              Brush(options.base_color),
              StrokeStyle{
                  .width = effective_stroke_width,
                  .cap = options.stroke_cap,
                  .join = options.stroke_join,
              });
        }
      });
}

} // namespace

VectorAsset IconData::ToVectorAsset(const VectorOptions& options) const {
  if (IsEmpty()) {
    throw std::invalid_argument("Cannot decode an empty IconData");
  }
  if (view_box_size == 0) {
    throw std::invalid_argument("IconData view_box_size must be positive");
  }
  if (!std::isfinite(options.intrinsic_size) || options.intrinsic_size <= 0.0F) {
    throw std::invalid_argument("VectorOptions::intrinsic_size must be finite and positive");
  }
  if (!std::isfinite(options.stroke_width) || options.stroke_width < 0.0F) {
    throw std::invalid_argument("VectorOptions::stroke_width must be finite and non-negative");
  }

  const CacheKey key{
      .bytecode = bytecode,
      .bytecode_size = bytecode_size,
      .view_box_size = view_box_size,
      .intrinsic_size_bits = std::bit_cast<std::uint32_t>(options.intrinsic_size),
      .stroke_width_bits = std::bit_cast<std::uint32_t>(options.stroke_width),
      .color_r_bits = std::bit_cast<std::uint32_t>(options.base_color.red),
      .color_g_bits = std::bit_cast<std::uint32_t>(options.base_color.green),
      .color_b_bits = std::bit_cast<std::uint32_t>(options.base_color.blue),
      .color_a_bits = std::bit_cast<std::uint32_t>(options.base_color.alpha),
      .cap = static_cast<std::uint8_t>(options.stroke_cap),
      .join = static_cast<std::uint8_t>(options.stroke_join),
      .absolute_stroke = options.absolute_stroke_width,
  };

  auto& cache = SharedAssetCache();
  {
    std::lock_guard<std::mutex> lock(cache.mutex);
    if (const auto it = cache.entries.find(key); it != cache.entries.end()) {
      return it->second;
    }
  }

  VectorAsset decoded = DecodeIcon(*this, options);

  {
    std::lock_guard<std::mutex> lock(cache.mutex);
    if (cache.entries.size() >= kMaxCacheEntries) {
      cache.entries.clear();
    }
    const auto [it, _inserted] = cache.entries.emplace(key, decoded);
    return it->second;
  }
}

VectorAsset IconData::WithStrokeWidth(float stroke_width, bool absolute_stroke_width) const {
  return ToVectorAsset(VectorOptions{
      .stroke_width = stroke_width,
      .absolute_stroke_width = absolute_stroke_width,
  });
}

IconData::operator VectorAsset() const {
  return ToVectorAsset();
}

VectorAsset ToVectorAsset(const IconData& icon, const VectorOptions& options) {
  return icon.ToVectorAsset(options);
}

void ClearAssetCache() {
  auto& cache = SharedAssetCache();
  std::lock_guard<std::mutex> lock(cache.mutex);
  cache.entries.clear();
}

} // namespace huxerui::icons
