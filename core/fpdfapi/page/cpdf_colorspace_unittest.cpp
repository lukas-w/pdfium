// Copyright 2021 The PDFium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "core/fpdfapi/page/cpdf_colorspace.h"

#include <stddef.h>
#include <stdint.h>

#include <algorithm>
#include <array>
#include <optional>
#include <set>

#include "core/fpdfapi/parser/cpdf_array.h"
#include "core/fpdfapi/parser/cpdf_dictionary.h"
#include "core/fpdfapi/parser/cpdf_name.h"
#include "core/fpdfapi/parser/cpdf_number.h"
#include "core/fpdfapi/parser/cpdf_object.h"
#include "core/fxcrt/retain_ptr.h"
#include "core/fxge/dib/fx_dib.h"
#include "testing/gmock/include/gmock/gmock.h"
#include "testing/gtest/include/gtest/gtest.h"

using ::testing::ElementsAre;

TEST(CPDFCalGrayTest, TranslateImageLine) {
  RetainPtr<CPDF_ColorSpace> pCal = CPDF_ColorSpace::AllocateColorSpace("CalG");
  ASSERT_TRUE(pCal);

  const uint8_t kSrc[12] = {255, 0, 0, 0, 255, 0, 0, 0, 255, 128, 128, 128};
  uint8_t dst[12];
  std::ranges::fill(dst, 0xbd);
  // Transparency masks are only used with CMYK colorspaces, not CalGray.
  pCal->TranslateImageLine(dst, kSrc, 4, /*is_transparency_mask=*/false);
  EXPECT_THAT(dst, ElementsAre(255, 255, 255, 0, 0, 0, 0, 0, 0, 0, 0, 0));
}

TEST(CPDFCalRGBTest, TranslateImageLine) {
  RetainPtr<CPDF_ColorSpace> pCal = CPDF_ColorSpace::AllocateColorSpace("CalR");
  ASSERT_TRUE(pCal);

  const uint8_t kSrc[12] = {255, 0, 0, 0, 255, 0, 0, 0, 255, 128, 128, 128};
  uint8_t dst[12];
  std::ranges::fill(dst, 0xbd);
  // Transparency masks are only used with CMYK colorspaces, not CalRGB.
  pCal->TranslateImageLine(dst, kSrc, 4, /*is_transparency_mask=*/false);
  EXPECT_THAT(dst, ElementsAre(0, 0, 255, 0, 255, 0, 255, 0, 0, 128, 128, 128));
}

TEST(CPDFCalRGBTest, GetRGBNaN) {
  auto cs_array = pdfium::MakeRetain<CPDF_Array>();
  cs_array->AppendNew<CPDF_Name>("CalRGB");
  auto dict = cs_array->AppendNew<CPDF_Dictionary>();
  auto white_point = dict->SetNewFor<CPDF_Array>("WhitePoint");
  // Large values overflow Matrix_3by3::Inverse() to NaN.
  white_point->AppendNew<CPDF_Number>(1e20f);
  white_point->AppendNew<CPDF_Number>(1.0f);
  white_point->AppendNew<CPDF_Number>(1e20f);

  std::set<const CPDF_Object*> visited;
  RetainPtr<CPDF_ColorSpace> cs =
      CPDF_ColorSpace::Load(nullptr, cs_array.Get(), &visited);
  ASSERT_TRUE(cs);

  static constexpr std::array<float, 3> kInput = {0.5f, 0.5f, 0.5f};
  std::optional<FX_RGB_STRUCT<float>> maybe_rgb = cs->GetRGB(kInput);
  ASSERT_TRUE(maybe_rgb.has_value());
  EXPECT_FLOAT_EQ(0.0f, maybe_rgb.value().red);
  EXPECT_FLOAT_EQ(0.0f, maybe_rgb.value().green);
  EXPECT_FLOAT_EQ(0.0f, maybe_rgb.value().blue);
}
