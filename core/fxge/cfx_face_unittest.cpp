// Copyright 2026 The PDFium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "core/fxge/cfx_face.h"

#include <stdint.h>

#include <array>
#include <limits>
#include <memory>
#include <vector>

#include "core/fxcrt/cfx_read_only_span_stream.h"
#include "core/fxcrt/fx_coordinates.h"
#include "core/fxcrt/retain_ptr.h"
#include "core/fxge/cfx_gemodule.h"
#include "core/fxge/cfx_glyphbitmap.h"
#include "core/fxge/cfx_path.h"
#include "core/fxge/cfx_substfont.h"
#include "core/fxge/dib/cfx_dibitmap.h"
#include "core/fxge/fontdata/chromefontdata/chromefontdata.h"
#include "core/fxge/fx_font.h"
#include "core/fxge/fx_fontencoding.h"
#include "testing/gtest/include/gtest/gtest.h"

#if defined(PDF_ENABLE_FONTATIONS)
TEST(CFXFaceTest, BuiltInGenericFontScaling) {
  auto stream =
      pdfium::MakeRetain<CFX_ReadOnlySpanStream>(kFoxitSansMMFontData);
  auto face = CFX_Face::New(nullptr, stream, 0);
  ASSERT_TRUE(face);

  CFX_SubstFont subst_font;
  subst_font.SetIsBuiltInGenericFont();

  EXPECT_TRUE(face->SelectCharMap(fxge::FontEncoding::kAdobeCustom));
  int gid_x = face->GetCharIndex(120);
  ASSERT_EQ(gid_x, 103);

  int unscaled_width = face->GetGlyphWidth(gid_x, /*dest_width=*/0,
                                           /*weight=*/0, &subst_font);
  EXPECT_EQ(unscaled_width, 530);

  int target_dest_width = 700;
  int scaled_width = face->GetGlyphWidth(gid_x, target_dest_width,
                                         /*weight=*/0, &subst_font);
  // Integer MM design coordinate truncation yields 699 for target 700.
  EXPECT_EQ(scaled_width, 699);

  auto unscaled_path = face->LoadGlyphPath(gid_x, /*dest_width=*/0,
                                           /*is_vertical=*/false, &subst_font);
  ASSERT_TRUE(unscaled_path);

  auto scaled_path = face->LoadGlyphPath(gid_x, target_dest_width,
                                         /*is_vertical=*/false, &subst_font);
  ASSERT_TRUE(scaled_path);

  float unscaled_path_width = unscaled_path->GetBoundingBox().Width();
  float scaled_path_width = scaled_path->GetBoundingBox().Width();
  EXPECT_NEAR(unscaled_path_width, 0.466f, 0.001f);
  EXPECT_NEAR(scaled_path_width, 0.600f, 0.001f);

  CFX_SubstFont bold_subst_font;
  bold_subst_font.SetIsBuiltInGenericFont();
  bold_subst_font.SetWeight(900);
  auto bold_path = face->LoadGlyphPath(gid_x, /*dest_width=*/0,
                                       /*is_vertical=*/false, &bold_subst_font);
  ASSERT_TRUE(bold_path);
  EXPECT_NE(bold_path->GetBoundingBox().Width(), unscaled_path_width);

#if defined(PDF_ENABLE_FREETYPE)
  constexpr CFX_Matrix kMatrix(12.0f, 0, 0, 12.0f, 0, 0);
  auto unscaled_bitmap = face->RenderGlyph(
      gid_x, /*is_cid_font=*/false, /*is_vertical=*/false, kMatrix,
      /*dest_width=*/0, FontAntiAliasingMode::kNormal, &subst_font);
  ASSERT_TRUE(unscaled_bitmap);
  ASSERT_TRUE(unscaled_bitmap->GetBitmap());

  auto scaled_bitmap = face->RenderGlyph(
      gid_x, /*is_cid_font=*/false, /*is_vertical=*/false, kMatrix,
      target_dest_width, FontAntiAliasingMode::kNormal, &subst_font);
  ASSERT_TRUE(scaled_bitmap);
  ASSERT_TRUE(scaled_bitmap->GetBitmap());

  EXPECT_GT(scaled_bitmap->GetBitmap()->GetWidth(),
            unscaled_bitmap->GetBitmap()->GetWidth());
#endif  // defined(PDF_ENABLE_FREETYPE)
}

#if defined(PDF_ENABLE_FREETYPE)
TEST(CFXFaceTest, CloseContoursPointLimit) {
  std::vector<uint16_t> contours;
  std::vector<FT_Vector> points(65536);
  EXPECT_TRUE(CFX_Face::CloseContoursForTesting(points, contours));
  ASSERT_EQ(contours.size(), 1u);
  EXPECT_EQ(contours[0], 65535u);

  contours.clear();
  points.resize(65537);
  EXPECT_FALSE(CFX_Face::CloseContoursForTesting(points, contours));
  EXPECT_TRUE(contours.empty());
}
#endif  // defined(PDF_ENABLE_FREETYPE)
#endif  // defined(PDF_ENABLE_FONTATIONS)

TEST(CFXFaceTest, RenderGlyphOverflowingMatrix) {
  auto stream =
      pdfium::MakeRetain<CFX_ReadOnlySpanStream>(kFoxitSansMMFontData);
  RetainPtr<CFX_Face> face = CFX_Face::New(nullptr, stream, 0);
  ASSERT_TRUE(face);

  ASSERT_TRUE(face->SelectCharMap(fxge::FontEncoding::kAdobeCustom));
  int gid_x = face->GetCharIndex(120);
  ASSERT_GT(gid_x, 0);
  const uint32_t glyph_index = static_cast<uint32_t>(gid_x);

  const std::array<CFX_Matrix, 5> overflow_matrices = {
      CFX_Matrix(12.0f, 0.0f, 0.0f, 2.1e27f, 0.0f, 0.0f),
      CFX_Matrix(2097152.0f, 0.0f, 0.0f, 12.0f, 0.0f, 0.0f),
      CFX_Matrix(12.0f, 0.0f, 0.0f, -2097152.25f, 0.0f, 0.0f),
      CFX_Matrix(12.0f, 0.0f, 0.0f, std::numeric_limits<float>::infinity(),
                 0.0f, 0.0f),
      CFX_Matrix(12.0f, 0.0f, 0.0f, std::numeric_limits<float>::quiet_NaN(),
                 0.0f, 0.0f),
  };
  for (const CFX_Matrix& matrix : overflow_matrices) {
    EXPECT_FALSE(face->RenderGlyph(glyph_index, /*is_cid_font=*/false,
                                   /*is_vertical=*/false, matrix,
                                   /*dest_width=*/0,
                                   FontAntiAliasingMode::kNormal,
                                   /*subst_font=*/nullptr));
  }

  CFX_SubstFont subst_font;
  subst_font.SetItalicAngle(-30);
  constexpr CFX_Matrix kSkewOverflow(2000000.0f, 0.0f, 1500000.0f, 12.0f, 0.0f,
                                     0.0f);
  EXPECT_FALSE(face->RenderGlyph(glyph_index, /*is_cid_font=*/false,
                                 /*is_vertical=*/false, kSkewOverflow,
                                 /*dest_width=*/0,
                                 FontAntiAliasingMode::kNormal, &subst_font));
}
