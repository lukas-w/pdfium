// Copyright 2017 The PDFium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "core/fpdfapi/edit/cpdf_pagecontentgenerator.h"

#include <stddef.h>

#include <iterator>
#include <memory>
#include <utility>
#include <vector>

#include "core/fpdfapi/font/cpdf_font.h"
#include "core/fpdfapi/page/cpdf_colorspace.h"
#include "core/fpdfapi/page/cpdf_docpagedata.h"
#include "core/fpdfapi/page/cpdf_form.h"
#include "core/fpdfapi/page/cpdf_page.h"
#include "core/fpdfapi/page/cpdf_pageobject.h"
#include "core/fpdfapi/page/cpdf_pathobject.h"
#include "core/fpdfapi/page/cpdf_textobject.h"
#include "core/fpdfapi/page/cpdf_textstate.h"
#include "core/fpdfapi/page/test_with_page_module.h"
#include "core/fpdfapi/parser/cpdf_array.h"
#include "core/fpdfapi/parser/cpdf_dictionary.h"
#include "core/fpdfapi/parser/cpdf_document.h"
#include "core/fpdfapi/parser/cpdf_name.h"
#include "core/fpdfapi/parser/cpdf_parser.h"
#include "core/fpdfapi/parser/cpdf_reference.h"
#include "core/fpdfapi/parser/cpdf_stream.h"
#include "core/fpdfapi/parser/cpdf_stream_acc.h"
#include "core/fpdfapi/parser/cpdf_test_document.h"
#include "core/fxcrt/data_vector.h"
#include "core/fxcrt/fx_coordinates.h"
#include "core/fxcrt/span.h"
#include "core/fxge/cfx_fillrenderoptions.h"
#include "testing/gmock/include/gmock/gmock.h"
#include "testing/gtest/include/gtest/gtest.h"

namespace {

using ::testing::ElementsAre;

RetainPtr<CPDF_Array> CreateContentsArray(
    CPDF_Document* doc,
    pdfium::span<const ByteStringView> streams) {
  auto contents = doc->NewIndirect<CPDF_Array>();
  for (ByteStringView stream_data : streams) {
    auto stream = doc->NewIndirect<CPDF_Stream>(stream_data.unsigned_span());
    contents->AppendNew<CPDF_Reference>(doc, stream->GetObjNum());
  }
  return contents;
}

std::unique_ptr<CPDF_PathObject> CreateDirtyRectPathObject(
    const CFX_FloatRect& rect) {
  auto path_obj = std::make_unique<CPDF_PathObject>();
  path_obj->set_filltype(CFX_FillRenderOptions::FillType::kWinding);
  path_obj->path().AppendFloatRect(rect);
  path_obj->SetDirty(true);
  return path_obj;
}

std::vector<int32_t> GetPageObjectStreamIndexes(
    const CPDF_PageObjectHolder& holder) {
  std::vector<int32_t> result;
  result.reserve(holder.GetPageObjectCount());
  for (const auto& obj : holder) {
    result.push_back(obj->GetContentStream());
  }
  return result;
}

std::vector<ByteString> GetStreamsData(const CPDF_Array& contents_array) {
  std::vector<ByteString> result;
  result.reserve(contents_array.size());
  for (size_t i = 0; i < contents_array.size(); ++i) {
    auto acc =
        pdfium::MakeRetain<CPDF_StreamAcc>(contents_array.GetStreamAt(i));
    acc->LoadAllDataFiltered();
    result.emplace_back(ByteStringView(acc->GetSpan()));
  }
  return result;
}

}  // namespace

class CPDFPageContentGeneratorTest : public TestWithPageModule {
 protected:
  void TestProcessPath(CPDF_PageContentGenerator* pGen,
                       fxcrt::ostringstream* buf,
                       CPDF_PathObject* pPathObj) {
    pGen->ProcessPath(buf, pPathObj);
  }

  RetainPtr<const CPDF_Dictionary> TestGetResource(
      CPDF_PageContentGenerator* pGen,
      ByteStringView type,
      ByteStringView name) {
    RetainPtr<const CPDF_Dictionary> pResources =
        pGen->obj_holder_->GetResources();
    return pResources->GetDictFor(type)->GetDictFor(name);
  }

  void TestProcessText(CPDF_PageContentGenerator* pGen,
                       fxcrt::ostringstream* buf,
                       CPDF_TextObject* pTextObj) {
    pGen->ProcessText(buf, pTextObj);
  }
};

TEST_F(CPDFPageContentGeneratorTest, ProcessRect) {
  auto pPathObj = std::make_unique<CPDF_PathObject>();
  pPathObj->set_stroke(true);
  pPathObj->set_filltype(CFX_FillRenderOptions::FillType::kEvenOdd);
  pPathObj->path().AppendRect(10, 5, 13, 30);

  auto dummy_page_dict = pdfium::MakeRetain<CPDF_Dictionary>();
  auto pTestPage = pdfium::MakeRetain<CPDF_Page>(nullptr, dummy_page_dict);
  CPDF_PageContentGenerator generator(pTestPage.Get());
  fxcrt::ostringstream buf;
  TestProcessPath(&generator, &buf, pPathObj.get());
  EXPECT_EQ("q 10 5 3 25 re B* Q\n", ByteString(buf));

  pPathObj = std::make_unique<CPDF_PathObject>();
  pPathObj->path().AppendPoint(CFX_PointF(0, 0), CFX_Path::Point::Type::kMove);
  pPathObj->path().AppendPoint(CFX_PointF(5.2f, 0),
                               CFX_Path::Point::Type::kLine);
  pPathObj->path().AppendPoint(CFX_PointF(5.2f, 3.78f),
                               CFX_Path::Point::Type::kLine);
  pPathObj->path().AppendPoint(CFX_PointF(0, 3.78f),
                               CFX_Path::Point::Type::kLine);
  pPathObj->path().ClosePath();
  buf.str("");
  TestProcessPath(&generator, &buf, pPathObj.get());
  EXPECT_EQ("q 0 0 5.2 3.78 re n Q\n", ByteString(buf));

  // A rectangle with a duplicate second point, so its third point is not the
  // opposite corner.
  pPathObj = std::make_unique<CPDF_PathObject>();
  pPathObj->path().AppendPoint(CFX_PointF(0, 0), CFX_Path::Point::Type::kMove);
  pPathObj->path().AppendPoint(CFX_PointF(0, 0), CFX_Path::Point::Type::kLine);
  pPathObj->path().AppendPoint(CFX_PointF(2, 0), CFX_Path::Point::Type::kLine);
  pPathObj->path().AppendPoint(CFX_PointF(2, 1), CFX_Path::Point::Type::kLine);
  pPathObj->path().AppendPoint(CFX_PointF(0, 1), CFX_Path::Point::Type::kLine);
  pPathObj->path().AppendPoint(CFX_PointF(0, 0), CFX_Path::Point::Type::kLine);
  buf.str("");
  TestProcessPath(&generator, &buf, pPathObj.get());
  EXPECT_EQ("q 0 0 2 1 re n Q\n", ByteString(buf));

  // A rectangle with an extra point in the middle of its first edge, so its
  // third point is not the opposite corner either.
  pPathObj = std::make_unique<CPDF_PathObject>();
  pPathObj->path().AppendPoint(CFX_PointF(0, 0), CFX_Path::Point::Type::kMove);
  pPathObj->path().AppendPoint(CFX_PointF(50, 0), CFX_Path::Point::Type::kLine);
  pPathObj->path().AppendPoint(CFX_PointF(100, 0),
                               CFX_Path::Point::Type::kLine);
  pPathObj->path().AppendPoint(CFX_PointF(100, 100),
                               CFX_Path::Point::Type::kLine);
  pPathObj->path().AppendPoint(CFX_PointF(0, 100),
                               CFX_Path::Point::Type::kLine);
  pPathObj->path().AppendPoint(CFX_PointF(0, 0), CFX_Path::Point::Type::kLine);
  pPathObj->path().ClosePath();
  buf.str("");
  TestProcessPath(&generator, &buf, pPathObj.get());
  EXPECT_EQ("q 0 0 100 100 re n Q\n", ByteString(buf));

  // Same as above, but closed without repeating the first point.
  pPathObj = std::make_unique<CPDF_PathObject>();
  pPathObj->path().AppendPoint(CFX_PointF(0, 0), CFX_Path::Point::Type::kMove);
  pPathObj->path().AppendPoint(CFX_PointF(50, 0), CFX_Path::Point::Type::kLine);
  pPathObj->path().AppendPoint(CFX_PointF(100, 0),
                               CFX_Path::Point::Type::kLine);
  pPathObj->path().AppendPoint(CFX_PointF(100, 100),
                               CFX_Path::Point::Type::kLine);
  pPathObj->path().AppendPoint(CFX_PointF(0, 100),
                               CFX_Path::Point::Type::kLine);
  pPathObj->path().ClosePath();
  buf.str("");
  TestProcessPath(&generator, &buf, pPathObj.get());
  EXPECT_EQ("q 0 0 100 100 re n Q\n", ByteString(buf));
}

TEST_F(CPDFPageContentGeneratorTest, Bug937) {
  static const std::vector<float> rgb = {0.000000000000000000001f, 0.7f, 0.35f};
  RetainPtr<CPDF_ColorSpace> pCS =
      CPDF_ColorSpace::GetStockCS(CPDF_ColorSpace::Family::kDeviceRGB);
  {
    auto pPathObj = std::make_unique<CPDF_PathObject>();
    pPathObj->set_filltype(CFX_FillRenderOptions::FillType::kWinding);

    // Test code in ProcessPath that generates re operator
    pPathObj->path().AppendRect(0.000000000000000000001,
                                0.000000000000000000001, 100, 100);

    pPathObj->mutable_color_state().SetFillColor(pCS, rgb);
    pPathObj->mutable_color_state().SetStrokeColor(pCS, rgb);
    pPathObj->mutable_graph_state().SetLineWidth(200000000000000000001.0);
    pPathObj->Transform(CFX_Matrix(1, 0, 0, 1, 0.000000000000000000001,
                                   200000000000000.000002));

    auto dummy_page_dict = pdfium::MakeRetain<CPDF_Dictionary>();
    auto pTestPage = pdfium::MakeRetain<CPDF_Page>(nullptr, dummy_page_dict);
    CPDF_PageContentGenerator generator(pTestPage.Get());
    fxcrt::ostringstream buf;
    TestProcessPath(&generator, &buf, pPathObj.get());
    EXPECT_EQ(
        "q .000000000000000000001 .7 .35 rg "
        ".000000000000000000001 .7 .35 RG "
        "200000000000000000000 w 1 0 0 1 .000000000000000000001 "
        "200000000000000 cm .000000000000000000001 "
        ".000000000000000000001 100 100 re f Q\n",
        ByteString(buf));
  }

  {
    // Test code in ProcessPath that handles bezier operator
    auto pPathObj = std::make_unique<CPDF_PathObject>();
    pPathObj->mutable_color_state().SetFillColor(pCS, rgb);
    pPathObj->mutable_color_state().SetStrokeColor(pCS, rgb);
    pPathObj->mutable_graph_state().SetLineWidth(2.000000000000000000001);
    pPathObj->Transform(CFX_Matrix(1, 0, 0, 1, 432, 500000000000000.000002));

    pPathObj->set_filltype(CFX_FillRenderOptions::FillType::kWinding);
    pPathObj->path().AppendPoint(CFX_PointF(0.000000000000000000001f, 4.67f),
                                 CFX_Path::Point::Type::kMove);
    pPathObj->path().AppendPoint(
        CFX_PointF(0.000000000000000000001, 100000000000000.000002),
        CFX_Path::Point::Type::kLine);
    pPathObj->path().AppendPoint(CFX_PointF(0.0000000000001f, 3.15f),
                                 CFX_Path::Point::Type::kBezier);
    pPathObj->path().AppendPoint(CFX_PointF(3.57f, 2.98f),
                                 CFX_Path::Point::Type::kBezier);
    pPathObj->path().AppendPoint(
        CFX_PointF(53.4f, 5000000000000000000.00000000000000004),
        CFX_Path::Point::Type::kBezier);
    pPathObj->path().ClosePath();
    auto dummy_page_dict = pdfium::MakeRetain<CPDF_Dictionary>();
    auto pTestPage = pdfium::MakeRetain<CPDF_Page>(nullptr, dummy_page_dict);
    CPDF_PageContentGenerator generator(pTestPage.Get());
    fxcrt::ostringstream buf;

    TestProcessPath(&generator, &buf, pPathObj.get());
    EXPECT_EQ(
        "q .000000000000000000001 .7 .35 rg "
        ".000000000000000000001 .7 .35 RG 2 w 1 0 0 1 432 "
        "500000000000000 cm .000000000000000000001 4.67 m "
        ".000000000000000000001 100000000000000 l "
        ".0000000000001 3.15 3.57 2.98 53.4 "
        "5000000000000000000 c h f Q\n",
        ByteString(buf));
  }
}

TEST_F(CPDFPageContentGeneratorTest, ProcessPath) {
  auto pPathObj = std::make_unique<CPDF_PathObject>();
  pPathObj->set_filltype(CFX_FillRenderOptions::FillType::kWinding);
  pPathObj->path().AppendPoint(CFX_PointF(3.102f, 4.67f),
                               CFX_Path::Point::Type::kMove);
  pPathObj->path().AppendPoint(CFX_PointF(5.45f, 0.29f),
                               CFX_Path::Point::Type::kLine);
  pPathObj->path().AppendPoint(CFX_PointF(4.24f, 3.15f),
                               CFX_Path::Point::Type::kBezier);
  pPathObj->path().AppendPoint(CFX_PointF(4.65f, 2.98f),
                               CFX_Path::Point::Type::kBezier);
  pPathObj->path().AppendPoint(CFX_PointF(3.456f, 0.24f),
                               CFX_Path::Point::Type::kBezier);
  pPathObj->path().AppendPoint(CFX_PointF(10.6f, 11.15f),
                               CFX_Path::Point::Type::kLine);
  pPathObj->path().AppendPoint(CFX_PointF(11, 12.5f),
                               CFX_Path::Point::Type::kLine);
  pPathObj->path().AppendPoint(CFX_PointF(11.46f, 12.67f),
                               CFX_Path::Point::Type::kBezier);
  pPathObj->path().AppendPoint(CFX_PointF(11.84f, 12.96f),
                               CFX_Path::Point::Type::kBezier);
  pPathObj->path().AppendPoint(CFX_PointF(12, 13.64f),
                               CFX_Path::Point::Type::kBezier);
  pPathObj->path().ClosePath();

  auto dummy_page_dict = pdfium::MakeRetain<CPDF_Dictionary>();
  auto pTestPage = pdfium::MakeRetain<CPDF_Page>(nullptr, dummy_page_dict);
  CPDF_PageContentGenerator generator(pTestPage.Get());
  fxcrt::ostringstream buf;
  TestProcessPath(&generator, &buf, pPathObj.get());
  EXPECT_EQ(
      "q 3.102 4.67 m 5.45 .29 l 4.24 "
      "3.15 4.65 2.98 3.456 .24 c 10.6 "
      "11.15 l 11 12.5 l 11.46 12.67 11.84 12.96 12 13.64 c h f"
      " Q\n",
      ByteString(buf));
}

TEST_F(CPDFPageContentGeneratorTest, ProcessGraphics) {
  auto pPathObj = std::make_unique<CPDF_PathObject>();
  pPathObj->set_stroke(true);
  pPathObj->set_filltype(CFX_FillRenderOptions::FillType::kWinding);
  pPathObj->path().AppendPoint(CFX_PointF(1, 2), CFX_Path::Point::Type::kMove);
  pPathObj->path().AppendPoint(CFX_PointF(3, 4), CFX_Path::Point::Type::kLine);
  pPathObj->path().AppendPoint(CFX_PointF(5, 6), CFX_Path::Point::Type::kLine);
  pPathObj->path().ClosePath();

  static const std::vector<float> rgb = {0.5f, 0.7f, 0.35f};
  RetainPtr<CPDF_ColorSpace> pCS =
      CPDF_ColorSpace::GetStockCS(CPDF_ColorSpace::Family::kDeviceRGB);
  pPathObj->mutable_color_state().SetFillColor(pCS, rgb);

  static const std::vector<float> rgb2 = {1, 0.9f, 0};
  pPathObj->mutable_color_state().SetStrokeColor(pCS, rgb2);
  pPathObj->mutable_general_state().SetFillAlpha(0.5f);
  pPathObj->mutable_general_state().SetStrokeAlpha(0.8f);

  auto doc = std::make_unique<CPDF_TestDocument>();
  doc->CreateNewDoc();

  RetainPtr<CPDF_Dictionary> pPageDict(doc->CreateNewPage(0));
  auto pTestPage = pdfium::MakeRetain<CPDF_Page>(doc.get(), pPageDict);
  CPDF_PageContentGenerator generator(pTestPage.Get());
  fxcrt::ostringstream buf;
  TestProcessPath(&generator, &buf, pPathObj.get());
  ByteString path_string(buf);

  // Color RGB values used are integers divided by 255.
  const ByteStringView kExpectedStringStart = "q .5 .7 .35 rg 1 .9 0 RG /";
  const ByteStringView kExpectedStringEnd = " gs 1 2 m 3 4 l 5 6 l h B Q\n";
  const size_t kExpectedStringMinLength =
      kExpectedStringStart.GetLength() + kExpectedStringEnd.GetLength();
  EXPECT_EQ(kExpectedStringStart,
            path_string.First(kExpectedStringStart.GetLength()));
  EXPECT_EQ(kExpectedStringEnd,
            path_string.Last(kExpectedStringEnd.GetLength()));
  ASSERT_GT(path_string.GetLength(), kExpectedStringMinLength);
  RetainPtr<const CPDF_Dictionary> external_gs =
      TestGetResource(&generator, "ExtGState",
                      path_string.AsStringView().Substr(
                          kExpectedStringStart.GetLength(),
                          path_string.GetLength() - kExpectedStringMinLength));
  ASSERT_TRUE(external_gs);
  EXPECT_EQ(0.5f, external_gs->GetFloatFor("ca"));
  EXPECT_EQ(0.8f, external_gs->GetFloatFor("CA"));

  // Same path, now with a stroke.
  pPathObj->mutable_graph_state().SetLineWidth(10.5f);
  buf.str("");
  TestProcessPath(&generator, &buf, pPathObj.get());
  const ByteStringView kExpectedStringStart2 =
      "q .5 .7 .35 rg 1 .9 0 RG 10.5 w /";
  ByteString path_string2(buf);
  EXPECT_EQ(kExpectedStringStart2,
            path_string2.First(kExpectedStringStart2.GetLength()));
  EXPECT_EQ(kExpectedStringEnd,
            path_string2.Last(kExpectedStringEnd.GetLength()));

  // Compare with the previous (should use same dictionary for gs)
  const size_t kExpectedStringsLengthDifference =
      kExpectedStringStart2.GetLength() - kExpectedStringStart.GetLength();
  EXPECT_EQ(path_string.GetLength() + kExpectedStringsLengthDifference,
            path_string2.GetLength());
  EXPECT_EQ(
      path_string.Substr(kExpectedStringStart.GetLength(),
                         path_string.GetLength() - kExpectedStringMinLength),
      path_string2.Substr(kExpectedStringStart2.GetLength(),
                          path_string2.GetLength() - kExpectedStringMinLength -
                              kExpectedStringsLengthDifference));
}

TEST_F(CPDFPageContentGeneratorTest, ProcessStandardText) {
  // Checking font whose font dictionary is not yet indirect object.
  auto doc = std::make_unique<CPDF_TestDocument>();
  doc->CreateNewDoc();

  RetainPtr<CPDF_Dictionary> pPageDict(doc->CreateNewPage(0));
  auto pTestPage = pdfium::MakeRetain<CPDF_Page>(doc.get(), pPageDict);
  CPDF_PageContentGenerator generator(pTestPage.Get());
  auto pTextObj = std::make_unique<CPDF_TextObject>();
  pTextObj->mutable_text_state().SetFont(
      CPDF_Font::GetStockFont(doc.get(), "Times-Roman"));
  pTextObj->mutable_text_state().SetFontSize(10.0f);

  static const std::vector<float> rgb = {0.5f, 0.7f, 0.35f};
  RetainPtr<CPDF_ColorSpace> pCS =
      CPDF_ColorSpace::GetStockCS(CPDF_ColorSpace::Family::kDeviceRGB);
  pTextObj->mutable_color_state().SetFillColor(pCS, rgb);

  static const std::vector<float> rgb2 = {1, 0.9f, 0};
  pTextObj->mutable_color_state().SetStrokeColor(pCS, rgb2);
  pTextObj->mutable_general_state().SetFillAlpha(0.5f);
  pTextObj->mutable_general_state().SetStrokeAlpha(0.8f);
  pTextObj->Transform(CFX_Matrix(1, 0, 0, 1, 100, 100));
  pTextObj->SetText("Hello World");
  fxcrt::ostringstream buf;
  TestProcessText(&generator, &buf, pTextObj.get());
  ByteString text_string(buf);
  auto first_resource_at = text_string.Find('/');
  ASSERT_TRUE(first_resource_at.has_value());
  first_resource_at = first_resource_at.value() + 1;
  auto second_resource_at = text_string.ReverseFind('/');
  ASSERT_TRUE(second_resource_at.has_value());
  second_resource_at = second_resource_at.value() + 1;
  ByteString first_string = text_string.First(first_resource_at.value());
  ByteString mid_string = text_string.Substr(
      first_resource_at.value(),
      second_resource_at.value() - first_resource_at.value());
  ByteString last_string = text_string.Substr(second_resource_at.value());
  // q and Q must be outside the BT .. ET operations
  const ByteString kCompareString1 = "q .5 .7 .35 rg 1 .9 0 RG /";
  // Color RGB values used are integers divided by 255.
  const ByteString kCompareString2 = " gs BT 1 0 0 1 100 100 Tm /";
  const ByteString kCompareString3 =
      " 10 Tf 0 Tr [<48656C6C6F20576F726C64>] TJ ET Q\n";
  EXPECT_LT(kCompareString1.GetLength() + kCompareString2.GetLength() +
                kCompareString3.GetLength(),
            text_string.GetLength());
  EXPECT_EQ(kCompareString1, first_string.First(kCompareString1.GetLength()));
  EXPECT_EQ(kCompareString2, mid_string.Last(kCompareString2.GetLength()));
  EXPECT_EQ(kCompareString3, last_string.Last(kCompareString3.GetLength()));
  RetainPtr<const CPDF_Dictionary> external_gs = TestGetResource(
      &generator, "ExtGState",
      mid_string.AsStringView().First(mid_string.GetLength() -
                                      kCompareString2.GetLength()));
  ASSERT_TRUE(external_gs);
  EXPECT_EQ(0.5f, external_gs->GetFloatFor("ca"));
  EXPECT_EQ(0.8f, external_gs->GetFloatFor("CA"));
  RetainPtr<const CPDF_Dictionary> font_dict = TestGetResource(
      &generator, "Font",
      last_string.AsStringView().First(last_string.GetLength() -
                                       kCompareString3.GetLength()));
  ASSERT_TRUE(font_dict);
  EXPECT_EQ("Font", font_dict->GetNameFor("Type"));
  EXPECT_EQ("Type1", font_dict->GetNameFor("Subtype"));
  EXPECT_EQ("Times-Roman", font_dict->GetNameFor("BaseFont"));
}

TEST_F(CPDFPageContentGeneratorTest, ProcessText) {
  // Checking font whose font dictionary is already an indirect object.
  auto doc = std::make_unique<CPDF_TestDocument>();
  doc->CreateNewDoc();

  RetainPtr<CPDF_Dictionary> pPageDict(doc->CreateNewPage(0));
  auto pTestPage = pdfium::MakeRetain<CPDF_Page>(doc.get(), pPageDict);
  CPDF_PageContentGenerator generator(pTestPage.Get());

  fxcrt::ostringstream buf;
  {
    // Set the text object font and text
    auto pTextObj = std::make_unique<CPDF_TextObject>();
    auto dict = doc->NewIndirect<CPDF_Dictionary>();
    dict->SetNewFor<CPDF_Name>("Type", "Font");
    dict->SetNewFor<CPDF_Name>("Subtype", "TrueType");

    RetainPtr<CPDF_Font> font = CPDF_Font::GetStockFont(doc.get(), "Arial");
    dict->SetNewFor<CPDF_Name>("BaseFont", font->GetBaseFontName());

    auto pDesc = doc->NewIndirect<CPDF_Dictionary>();
    pDesc->SetNewFor<CPDF_Name>("Type", "FontDescriptor");
    pDesc->SetNewFor<CPDF_Name>("FontName", font->GetBaseFontName());
    dict->SetNewFor<CPDF_Reference>("FontDescriptor", doc.get(),
                                    pDesc->GetObjNum());

    pTextObj->mutable_text_state().SetFont(
        CPDF_DocPageData::FromDocument(doc.get())->GetFont(dict));
    pTextObj->mutable_text_state().SetFontSize(15.5f);
    pTextObj->SetText("I am indirect");
    pTextObj->SetTextRenderMode(TextRenderingMode::MODE_FILL_CLIP);

    // Add a clipping path.
    auto pPath = std::make_unique<CPDF_Path>();
    pPath->AppendPoint(CFX_PointF(0, 0), CFX_Path::Point::Type::kMove);
    pPath->AppendPoint(CFX_PointF(5, 0), CFX_Path::Point::Type::kLine);
    pPath->AppendPoint(CFX_PointF(5, 4), CFX_Path::Point::Type::kLine);
    pPath->AppendPoint(CFX_PointF(0, 4), CFX_Path::Point::Type::kLine);
    pPath->ClosePath();
    CPDF_ClipPath& clip_path = pTextObj->mutable_clip_path();
    clip_path.Emplace();
    clip_path.AppendPath(*pPath, CFX_FillRenderOptions::FillType::kEvenOdd);

    TestProcessText(&generator, &buf, pTextObj.get());
  }

  ByteString text_string(buf);
  auto first_resource_at = text_string.Find('/');
  ASSERT_TRUE(first_resource_at.has_value());
  first_resource_at = first_resource_at.value() + 1;
  ByteString first_string = text_string.First(first_resource_at.value());
  ByteString last_string = text_string.Substr(first_resource_at.value());
  // q and Q must be outside the BT .. ET operations
  ByteString compare_string1 = "q 0 0 5 4 re W* n BT /";
  ByteString compare_string2 =
      " 15.5 Tf 4 Tr [<4920616D20696E646972656374>] TJ ET Q\n";
  EXPECT_LT(compare_string1.GetLength() + compare_string2.GetLength(),
            text_string.GetLength());
  EXPECT_EQ(compare_string1, text_string.First(compare_string1.GetLength()));
  EXPECT_EQ(compare_string2, text_string.Last(compare_string2.GetLength()));
  RetainPtr<const CPDF_Dictionary> font_dict = TestGetResource(
      &generator, "Font",
      text_string.AsStringView().Substr(compare_string1.GetLength(),
                                        text_string.GetLength() -
                                            compare_string1.GetLength() -
                                            compare_string2.GetLength()));
  ASSERT_TRUE(font_dict);
  EXPECT_TRUE(font_dict->GetObjNum());
  EXPECT_EQ("Font", font_dict->GetNameFor("Type"));
  EXPECT_EQ("TrueType", font_dict->GetNameFor("Subtype"));
  EXPECT_EQ("Helvetica", font_dict->GetNameFor("BaseFont"));
  RetainPtr<const CPDF_Dictionary> font_desc =
      font_dict->GetDictFor("FontDescriptor");
  ASSERT_TRUE(font_desc);
  EXPECT_TRUE(font_desc->GetObjNum());
  EXPECT_EQ("FontDescriptor", font_desc->GetNameFor("Type"));
  EXPECT_EQ("Helvetica", font_desc->GetNameFor("FontName"));
}

TEST_F(CPDFPageContentGeneratorTest, ProcessTextWithUnsupportedType3Font) {
  auto doc = std::make_unique<CPDF_TestDocument>();
  doc->CreateNewDoc();

  RetainPtr<CPDF_Dictionary> page_dict(doc->CreateNewPage(0));
  auto test_page = pdfium::MakeRetain<CPDF_Page>(doc.get(), page_dict);

  auto font_dict = doc->NewIndirect<CPDF_Dictionary>();
  font_dict->SetNewFor<CPDF_Name>("Type", "Font");
  font_dict->SetNewFor<CPDF_Name>("Subtype", "Type3");
  RetainPtr<CPDF_Font> font =
      CPDF_DocPageData::FromDocument(doc.get())->GetFont(font_dict);
  ASSERT_TRUE(font);
  ASSERT_TRUE(font->IsType3Font());

  auto text_obj = std::make_unique<CPDF_TextObject>();
  text_obj->mutable_text_state().SetFont(std::move(font));
  text_obj->mutable_text_state().SetFontSize(12.0f);
  text_obj->mutable_general_state().SetFillAlpha(0.5f);
  text_obj->Transform(CFX_Matrix(1, 0, 0, 1, 100, 100));
  text_obj->SetText("Type3");

  CPDF_PageContentGenerator generator(test_page.Get());
  fxcrt::ostringstream buf;
  TestProcessText(&generator, &buf, text_obj.get());
  // CPDF_PageContentGenerator does not support Type 3 fonts.
  EXPECT_EQ("", ByteString(buf));
  EXPECT_FALSE(test_page->GetResources());
}

TEST_F(CPDFPageContentGeneratorTest, ProcessEmptyForm) {
  auto doc = std::make_unique<CPDF_TestDocument>();
  doc->CreateNewDoc();
  auto pStream =
      pdfium::MakeRetain<CPDF_Stream>(pdfium::MakeRetain<CPDF_Dictionary>());

  // Create an empty form.
  auto pTestForm = std::make_unique<CPDF_Form>(doc.get(), nullptr, pStream);
  pTestForm->ParseContent();
  ASSERT_EQ(CPDF_PageObjectHolder::ParseState::kParsed,
            pTestForm->GetParseState());

  // The generated stream for the empty form should be an empty string.
  CPDF_PageContentGenerator generator(pTestForm.get());
  fxcrt::ostringstream buf;
  EXPECT_FALSE(generator.ProcessPageObjects(&buf));
  EXPECT_EQ("", ByteString(buf));
}

TEST_F(CPDFPageContentGeneratorTest, ProcessFormWithPath) {
  auto doc = std::make_unique<CPDF_TestDocument>();
  doc->CreateNewDoc();
  static constexpr uint8_t kContents[] =
      "q 3.102 4.6700001 m 5.4500012 .28999999 "
      "l 4.2399998 3.1499999 4.65 2.98 3.456 0.24 c 3.102 4.6700001 l h f Q\n";
  auto pStream = pdfium::MakeRetain<CPDF_Stream>(
      DataVector<uint8_t>(std::begin(kContents), std::end(kContents)),
      pdfium::MakeRetain<CPDF_Dictionary>());

  // Create a form with a non-empty stream.
  auto pTestForm = std::make_unique<CPDF_Form>(doc.get(), nullptr, pStream);
  pTestForm->ParseContent();
  ASSERT_EQ(CPDF_PageObjectHolder::ParseState::kParsed,
            pTestForm->GetParseState());

  CPDF_PageContentGenerator generator(pTestForm.get());
  fxcrt::ostringstream process_buf;
  ASSERT_TRUE(generator.ProcessPageObjects(&process_buf));
  EXPECT_EQ(
      "q 3.102 4.67 m 5.4500012 .29 l 4.24 3.1499999 "
      "4.65 2.98 3.456 .24 c 3.102 4.67 l h f Q\n",
      ByteString(process_buf));
}

TEST_F(CPDFPageContentGeneratorTest, ProcessContentMarksWithProperties) {
  auto doc = std::make_unique<CPDF_TestDocument>();
  doc->CreateNewDoc();

  RetainPtr<CPDF_Dictionary> page_dict(doc->CreateNewPage(0));
  auto test_page = pdfium::MakeRetain<CPDF_Page>(doc.get(), page_dict);

  auto path_obj = CreateDirtyRectPathObject({0, 0, 10, 10});

  auto marks_dict = pdfium::MakeRetain<CPDF_Dictionary>();
  path_obj->GetContentMarks()->AddMarkWithPropertiesHolder(
      "M1", marks_dict, "Property Name With Space");

  test_page->AppendPageObject(std::move(path_obj));

  CPDF_PageContentGenerator generator(test_page.Get());
  fxcrt::ostringstream buf;
  EXPECT_TRUE(generator.ProcessPageObjects(&buf));
  ByteString content(buf);

  EXPECT_TRUE(content.Contains("/M1 /Property#20Name#20With#20Space BDC"));
}

TEST_F(CPDFPageContentGeneratorTest,
       GenerateContentWrapsStreamWithoutLeadingSave) {
  auto doc = std::make_unique<CPDF_TestDocument>();
  doc->CreateNewDoc();

  RetainPtr<CPDF_Dictionary> page_dict(doc->CreateNewPage(0));
  static constexpr ByteStringView kOriginalContents =
      "-100 Tz q 10 5 3 25 re f Q\n";
  auto original_stream =
      doc->NewIndirect<CPDF_Stream>(kOriginalContents.unsigned_span());
  page_dict->SetNewFor<CPDF_Reference>("Contents", doc.get(),
                                       original_stream->GetObjNum());

  auto test_page = pdfium::MakeRetain<CPDF_Page>(doc.get(), page_dict);
  test_page->ParseContent();
  EXPECT_THAT(GetPageObjectStreamIndexes(*test_page), ElementsAre(0));

  test_page->AppendPageObject(CreateDirtyRectPathObject({0, 0, 10, 10}));

  CPDF_PageContentGenerator generator(test_page.Get());
  generator.GenerateContent();

  RetainPtr<const CPDF_Array> contents_array =
      page_dict->GetArrayFor("Contents");
  ASSERT_TRUE(contents_array);
  // TODO(crbug.com/578639452): GenerateContent() should wrap
  // `kOriginalContents` in "q\n" and "Q\n" streams so bottom-most graphics
  // state changes do not leak into the newly appended stream.
  EXPECT_THAT(GetStreamsData(*contents_array),
              ElementsAre(kOriginalContents,
                          "q\n0 0 0 RG 0 0 0 rg 1 w 0 J 0 j\n/FXE1 gs "
                          "q 0 0 10 10 re f Q\nQ\n"));

  EXPECT_THAT(GetPageObjectStreamIndexes(*test_page), ElementsAre(0, 1));
}

TEST_F(CPDFPageContentGeneratorTest, GenerateContentBalancesUnmatchedSaves) {
  auto doc = std::make_unique<CPDF_TestDocument>();
  doc->CreateNewDoc();

  RetainPtr<CPDF_Dictionary> page_dict(doc->CreateNewPage(0));
  static constexpr ByteStringView kOriginalContents =
      "q -100 Tz q 10 5 3 25 re f Q\n";
  auto original_stream =
      doc->NewIndirect<CPDF_Stream>(kOriginalContents.unsigned_span());
  page_dict->SetNewFor<CPDF_Reference>("Contents", doc.get(),
                                       original_stream->GetObjNum());

  auto test_page = pdfium::MakeRetain<CPDF_Page>(doc.get(), page_dict);
  test_page->ParseContent();
  EXPECT_THAT(GetPageObjectStreamIndexes(*test_page), ElementsAre(0));

  test_page->AppendPageObject(CreateDirtyRectPathObject({0, 0, 10, 10}));

  CPDF_PageContentGenerator generator(test_page.Get());
  generator.GenerateContent();

  RetainPtr<const CPDF_Array> contents_array =
      page_dict->GetArrayFor("Contents");
  ASSERT_TRUE(contents_array);
  // TODO(crbug.com/578639452): GenerateContent() should append a "Q\n" stream
  // before the new stream to close the unmatched "q" operator in
  // `kOriginalContents`.
  EXPECT_THAT(GetStreamsData(*contents_array),
              ElementsAre(kOriginalContents,
                          "q\n0 0 0 RG 0 0 0 rg 1 w 0 J 0 j\n/FXE1 gs "
                          "q 0 0 10 10 re f Q\nQ\n"));

  EXPECT_THAT(GetPageObjectStreamIndexes(*test_page), ElementsAre(0, 1));
}

TEST_F(CPDFPageContentGeneratorTest,
       GenerateContentBalancesUnmatchedSavesWithCTM) {
  auto doc = std::make_unique<CPDF_TestDocument>();
  doc->CreateNewDoc();

  RetainPtr<CPDF_Dictionary> page_dict(doc->CreateNewPage(0));
  static constexpr ByteStringView kStream0 =
      "q 1 0 0 1 50 50 cm 10 5 3 25 re f\n";
  static constexpr ByteStringView kStream1 = "30 30 10 10 re f\n";
  RetainPtr<CPDF_Array> contents =
      CreateContentsArray(doc.get(), {kStream0, kStream1});
  page_dict->SetNewFor<CPDF_Reference>("Contents", doc.get(),
                                       contents->GetObjNum());

  auto test_page = pdfium::MakeRetain<CPDF_Page>(doc.get(), page_dict);
  test_page->ParseContent();
  ASSERT_THAT(GetPageObjectStreamIndexes(*test_page), ElementsAre(0, 1));

  test_page->AppendPageObject(CreateDirtyRectPathObject({0, 0, 10, 10}));

  {
    CPDF_PageContentGenerator generator(test_page.Get());
    generator.GenerateContent();
  }

  RetainPtr<const CPDF_Array> contents_array =
      page_dict->GetArrayFor("Contents");
  ASSERT_TRUE(contents_array);
  // TODO(crbug.com/578639452): GenerateContent() should append a "Q\n" stream
  // at index 2 to close the unmatched "q" operator and restore the CTM to
  // identity before appending the new stream.
  EXPECT_THAT(
      GetStreamsData(*contents_array),
      ElementsAre(kStream0, kStream1,
                  "q\n1 0 0 1 -50 -50 cm\n0 0 0 RG 0 0 0 rg 1 w 0 J 0 j\n"
                  "/FXE1 gs q 0 0 10 10 re f Q\nQ\n"));

  // Stream 1 has no CTM operators of its own, so its end CTM must still match
  // stream 0's CTM even after a "Q\n" stream is appended at index 2.
  const CFX_Matrix expected_ctm(1, 0, 0, 1, 50, 50);
  EXPECT_EQ(expected_ctm, test_page->GetCTMAtEndOfStream(0));
  EXPECT_EQ(expected_ctm, test_page->GetCTMAtEndOfStream(1));
  // TODO(crbug.com/578639452): Once a "Q\n" stream is appended at index 2, its
  // end CTM should be the identity matrix instead of `expected_ctm`.
  EXPECT_EQ(expected_ctm, test_page->GetCTMAtEndOfStream(2));

  // Regenerating stream 1 must invert `expected_ctm` inside its own `q ... Q`,
  // without emitting a trailing `cm` operator after `Q`.
  test_page->GetPageObjectByIndex(1)->SetDirty(true);
  {
    CPDF_PageContentGenerator generator(test_page.Get());
    generator.GenerateContent();
  }

  // TODO(crbug.com/578639452): Should be 4 streams with "Q\n" at index 2 and
  // the new object's stream (without inverse `cm`) at index 3.
  EXPECT_THAT(
      GetStreamsData(*contents_array),
      ElementsAre(
          kStream0,
          "q\n1 0 0 1 -50 -50 cm\n0 0 0 RG 0 0 0 rg 1 w 0 J 0 j\n/FXE1 gs "
          "q 0 0 0 rg 0 0 0 RG 1 0 0 1 50 50 cm 30 30 10 10 re f Q\nQ\n",
          "q\n1 0 0 1 -50 -50 cm\n0 0 0 RG 0 0 0 rg 1 w 0 J 0 j\n/FXE1 gs "
          "q 0 0 10 10 re f Q\nQ\n"));
}

TEST_F(CPDFPageContentGeneratorTest,
       GenerateContentRemovesStreamAndAddsNewObject) {
  auto doc = std::make_unique<CPDF_TestDocument>();
  doc->CreateNewDoc();

  RetainPtr<CPDF_Dictionary> page_dict(doc->CreateNewPage(0));
  static constexpr ByteStringView kStream0 = "q 10 5 3 25 re f Q\n";
  static constexpr ByteStringView kStream1 = "-100 Tz 30 30 10 10 re f\n";
  RetainPtr<CPDF_Array> contents =
      CreateContentsArray(doc.get(), {kStream0, kStream1});
  page_dict->SetNewFor<CPDF_Reference>("Contents", doc.get(),
                                       contents->GetObjNum());

  auto test_page = pdfium::MakeRetain<CPDF_Page>(doc.get(), page_dict);
  test_page->ParseContent();
  ASSERT_THAT(GetPageObjectStreamIndexes(*test_page), ElementsAre(0, 1));

  // Remove the only object from stream 0 so stream 0 will be deleted, and add
  // a new streamless object in the same GenerateContent() call.
  ASSERT_TRUE(test_page->RemovePageObject(test_page->GetPageObjectByIndex(0)));

  test_page->AppendPageObject(CreateDirtyRectPathObject({0, 0, 10, 10}));

  CPDF_PageContentGenerator generator(test_page.Get());
  generator.GenerateContent();

  RetainPtr<const CPDF_Array> contents_array =
      page_dict->GetArrayFor("Contents");
  ASSERT_TRUE(contents_array);
  // TODO(crbug.com/578639452): Deleting stream 0 makes `kStream1` (which lacks
  // a leading "q") the first stream. GenerateContent() should wrap `kStream1`
  // in "q\n" and "Q\n" streams before appending the newly added object's
  // stream.
  EXPECT_THAT(GetStreamsData(*contents_array),
              ElementsAre(kStream1,
                          "q\n0 0 0 RG 0 0 0 rg 1 w 0 J 0 j\n/FXE1 gs "
                          "q 0 0 10 10 re f Q\nQ\n"));

  EXPECT_THAT(GetPageObjectStreamIndexes(*test_page), ElementsAre(0, 1));
}

TEST_F(CPDFPageContentGeneratorTest,
       GenerateContentInactiveObjectInRemovedStream) {
  auto doc = std::make_unique<CPDF_TestDocument>();
  doc->CreateNewDoc();

  RetainPtr<CPDF_Dictionary> page_dict(doc->CreateNewPage(0));
  static constexpr ByteStringView kStream0 = "-100 Tz 10 5 3 25 re f\n";
  static constexpr ByteStringView kStream1 = "q 30 30 10 10 re f Q\n";
  RetainPtr<CPDF_Array> contents =
      CreateContentsArray(doc.get(), {kStream0, kStream1});
  page_dict->SetNewFor<CPDF_Reference>("Contents", doc.get(),
                                       contents->GetObjNum());

  auto test_page = pdfium::MakeRetain<CPDF_Page>(doc.get(), page_dict);
  test_page->ParseContent();
  ASSERT_THAT(GetPageObjectStreamIndexes(*test_page), ElementsAre(0, 1));

  // Deactivate the sole object in stream 1 so stream 1 is removed, and append
  // a new streamless object in the same GenerateContent() call.
  test_page->GetPageObjectByIndex(1)->SetIsActive(false);

  test_page->AppendPageObject(CreateDirtyRectPathObject({0, 0, 10, 10}));

  {
    CPDF_PageContentGenerator generator(test_page.Get());
    generator.GenerateContent();
  }

  RetainPtr<const CPDF_Array> contents_array =
      page_dict->GetArrayFor("Contents");
  ASSERT_TRUE(contents_array);
  // TODO(crbug.com/578639452): GenerateContent() should wrap `kStream0` in
  // "q\n" and "Q\n" streams before appending the new stream, without letting
  // the inactive object from removed stream 1 clobber index 0's graphics state.
  EXPECT_THAT(GetStreamsData(*contents_array),
              ElementsAre(kStream0,
                          "q\n0 0 0 RG 0 0 0 rg 1 w 0 J 0 j\n/FXE1 gs "
                          "q 0 0 10 10 re f Q\nQ\n"));

  // TODO(crbug.com/578639452): ExecuteScheduledRemovals() uses `operator[]` on
  // `stream_index_mapping`, mapping the inactive object from removed stream 1
  // to index 0 instead of `CPDF_PageObject::kNoContentStream`.
  ASSERT_THAT(GetPageObjectStreamIndexes(*test_page), ElementsAre(0, 0, 1));

  // Reactivate the object whose stream was removed and regenerate.
  test_page->GetPageObjectByIndex(1)->SetIsActive(true);
  {
    CPDF_PageContentGenerator generator(test_page.Get());
    generator.GenerateContent();
  }

  // TODO(crbug.com/578639452): Reactivating the object should append it in a
  // new stream instead of regenerating stream 0 (which would also overwrite a
  // prepended "q\n" stream once graphics state balancing is enabled).
  EXPECT_THAT(GetStreamsData(*contents_array),
              ElementsAre("q\n0 0 0 RG 0 0 0 rg 1 w 0 J 0 j\n/FXE1 gs "
                          "q 0 0 0 rg 0 0 0 RG 10 5 3 25 re f Q\n"
                          "q 0 0 0 rg 0 0 0 RG 30 30 10 10 re f Q\nQ\n",
                          "q\n0 0 0 RG 0 0 0 rg 1 w 0 J 0 j\n/FXE1 gs "
                          "q 0 0 10 10 re f Q\nQ\n"));
  EXPECT_THAT(GetPageObjectStreamIndexes(*test_page), ElementsAre(0, 0, 1));
}

TEST_F(CPDFPageContentGeneratorTest,
       GenerateContentWrapsStreamWithBottomLevelOpAfterRestore) {
  auto doc = std::make_unique<CPDF_TestDocument>();
  doc->CreateNewDoc();

  RetainPtr<CPDF_Dictionary> page_dict(doc->CreateNewPage(0));
  static constexpr ByteStringView kOriginalContents =
      "q 10 5 3 25 re f Q -100 Tz\n";
  auto original_stream =
      doc->NewIndirect<CPDF_Stream>(kOriginalContents.unsigned_span());
  page_dict->SetNewFor<CPDF_Reference>("Contents", doc.get(),
                                       original_stream->GetObjNum());

  auto test_page = pdfium::MakeRetain<CPDF_Page>(doc.get(), page_dict);
  test_page->ParseContent();
  EXPECT_THAT(GetPageObjectStreamIndexes(*test_page), ElementsAre(0));

  test_page->AppendPageObject(CreateDirtyRectPathObject({0, 0, 10, 10}));

  CPDF_PageContentGenerator generator(test_page.Get());
  generator.GenerateContent();

  RetainPtr<const CPDF_Array> contents_array =
      page_dict->GetArrayFor("Contents");
  ASSERT_TRUE(contents_array);
  // TODO(crbug.com/578639452): Even though `kOriginalContents` starts with
  // "q", "-100 Tz" modifies the bottom-level graphics state after "Q".
  // GenerateContent() should wrap `kOriginalContents` in "q\n" and "Q\n"
  // streams before appending the new stream.
  EXPECT_THAT(GetStreamsData(*contents_array),
              ElementsAre(kOriginalContents,
                          "q\n0 0 0 RG 0 0 0 rg 1 w 0 J 0 j\n/FXE1 gs "
                          "q 0 0 10 10 re f Q\nQ\n"));

  EXPECT_THAT(GetPageObjectStreamIndexes(*test_page), ElementsAre(0, 1));
}

TEST_F(CPDFPageContentGeneratorTest,
       GenerateContentWrapsSubsequentStreamWithBottomLevelOp) {
  auto doc = std::make_unique<CPDF_TestDocument>();
  doc->CreateNewDoc();

  RetainPtr<CPDF_Dictionary> page_dict(doc->CreateNewPage(0));
  static constexpr ByteStringView kStream0 = "q 10 5 3 25 re f Q\n";
  static constexpr ByteStringView kStream1 = "-100 Tz 30 30 10 10 re f\n";
  RetainPtr<CPDF_Array> contents =
      CreateContentsArray(doc.get(), {kStream0, kStream1});
  page_dict->SetNewFor<CPDF_Reference>("Contents", doc.get(),
                                       contents->GetObjNum());

  auto test_page = pdfium::MakeRetain<CPDF_Page>(doc.get(), page_dict);
  test_page->ParseContent();
  EXPECT_THAT(GetPageObjectStreamIndexes(*test_page), ElementsAre(0, 1));

  test_page->AppendPageObject(CreateDirtyRectPathObject({0, 0, 10, 10}));

  CPDF_PageContentGenerator generator(test_page.Get());
  generator.GenerateContent();

  RetainPtr<const CPDF_Array> contents_array =
      page_dict->GetArrayFor("Contents");
  ASSERT_TRUE(contents_array);
  // TODO(crbug.com/578639452): Even though `kStream0` starts with "q" and is
  // balanced, `kStream1` runs at stack depth 0. GenerateContent() should wrap
  // the existing streams in "q\n" and "Q\n" streams before appending the new
  // stream.
  EXPECT_THAT(GetStreamsData(*contents_array),
              ElementsAre(kStream0, kStream1,
                          "q\n0 0 0 RG 0 0 0 rg 1 w 0 J 0 j\n/FXE1 gs "
                          "q 0 0 10 10 re f Q\nQ\n"));

  EXPECT_THAT(GetPageObjectStreamIndexes(*test_page), ElementsAre(0, 1, 2));
}

TEST_F(CPDFPageContentGeneratorTest,
       GenerateContentBalancesRestoreThenSaveAfterRemovingSaveStream) {
  auto doc = std::make_unique<CPDF_TestDocument>();
  doc->CreateNewDoc();

  RetainPtr<CPDF_Dictionary> page_dict(doc->CreateNewPage(0));
  static constexpr ByteStringView kStream0 = "q 10 5 3 25 re f\n";
  static constexpr ByteStringView kStream1 = "q Q Q q 30 30 10 10 re f\n";
  RetainPtr<CPDF_Array> contents =
      CreateContentsArray(doc.get(), {kStream0, kStream1});
  page_dict->SetNewFor<CPDF_Reference>("Contents", doc.get(),
                                       contents->GetObjNum());

  auto test_page = pdfium::MakeRetain<CPDF_Page>(doc.get(), page_dict);
  test_page->ParseContent();
  ASSERT_THAT(GetPageObjectStreamIndexes(*test_page), ElementsAre(0, 1));

  // Remove stream 0's unmatched "q" so stream 1's second "Q" becomes a no-op
  // and its trailing "q" remains unmatched.
  ASSERT_TRUE(test_page->RemovePageObject(test_page->GetPageObjectByIndex(0)));

  test_page->AppendPageObject(CreateDirtyRectPathObject({0, 0, 10, 10}));

  CPDF_PageContentGenerator generator(test_page.Get());
  generator.GenerateContent();

  RetainPtr<const CPDF_Array> contents_array =
      page_dict->GetArrayFor("Contents");
  ASSERT_TRUE(contents_array);
  // TODO(crbug.com/578639452): After removing stream 0, `kStream1` leaves 1
  // unmatched "q" (its second "Q" runs on an empty stack). GenerateContent()
  // should append a "Q\n" stream before the new stream.
  EXPECT_THAT(GetStreamsData(*contents_array),
              ElementsAre(kStream1,
                          "q\n0 0 0 RG 0 0 0 rg 1 w 0 J 0 j\n/FXE1 gs "
                          "q 0 0 10 10 re f Q\nQ\n"));

  EXPECT_THAT(GetPageObjectStreamIndexes(*test_page), ElementsAre(0, 1));
}

TEST_F(CPDFPageContentGeneratorTest,
       GenerateContentPrependsSaveBeforeExcessRestore) {
  auto doc = std::make_unique<CPDF_TestDocument>();
  doc->CreateNewDoc();

  RetainPtr<CPDF_Dictionary> page_dict(doc->CreateNewPage(0));
  static constexpr ByteStringView kOriginalContents =
      "-100 Tz 10 5 3 25 re f Q\n";
  auto original_stream =
      doc->NewIndirect<CPDF_Stream>(kOriginalContents.unsigned_span());
  page_dict->SetNewFor<CPDF_Reference>("Contents", doc.get(),
                                       original_stream->GetObjNum());

  auto test_page = pdfium::MakeRetain<CPDF_Page>(doc.get(), page_dict);
  test_page->ParseContent();
  EXPECT_THAT(GetPageObjectStreamIndexes(*test_page), ElementsAre(0));

  test_page->AppendPageObject(CreateDirtyRectPathObject({0, 0, 10, 10}));

  CPDF_PageContentGenerator generator(test_page.Get());
  generator.GenerateContent();

  RetainPtr<const CPDF_Array> contents_array =
      page_dict->GetArrayFor("Contents");
  ASSERT_TRUE(contents_array);
  // TODO(crbug.com/578639452): GenerateContent() should prepend "q\n" before
  // `kOriginalContents`, and should not append an extra "Q\n" because the
  // trailing "Q" in `kOriginalContents` already pops the prepended "q\n".
  EXPECT_THAT(GetStreamsData(*contents_array),
              ElementsAre(kOriginalContents,
                          "q\n0 0 0 RG 0 0 0 rg 1 w 0 J 0 j\n/FXE1 gs "
                          "q 0 0 10 10 re f Q\nQ\n"));

  EXPECT_THAT(GetPageObjectStreamIndexes(*test_page), ElementsAre(0, 1));
}

TEST_F(CPDFPageContentGeneratorTest,
       GenerateContentRemovesMultipleStreamsBeforeCTM) {
  auto doc = std::make_unique<CPDF_TestDocument>();
  doc->CreateNewDoc();

  RetainPtr<CPDF_Dictionary> page_dict(doc->CreateNewPage(0));
  static constexpr ByteStringView kStream0 = "q 10 5 3 25 re f Q\n";
  static constexpr ByteStringView kStream1 = "q 20 5 3 25 re f Q\n";
  static constexpr ByteStringView kStream2 =
      "q 1 0 0 1 50 50 cm 30 30 10 10 re f\n";
  RetainPtr<CPDF_Array> contents =
      CreateContentsArray(doc.get(), {kStream0, kStream1, kStream2});
  page_dict->SetNewFor<CPDF_Reference>("Contents", doc.get(),
                                       contents->GetObjNum());

  auto test_page = pdfium::MakeRetain<CPDF_Page>(doc.get(), page_dict);
  test_page->ParseContent();
  ASSERT_THAT(GetPageObjectStreamIndexes(*test_page), ElementsAre(0, 1, 2));

  // Remove the objects from streams 0 and 1 so both streams are deleted before
  // stream 2, leaving stream 2 at index 0.
  ASSERT_TRUE(test_page->RemovePageObject(test_page->GetPageObjectByIndex(0)));
  ASSERT_TRUE(test_page->RemovePageObject(test_page->GetPageObjectByIndex(0)));

  test_page->AppendPageObject(CreateDirtyRectPathObject({0, 0, 10, 10}));

  CPDF_PageContentGenerator generator(test_page.Get());
  generator.GenerateContent();

  RetainPtr<const CPDF_Array> contents_array =
      page_dict->GetArrayFor("Contents");
  ASSERT_TRUE(contents_array);
  // TODO(crbug.com/578639452): GenerateContent() should re-index `all_ctms_`
  // when streams 0 and 1 are removed and append a "Q\n" stream at index 1 to
  // close the unmatched "q" in `kStream2`, so the new stream at index 2 does
  // not emit an inverse `cm`.
  EXPECT_THAT(GetStreamsData(*contents_array),
              ElementsAre(kStream2,
                          "q\n1 0 0 1 -50 -50 cm\n0 0 0 RG 0 0 0 rg 1 w 0 J 0 "
                          "j\n/FXE1 gs q 0 0 10 10 re f Q\nQ\n"));

  constexpr CFX_Matrix kExpectedCtm(1, 0, 0, 1, 50, 50);
  // TODO(crbug.com/578639452): Re-indexing `all_ctms_` should leave index 0
  // with `kExpectedCtm` (currently indexes 0 and 1 still hold identity from
  // removed streams 0 and 1, and index 2 holds stale `kExpectedCtm`) and
  // `kNoContentStream` with identity after the appended "Q\n" stream.
  EXPECT_EQ(CFX_Matrix(), test_page->GetCTMAtEndOfStream(0));
  EXPECT_EQ(CFX_Matrix(), test_page->GetCTMAtEndOfStream(1));
  EXPECT_EQ(kExpectedCtm, test_page->GetCTMAtEndOfStream(2));
  EXPECT_EQ(kExpectedCtm, test_page->GetCTMAtBeginningOfStream(
                              CPDF_PageObject::kNoContentStream));

  EXPECT_THAT(GetPageObjectStreamIndexes(*test_page), ElementsAre(0, 1));
}
