// Copyright 2026 The PDFium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "fpdfsdk/cpdfsdk_appstream.h"

#include <utility>

#include "constants/annotation_common.h"
#include "constants/appearance.h"
#include "constants/catalog.h"
#include "constants/form_fields.h"
#include "constants/form_flags.h"
#include "constants/page_object.h"
#include "core/fpdfapi/page/cpdf_page.h"
#include "core/fpdfapi/page/test_with_page_module.h"
#include "core/fpdfapi/parser/cpdf_array.h"
#include "core/fpdfapi/parser/cpdf_dictionary.h"
#include "core/fpdfapi/parser/cpdf_document.h"
#include "core/fpdfapi/parser/cpdf_name.h"
#include "core/fpdfapi/parser/cpdf_number.h"
#include "core/fpdfapi/parser/cpdf_reference.h"
#include "core/fpdfapi/parser/cpdf_stream.h"
#include "core/fpdfapi/parser/cpdf_stream_acc.h"
#include "core/fpdfapi/parser/cpdf_string.h"
#include "core/fpdfapi/parser/cpdf_test_document.h"
#include "core/fpdfdoc/cpdf_apsettings.h"
#include "core/fxcrt/bytestring.h"
#include "core/fxcrt/fx_coordinates.h"
#include "core/fxcrt/retain_ptr.h"
#include "fpdfsdk/cpdfsdk_formfillenvironment.h"
#include "fpdfsdk/cpdfsdk_pageview.h"
#include "fpdfsdk/cpdfsdk_widget.h"
#include "testing/gtest/include/gtest/gtest.h"

namespace {

ByteString GetStreamContents(RetainPtr<const CPDF_Stream> stream) {
  auto acc = pdfium::MakeRetain<CPDF_StreamAcc>(std::move(stream));
  acc->LoadAllDataFiltered();
  return ByteString(ByteStringView(acc->GetSpan()));
}

RetainPtr<CPDF_Dictionary> CreatePageWithWidget(
    CPDF_Document* doc,
    RetainPtr<CPDF_Dictionary> acroform,
    RetainPtr<CPDF_Dictionary> widget_dict) {
  auto fields = acroform->SetNewFor<CPDF_Array>("Fields");
  fields->AppendNew<CPDF_Reference>(doc, widget_dict->GetObjNum());

  RetainPtr<CPDF_Dictionary> page_dict = doc->CreateNewPage(0);
  page_dict->SetRectFor(pdfium::page_object::kMediaBox,
                        CFX_FloatRect(0, 0, 200, 200));
  auto annots = page_dict->SetNewFor<CPDF_Array>("Annots");
  annots->AppendNew<CPDF_Reference>(doc, widget_dict->GetObjNum());
  widget_dict->SetNewFor<CPDF_Reference>(pdfium::annotation::kP, doc,
                                         page_dict->GetObjNum());
  return page_dict;
}

}  // namespace

using CPDFSDKAppStreamTest = TestWithPageModule;

TEST_F(CPDFSDKAppStreamTest, SetAsTextFieldEncodesFontAlias) {
  static constexpr char kDecodedFontAlias[] = "My Font#41";

  CPDF_TestDocument doc;
  doc.CreateNewDoc();
  RetainPtr<CPDF_Dictionary> root = doc.GetMutableRoot();
  ASSERT_TRUE(root);

  auto acroform = root->SetNewFor<CPDF_Dictionary>(pdfium::catalog::kAcroForm);
  auto dr = acroform->SetNewFor<CPDF_Dictionary>("DR");
  auto fonts = dr->SetNewFor<CPDF_Dictionary>("Font");
  auto font_dict = doc.NewIndirect<CPDF_Dictionary>();
  font_dict->SetNewFor<CPDF_Name>("Type", "Font");
  font_dict->SetNewFor<CPDF_Name>("Subtype", "Type1");
  font_dict->SetNewFor<CPDF_Name>("BaseFont", "Helvetica");
  fonts->SetNewFor<CPDF_Reference>(kDecodedFontAlias, &doc,
                                   font_dict->GetObjNum());

  auto widget_dict = doc.NewIndirect<CPDF_Dictionary>();
  widget_dict->SetNewFor<CPDF_Name>(pdfium::annotation::kType, "Annot");
  widget_dict->SetNewFor<CPDF_Name>(pdfium::annotation::kSubtype, "Widget");
  widget_dict->SetNewFor<CPDF_Name>(pdfium::form_fields::kFT,
                                    pdfium::form_fields::kTx);
  widget_dict->SetNewFor<CPDF_String>(pdfium::form_fields::kT, "field");
  widget_dict->SetRectFor(pdfium::annotation::kRect,
                          CFX_FloatRect(0, 0, 100, 20));
  widget_dict->SetNewFor<CPDF_String>(pdfium::form_fields::kDA,
                                      "/My#20Font#2341 12 Tf 0 g");
  RetainPtr<CPDF_Dictionary> page_dict =
      CreatePageWithWidget(&doc, std::move(acroform), widget_dict);

  auto page = pdfium::MakeRetain<CPDF_Page>(&doc, std::move(page_dict));
  CPDFSDK_FormFillEnvironment env(&doc, nullptr);
  CPDFSDK_PageView* page_view = env.GetOrCreatePageView(page.Get());
  ASSERT_TRUE(page_view);
  CPDFSDK_Widget* widget =
      ToCPDFSDKWidget(page_view->GetAnnotByDict(widget_dict.Get()));
  ASSERT_TRUE(widget);

  RetainPtr<CPDF_Dictionary> ap_dict =
      widget_dict->GetOrCreateDictFor(pdfium::annotation::kAP);
  CPDFSDK_AppStream app_stream(widget, ap_dict.Get());
  app_stream.SetAsTextField(L"Hello");

  RetainPtr<const CPDF_Stream> stream = ap_dict->GetStreamFor("N");
  ASSERT_TRUE(stream);
  ByteString content = GetStreamContents(stream);
  EXPECT_TRUE(content.Contains("/My#20Font#2341 12 Tf\n"));

  RetainPtr<const CPDF_Dictionary> stream_fonts =
      stream->GetDict()->GetDictFor("Resources")->GetDictFor("Font");
  ASSERT_TRUE(stream_fonts);
  EXPECT_TRUE(stream_fonts->KeyExist(kDecodedFontAlias));
}

TEST_F(CPDFSDKAppStreamTest, SetAsPushButtonEncodesIconAlias) {
  static constexpr char kDecodedIconAlias[] = "My Icon#41";

  CPDF_TestDocument doc;
  doc.CreateNewDoc();
  RetainPtr<CPDF_Dictionary> root = doc.GetMutableRoot();
  ASSERT_TRUE(root);

  auto acroform = root->SetNewFor<CPDF_Dictionary>(pdfium::catalog::kAcroForm);
  auto icon_dict = doc.New<CPDF_Dictionary>();
  icon_dict->SetNewFor<CPDF_Name>("Type", "XObject");
  icon_dict->SetNewFor<CPDF_Name>("Subtype", "Form");
  icon_dict->SetRectFor("BBox", CFX_FloatRect(0, 0, 50, 50));
  icon_dict->SetMatrixFor("Matrix", CFX_Matrix());
  icon_dict->SetNewFor<CPDF_Name>("Name", kDecodedIconAlias);
  auto icon_stream = doc.NewIndirect<CPDF_Stream>(std::move(icon_dict));

  auto widget_dict = doc.NewIndirect<CPDF_Dictionary>();
  widget_dict->SetNewFor<CPDF_Name>(pdfium::annotation::kType, "Annot");
  widget_dict->SetNewFor<CPDF_Name>(pdfium::annotation::kSubtype, "Widget");
  widget_dict->SetNewFor<CPDF_Name>(pdfium::form_fields::kFT,
                                    pdfium::form_fields::kBtn);
  widget_dict->SetNewFor<CPDF_Number>(
      pdfium::form_fields::kFf,
      static_cast<int>(pdfium::form_flags::kButtonPushbutton));
  widget_dict->SetNewFor<CPDF_String>(pdfium::form_fields::kT, "button");
  widget_dict->SetRectFor(pdfium::annotation::kRect,
                          CFX_FloatRect(0, 0, 100, 100));
  auto mk_dict = widget_dict->SetNewFor<CPDF_Dictionary>("MK");
  mk_dict->SetNewFor<CPDF_Number>(
      "TP", static_cast<int>(CPDF_ApSettings::TextPosition::kIcon));
  mk_dict->SetNewFor<CPDF_Reference>(pdfium::appearance::kI, &doc,
                                     icon_stream->GetObjNum());
  RetainPtr<CPDF_Dictionary> page_dict =
      CreatePageWithWidget(&doc, std::move(acroform), widget_dict);

  auto page = pdfium::MakeRetain<CPDF_Page>(&doc, std::move(page_dict));
  CPDFSDK_FormFillEnvironment env(&doc, nullptr);
  CPDFSDK_PageView* page_view = env.GetOrCreatePageView(page.Get());
  ASSERT_TRUE(page_view);
  CPDFSDK_Widget* widget =
      ToCPDFSDKWidget(page_view->GetAnnotByDict(widget_dict.Get()));
  ASSERT_TRUE(widget);

  RetainPtr<CPDF_Dictionary> ap_dict =
      widget_dict->GetOrCreateDictFor(pdfium::annotation::kAP);
  CPDFSDK_AppStream app_stream(widget, ap_dict.Get());
  app_stream.SetAsPushButton();

  RetainPtr<const CPDF_Stream> stream = ap_dict->GetStreamFor("N");
  ASSERT_TRUE(stream);
  ByteString content = GetStreamContents(stream);
  EXPECT_TRUE(content.Contains("/My#20Icon#2341 Do\n"));

  RetainPtr<const CPDF_Dictionary> stream_xobjects =
      stream->GetDict()->GetDictFor("Resources")->GetDictFor("XObject");
  ASSERT_TRUE(stream_xobjects);
  EXPECT_TRUE(stream_xobjects->KeyExist(kDecodedIconAlias));
}
