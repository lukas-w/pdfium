// Copyright 2016 The PDFium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "core/fpdfapi/page/cpdf_streamcontentparser.h"

#include <stddef.h>

#include <vector>

#include "core/fpdfapi/page/cpdf_clippath.h"
#include "core/fpdfapi/page/cpdf_form.h"
#include "core/fpdfapi/page/cpdf_pageobject.h"
#include "core/fpdfapi/page/cpdf_pageobjectholder.h"
#include "core/fpdfapi/page/cpdf_path.h"
#include "core/fpdfapi/page/cpdf_pathobject.h"
#include "core/fpdfapi/page/test_with_page_module.h"
#include "core/fpdfapi/parser/cpdf_dictionary.h"
#include "core/fpdfapi/parser/cpdf_test_document.h"
#include "core/fxcrt/bytestring.h"
#include "core/fxcrt/fx_coordinates.h"
#include "core/fxcrt/retain_ptr.h"
#include "core/fxge/cfx_path.h"
#include "testing/gtest/include/gtest/gtest.h"

TEST(CPDFStreamContentParserTest, PDFFindKeyAbbreviation) {
  EXPECT_EQ(ByteStringView("BitsPerComponent"),
            CPDF_StreamContentParser::FindKeyAbbreviationForTesting(
                ByteStringView("BPC")));
  EXPECT_EQ(ByteStringView("Width"),
            CPDF_StreamContentParser::FindKeyAbbreviationForTesting(
                ByteStringView("W")));
  EXPECT_EQ(ByteStringView(""),
            CPDF_StreamContentParser::FindKeyAbbreviationForTesting(
                ByteStringView("")));
  EXPECT_EQ(ByteStringView(""),
            CPDF_StreamContentParser::FindKeyAbbreviationForTesting(
                ByteStringView("NoInList")));
  // Prefix should not match.
  EXPECT_EQ(ByteStringView(""),
            CPDF_StreamContentParser::FindKeyAbbreviationForTesting(
                ByteStringView("WW")));
}

TEST(CPDFStreamContentParserTest, PDFFindValueAbbreviation) {
  EXPECT_EQ(ByteStringView("DeviceGray"),
            CPDF_StreamContentParser::FindValueAbbreviationForTesting(
                ByteStringView("G")));
  EXPECT_EQ(ByteStringView("DCTDecode"),
            CPDF_StreamContentParser::FindValueAbbreviationForTesting(
                ByteStringView("DCT")));
  EXPECT_EQ(ByteStringView(""),
            CPDF_StreamContentParser::FindValueAbbreviationForTesting(
                ByteStringView("")));
  EXPECT_EQ(ByteStringView(""),
            CPDF_StreamContentParser::FindValueAbbreviationForTesting(
                ByteStringView("NoInList")));
  // Prefix should not match.
  EXPECT_EQ(ByteStringView(""),
            CPDF_StreamContentParser::FindValueAbbreviationForTesting(
                ByteStringView("II")));
}

using CPDFStreamContentParserPathTest = TestWithPageModule;

TEST_F(CPDFStreamContentParserPathTest, PathsDoNotKeepPointsOfPreviousPaths) {
  static constexpr struct {
    ByteStringView previous_path;
    size_t expected_object_count;
    bool is_clip;
  } kTestCases[] = {
      // Drawn.
      {"0 0 m 1 0 l 2 0 l S", 2, false},
      // Ended without painting or clipping.
      {"0 0 10 10 re n", 1, false},
      // Closed single point, butt line cap: not drawn.
      {"5 5 m h S", 1, false},
      // Closed single point used as a clip.
      {"6 6 m h W n", 1, true},
  };
  CPDF_TestDocument doc;
  for (const auto& test_case : kTestCases) {
    SCOPED_TRACE(test_case.previous_path);
    const ByteString contents = test_case.previous_path + " 9 9 m 8 8 l S\n";
    CPDF_PageObjectHolder holder(&doc, pdfium::MakeRetain<CPDF_Dictionary>(),
                                 nullptr, nullptr);
    CPDF_Form::RecursionState recursion_state;
    CPDF_StreamContentParser parser(&doc, nullptr, nullptr, nullptr, &holder,
                                    nullptr, CFX_FloatRect(), nullptr,
                                    &recursion_state);
    EXPECT_EQ(contents.GetLength(),
              parser.Parse(contents.unsigned_span(), /*start_offset=*/0,
                           /*max_cost=*/0, /*stream_start_offsets=*/{0}));
    ASSERT_EQ(test_case.expected_object_count, holder.GetPageObjectCount());

    // The last path must only have its own points. The path before it may
    // only leave a clip behind.
    const CPDF_PathObject* path_obj =
        holder.GetPageObjectByIndex(test_case.expected_object_count - 1)
            ->AsPath();
    ASSERT_TRUE(path_obj);
    const std::vector<CFX_Path::Point>& points = path_obj->path().GetPoints();
    ASSERT_EQ(2u, points.size());
    EXPECT_EQ(CFX_PointF(9, 9), points[0].point_);
    EXPECT_EQ(CFX_PointF(8, 8), points[1].point_);
    EXPECT_EQ(test_case.is_clip, path_obj->clip_path().HasRef());
  }
}

TEST_F(CPDFStreamContentParserPathTest, LargePathFollowedByAnotherPath) {
  // Exceeds kMaxRetainedPathPoints (256) so the parser frees the path point
  // buffer before parsing the next path.
  static constexpr size_t kLargePathLineCount = 256;
  ByteString contents;
  contents.Reserve(kLargePathLineCount * 6 + 32);
  contents = "0 0 m ";
  for (size_t i = 0; i < kLargePathLineCount; ++i) {
    contents += "1 0 l ";
  }
  contents += "S 9 9 m 8 8 l S\n";

  CPDF_TestDocument doc;
  CPDF_PageObjectHolder holder(&doc, pdfium::MakeRetain<CPDF_Dictionary>(),
                               nullptr, nullptr);
  CPDF_Form::RecursionState recursion_state;
  CPDF_StreamContentParser parser(&doc, nullptr, nullptr, nullptr, &holder,
                                  nullptr, CFX_FloatRect(), nullptr,
                                  &recursion_state);
  EXPECT_EQ(contents.GetLength(),
            parser.Parse(contents.unsigned_span(), /*start_offset=*/0,
                         /*max_cost=*/0, /*stream_start_offsets=*/{0}));
  ASSERT_EQ(2u, holder.GetPageObjectCount());

  const CPDF_PathObject* large_path_obj =
      holder.GetPageObjectByIndex(0)->AsPath();
  ASSERT_TRUE(large_path_obj);
  EXPECT_EQ(kLargePathLineCount + 1, large_path_obj->path().GetPoints().size());

  const CPDF_PathObject* next_path_obj =
      holder.GetPageObjectByIndex(1)->AsPath();
  ASSERT_TRUE(next_path_obj);
  const std::vector<CFX_Path::Point>& points =
      next_path_obj->path().GetPoints();
  ASSERT_EQ(2u, points.size());
  EXPECT_EQ(CFX_PointF(9, 9), points[0].point_);
  EXPECT_EQ(CFX_PointF(8, 8), points[1].point_);
  EXPECT_FALSE(next_path_obj->clip_path().HasRef());
}
