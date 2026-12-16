// Copyright 2026 The PDFium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "core/fpdfdoc/cpdf_generateap.h"

#include <optional>
#include <utility>

#include "constants/annotation_common.h"
#include "constants/catalog.h"
#include "constants/form_fields.h"
#include "core/fpdfapi/page/test_with_page_module.h"
#include "core/fpdfapi/parser/cpdf_dictionary.h"
#include "core/fpdfapi/parser/cpdf_name.h"
#include "core/fpdfapi/parser/cpdf_reference.h"
#include "core/fpdfapi/parser/cpdf_stream.h"
#include "core/fpdfapi/parser/cpdf_stream_acc.h"
#include "core/fpdfapi/parser/cpdf_string.h"
#include "core/fpdfapi/parser/cpdf_test_document.h"
#include "core/fpdfdoc/cpdf_defaultappearance.h"
#include "core/fxcrt/bytestring.h"
#include "core/fxcrt/fx_coordinates.h"
#include "core/fxcrt/retain_ptr.h"
#include "core/fxge/cfx_color.h"
#include "testing/gtest/include/gtest/gtest.h"

namespace {

constexpr char kDecodedFontAlias[] = "My Font#41";
constexpr char kEncodedFontAlias[] = "My#20Font#2341";
constexpr char kDefaultAppearance[] = "/My#20Font#2341 12 Tf 0 g";

void AddAcroFormFont(CPDF_Document* doc, const ByteString& alias) {
  RetainPtr<CPDF_Dictionary> root = doc->GetMutableRoot();
  ASSERT_TRUE(root);
  auto acroform = root->SetNewFor<CPDF_Dictionary>(pdfium::catalog::kAcroForm);
  auto dr = acroform->SetNewFor<CPDF_Dictionary>("DR");
  auto fonts = dr->SetNewFor<CPDF_Dictionary>("Font");
  auto font_dict = doc->NewIndirect<CPDF_Dictionary>();
  font_dict->SetNewFor<CPDF_Name>("Type", "Font");
  font_dict->SetNewFor<CPDF_Name>("Subtype", "Type1");
  font_dict->SetNewFor<CPDF_Name>("BaseFont", "Helvetica");
  fonts->SetNewFor<CPDF_Reference>(alias, doc, font_dict->GetObjNum());
}

ByteString GetNormalAppearanceStream(const CPDF_Dictionary* annot_dict) {
  RetainPtr<const CPDF_Dictionary> ap_dict =
      annot_dict->GetDictFor(pdfium::annotation::kAP);
  if (!ap_dict) {
    return ByteString();
  }
  RetainPtr<const CPDF_Stream> stream = ap_dict->GetStreamFor("N");
  if (!stream) {
    return ByteString();
  }
  auto acc = pdfium::MakeRetain<CPDF_StreamAcc>(std::move(stream));
  acc->LoadAllDataFiltered();
  return ByteString(ByteStringView(acc->GetSpan()));
}

}  // namespace

using CPDFGenerateAPTest = TestWithPageModule;

TEST_F(CPDFGenerateAPTest, GenerateFormAPEncodesFontName) {
  CPDF_TestDocument doc;
  doc.CreateNewDoc();
  AddAcroFormFont(&doc, kDecodedFontAlias);

  auto annot_dict = doc.NewIndirect<CPDF_Dictionary>();
  annot_dict->SetNewFor<CPDF_Name>(pdfium::annotation::kSubtype, "Widget");
  annot_dict->SetRectFor(pdfium::annotation::kRect,
                         CFX_FloatRect(0, 0, 100, 20));
  annot_dict->SetNewFor<CPDF_String>(pdfium::form_fields::kDA,
                                     kDefaultAppearance);
  annot_dict->SetNewFor<CPDF_String>(pdfium::form_fields::kV, "Hello");

  CPDF_GenerateAP::GenerateFormAP(&doc, annot_dict.Get(),
                                  CPDF_GenerateAP::kTextField);

  ByteString content = GetNormalAppearanceStream(annot_dict.Get());
  EXPECT_TRUE(content.Contains(
      ByteString({'/', kEncodedFontAlias, " 12 Tf\n"}).AsStringView()));
}

TEST_F(CPDFGenerateAPTest, GenerateFreeTextAPEncodesFontName) {
  CPDF_TestDocument doc;
  doc.CreateNewDoc();
  AddAcroFormFont(&doc, kDecodedFontAlias);

  auto annot_dict = doc.NewIndirect<CPDF_Dictionary>();
  annot_dict->SetNewFor<CPDF_Name>(pdfium::annotation::kSubtype, "FreeText");
  annot_dict->SetRectFor(pdfium::annotation::kRect,
                         CFX_FloatRect(0, 0, 100, 20));
  annot_dict->SetNewFor<CPDF_String>(pdfium::form_fields::kDA,
                                     kDefaultAppearance);
  annot_dict->SetNewFor<CPDF_String>(pdfium::annotation::kContents, "Hello");

  ASSERT_TRUE(CPDF_GenerateAP::GenerateAnnotAP(&doc, annot_dict.Get(),
                                               CPDF_Annot::Subtype::FREETEXT));

  ByteString content = GetNormalAppearanceStream(annot_dict.Get());
  EXPECT_TRUE(content.Contains(
      ByteString({'/', kEncodedFontAlias, " 12 Tf\n"}).AsStringView()));
}

TEST_F(CPDFGenerateAPTest, GenerateDefaultAppearanceWithColorEncodesFontName) {
  CPDF_TestDocument doc;
  doc.CreateNewDoc();

  auto annot_dict = doc.NewIndirect<CPDF_Dictionary>();
  annot_dict->SetNewFor<CPDF_String>(pdfium::form_fields::kDA,
                                     kDefaultAppearance);

  ASSERT_TRUE(CPDF_GenerateAP::GenerateDefaultAppearanceWithColor(
      &doc, annot_dict.Get(), CFX_Color::MakeRGB(1.0f, 0.0f, 0.0f)));

  ByteString da = annot_dict->GetByteStringFor(pdfium::form_fields::kDA);
  EXPECT_TRUE(da.Contains(
      ByteString({'/', kEncodedFontAlias, " 12 Tf\n"}).AsStringView()));

  std::optional<CPDF_DefaultAppearance::FontNameAndSize> font =
      CPDF_DefaultAppearance(da).GetFont();
  ASSERT_TRUE(font.has_value());
  EXPECT_EQ(kDecodedFontAlias, font->name);
  EXPECT_FLOAT_EQ(12.0f, font->size);
}
