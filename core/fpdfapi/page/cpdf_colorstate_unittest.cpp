// Copyright 2026 The PDFium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "core/fpdfapi/page/cpdf_colorstate.h"

#include "core/fpdfapi/page/cpdf_color.h"
#include "core/fpdfapi/page/cpdf_colorspace.h"
#include "core/fpdfapi/page/cpdf_docpagedata.h"
#include "core/fpdfapi/page/test_with_page_module.h"
#include "core/fpdfapi/parser/cpdf_array.h"
#include "core/fpdfapi/parser/cpdf_name.h"
#include "core/fpdfapi/parser/cpdf_test_document.h"
#include "core/fxcrt/retain_ptr.h"
#include "core/fxge/dib/fx_dib.h"
#include "testing/gtest/include/gtest/gtest.h"

namespace {

constexpr FX_COLORREF kBlack = FXSYS_BGR(0, 0, 0);
constexpr FX_COLORREF kRed = FXSYS_BGR(0, 0, 255);
constexpr FX_COLORREF kGreen = FXSYS_BGR(0, 255, 0);

// DeviceCMYK "0 0 0 1".
constexpr FX_COLORREF kCmykBlack = FXSYS_BGR(32, 31, 35);
constexpr FX_COLORREF kNoColor = 0xFFFFFFFF;

}  // namespace

class CPDFColorStateTest : public TestWithPageModule {
 protected:
  void SetUp() override {
    TestWithPageModule::SetUp();
    color_state_.Emplace();
    RetainPtr<CPDF_ColorSpace> device_rgb =
        CPDF_ColorSpace::GetStockCS(CPDF_ColorSpace::Family::kDeviceRGB);
    color_state_.SetFillColor(device_rgb, {1.0f, 0.0f, 0.0f});
    color_state_.SetStrokeColor(device_rgb, {0.0f, 1.0f, 0.0f});
    ASSERT_EQ(kRed, color_state_.GetFillColorRef());
    ASSERT_EQ(kGreen, color_state_.GetStrokeColorRef());
  }

  CPDF_ColorState color_state_;
};

TEST_F(CPDFColorStateTest, CopyFillColorFrom) {
  CPDF_ColorState other;
  other.Emplace();
  other.SetFillColorSpace(
      CPDF_ColorSpace::GetStockCS(CPDF_ColorSpace::Family::kDeviceCMYK));
  other.SetStrokeColorSpace(
      CPDF_ColorSpace::GetStockCS(CPDF_ColorSpace::Family::kDeviceGray));

  color_state_.CopyFillColorFrom(other);
  EXPECT_EQ(4u, color_state_.GetFillColor()->ComponentCount());
  EXPECT_EQ(kCmykBlack, color_state_.GetFillColorRef());
  EXPECT_EQ(3u, color_state_.GetStrokeColor()->ComponentCount());
  EXPECT_EQ(kGreen, color_state_.GetStrokeColorRef());

  other.SetFillColor(
      CPDF_ColorSpace::GetStockCS(CPDF_ColorSpace::Family::kDeviceRGB),
      {1.0f, 0.0f, 0.0f});
  EXPECT_EQ(4u, color_state_.GetFillColor()->ComponentCount());
  EXPECT_EQ(kCmykBlack, color_state_.GetFillColorRef());
}

TEST_F(CPDFColorStateTest, CopyStrokeColorFrom) {
  CPDF_ColorState other;
  other.Emplace();
  other.SetFillColorSpace(
      CPDF_ColorSpace::GetStockCS(CPDF_ColorSpace::Family::kDeviceGray));
  other.SetStrokeColorSpace(
      CPDF_ColorSpace::GetStockCS(CPDF_ColorSpace::Family::kDeviceCMYK));

  color_state_.CopyStrokeColorFrom(other);
  EXPECT_EQ(4u, color_state_.GetStrokeColor()->ComponentCount());
  EXPECT_EQ(kCmykBlack, color_state_.GetStrokeColorRef());
  EXPECT_EQ(3u, color_state_.GetFillColor()->ComponentCount());
  EXPECT_EQ(kRed, color_state_.GetFillColorRef());

  other.SetStrokeColor(
      CPDF_ColorSpace::GetStockCS(CPDF_ColorSpace::Family::kDeviceRGB),
      {1.0f, 0.0f, 0.0f});
  EXPECT_EQ(4u, color_state_.GetStrokeColor()->ComponentCount());
  EXPECT_EQ(kCmykBlack, color_state_.GetStrokeColorRef());
}

TEST_F(CPDFColorStateTest, SetFillColorSpaceResetsFillColor) {
  // Applies even when the color space does not change.
  color_state_.SetFillColorSpace(
      CPDF_ColorSpace::GetStockCS(CPDF_ColorSpace::Family::kDeviceRGB));
  EXPECT_EQ(kBlack, color_state_.GetFillColorRef());
  EXPECT_EQ(kGreen, color_state_.GetStrokeColorRef());

  color_state_.SetFillColor(nullptr, {1.0f, 0.0f, 0.0f});
  ASSERT_EQ(kRed, color_state_.GetFillColorRef());

  color_state_.SetFillColorSpace(
      CPDF_ColorSpace::GetStockCS(CPDF_ColorSpace::Family::kDeviceCMYK));
  EXPECT_EQ(kCmykBlack, color_state_.GetFillColorRef());
  EXPECT_EQ(kGreen, color_state_.GetStrokeColorRef());
}

TEST_F(CPDFColorStateTest, SetStrokeColorSpaceResetsStrokeColor) {
  // Applies even when the color space does not change.
  color_state_.SetStrokeColorSpace(
      CPDF_ColorSpace::GetStockCS(CPDF_ColorSpace::Family::kDeviceRGB));
  EXPECT_EQ(kBlack, color_state_.GetStrokeColorRef());
  EXPECT_EQ(kRed, color_state_.GetFillColorRef());

  color_state_.SetStrokeColor(nullptr, {0.0f, 1.0f, 0.0f});
  ASSERT_EQ(kGreen, color_state_.GetStrokeColorRef());

  color_state_.SetStrokeColorSpace(
      CPDF_ColorSpace::GetStockCS(CPDF_ColorSpace::Family::kDeviceCMYK));
  EXPECT_EQ(kCmykBlack, color_state_.GetStrokeColorRef());
  EXPECT_EQ(kRed, color_state_.GetFillColorRef());
}

TEST_F(CPDFColorStateTest, SetPatternColorSpace) {
  RetainPtr<CPDF_ColorSpace> pattern_cs =
      CPDF_ColorSpace::GetStockCS(CPDF_ColorSpace::Family::kPattern);

  color_state_.SetFillColorSpace(pattern_cs);
  EXPECT_TRUE(color_state_.GetFillColor()->IsPattern());
  EXPECT_EQ(kNoColor, color_state_.GetFillColorRef());
  EXPECT_EQ(kGreen, color_state_.GetStrokeColorRef());

  color_state_.SetStrokeColorSpace(pattern_cs);
  EXPECT_TRUE(color_state_.GetStrokeColor()->IsPattern());
  EXPECT_EQ(kNoColor, color_state_.GetStrokeColorRef());
}

TEST_F(CPDFColorStateTest, SetPatternColorSpaceWithUnderlyingColorSpace) {
  // The underlying DeviceRGB maps the initial color components to black.
  CPDF_TestDocument doc;
  auto pattern_array = pdfium::MakeRetain<CPDF_Array>();
  pattern_array->AppendNew<CPDF_Name>("Pattern");
  pattern_array->AppendNew<CPDF_Name>("DeviceRGB");
  RetainPtr<CPDF_ColorSpace> pattern_cs =
      CPDF_DocPageData::FromDocument(&doc)->GetColorSpace(pattern_array.Get(),
                                                          nullptr);
  ASSERT_TRUE(pattern_cs);
  ASSERT_EQ(CPDF_ColorSpace::Family::kPattern, pattern_cs->GetFamily());
  // 1 for the pattern, plus 3 for DeviceRGB.
  ASSERT_EQ(4u, pattern_cs->ComponentCount());

  color_state_.SetFillColorSpace(pattern_cs);
  EXPECT_TRUE(color_state_.GetFillColor()->IsPattern());
  EXPECT_EQ(kNoColor, color_state_.GetFillColorRef());
  EXPECT_EQ(kGreen, color_state_.GetStrokeColorRef());

  color_state_.SetStrokeColorSpace(pattern_cs);
  EXPECT_TRUE(color_state_.GetStrokeColor()->IsPattern());
  EXPECT_EQ(kNoColor, color_state_.GetStrokeColorRef());
}
