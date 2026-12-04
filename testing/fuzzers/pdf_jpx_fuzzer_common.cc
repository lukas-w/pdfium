// Copyright 2026 The PDFium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "testing/fuzzers/pdf_jpx_fuzzer_common.h"

#include <stddef.h>
#include <stdint.h>

#include <memory>

#include "core/fpdfapi/page/cpdf_colorspace.h"
#include "core/fpdfapi/page/jpx_decode_conversion.h"
#include "core/fxcrt/fx_safe_types.h"
#include "core/fxcrt/retain_ptr.h"
#include "core/fxge/dib/cfx_dibitmap.h"
#include "core/fxge/dib/fx_dib.h"

namespace {

bool CheckImageSize(const CJPX_Decoder::JpxImageInfo& image_info,
                    uint8_t resolution_levels_to_skip) {
  static constexpr uint32_t kMaxDimension = 4096;
  static constexpr uint32_t kMaxChannels = 16;
  static constexpr size_t kMaxOpenJpegMemBytes = 64 * 1024 * 1024;  // 64 MiB.

  if (image_info.channels > kMaxChannels || resolution_levels_to_skip >= 32) {
    return false;
  }

  // `image_info.width` and `image_info.height` are already scaled down by
  // `resolution_levels_to_skip`, whereas OpenJPEG allocates tile structures for
  // all resolution levels up to full resolution.
  const uint32_t scale = 1u << resolution_levels_to_skip;
  FX_SAFE_UINT32 full_width = image_info.width;
  full_width *= scale;
  FX_SAFE_UINT32 full_height = image_info.height;
  full_height *= scale;
  if (!full_width.IsValid() || !full_height.IsValid() ||
      full_width.ValueOrDie() > kMaxDimension ||
      full_height.ValueOrDie() > kMaxDimension) {
    return false;
  }

  // OpenJPEG stores each sample as a 32-bit int.
  FX_SAFE_SIZE_T mem = full_width;
  mem *= full_height;
  mem *= image_info.channels;
  mem *= sizeof(int32_t);
  return mem.IsValid() && mem.ValueOrDie() <= kMaxOpenJpegMemBytes;
}

}  // namespace

void DecodeJpxForFuzzing(pdfium::span<const uint8_t> data,
                         CJPX_Decoder::ColorSpaceOption color_space_option,
                         uint8_t resolution_levels_to_skip,
                         bool strict_mode) {
  // Limit raw input size to prevent fuzzer timeouts on huge inputs.
  static constexpr size_t kMaxDataSize = 1024 * 1024;  // 1 MiB.
  if (data.size() > kMaxDataSize) {
    return;
  }

  std::unique_ptr<CJPX_Decoder> decoder = CJPX_Decoder::Create(
      data, color_space_option, resolution_levels_to_skip, strict_mode);
  if (!decoder) {
    return;
  }

  // A call to StartDecode() could be too expensive if image size is very big,
  // so check size before calling StartDecode().
  CJPX_Decoder::JpxImageInfo image_info = decoder->GetInfo();
  if (!CheckImageSize(image_info, resolution_levels_to_skip)) {
    return;
  }

  if (!decoder->StartDecode()) {
    return;
  }

  // StartDecode() could change image size, so check again.
  image_info = decoder->GetInfo();
  if (!CheckImageSize(image_info, resolution_levels_to_skip)) {
    return;
  }

  // TODO(thestig): Add colorspace support.
  RetainPtr<CPDF_ColorSpace> color_space;
  auto maybe_conversion =
      JpxDecodeConversion::Create(image_info, color_space.Get());
  if (!maybe_conversion.has_value()) {
    return;
  }

  const auto& conversion = maybe_conversion.value();
  int components = conversion.jpx_components_count().value_or(0);
  if (components <= 0) {
    return;
  }

  image_info.width = conversion.width();

  auto bitmap = pdfium::MakeRetain<CFX_DIBitmap>();
  if (!bitmap->Create(image_info.width, image_info.height,
                      conversion.format())) {
    return;
  }

  decoder->Decode(bitmap->GetWritableBuffer(), bitmap->GetPitch(),
                  conversion.swap_rgb(), components);
}
