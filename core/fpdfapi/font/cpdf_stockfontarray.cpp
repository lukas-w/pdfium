// Copyright 2017 The PDFium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

// Original code copyright 2014 Foxit Software Inc. http://www.foxitsoftware.com

#include "core/fpdfapi/font/cpdf_stockfontarray.h"

#include <utility>

#include "core/fpdfapi/font/cpdf_font.h"
#include "core/fpdfapi/parser/cpdf_dictionary.h"
#include "core/fxcrt/check_op.h"
#include "core/fxcrt/numerics/safe_conversions.h"

CPDF_StockFontArray::CPDF_StockFontArray() = default;

CPDF_StockFontArray::~CPDF_StockFontArray() {
  for (const RetainPtr<CPDF_Font>& font : stock_fonts_) {
    if (font) {
      // Ensure `font`'s dict is cleared before releasing what may be the last
      // reference to it.
      RetainPtr<CPDF_Dictionary> destroy = font->GetMutableFontDict();
      font->ClearFontDict();
    }
  }
}

RetainPtr<CPDF_Font> CPDF_StockFontArray::GetFont(
    CFX_StandardFont::Index index) const {
  CHECK_LT(pdfium::strict_cast<size_t>(index), stock_fonts_.size());
  return stock_fonts_[index];
}

void CPDF_StockFontArray::SetFont(CFX_StandardFont::Index index,
                                  RetainPtr<CPDF_Font> font) {
  if (pdfium::strict_cast<size_t>(index) < stock_fonts_.size()) {
    stock_fonts_[index] = std::move(font);
  }
}
