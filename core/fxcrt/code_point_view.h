// Copyright 2023 The PDFium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef CORE_FXCRT_CODE_POINT_VIEW_H_
#define CORE_FXCRT_CODE_POINT_VIEW_H_

#include "core/fxcrt/check_op.h"
#include "core/fxcrt/string_view_template.h"
#include "core/fxcrt/utf16.h"

namespace pdfium {

// A view over a `WideStringView` suitable for iterating by Unicode code point
// using a range-based `for` loop, decoding any UTF-16 surrogate pairs.
class CodePointView final {
 public:
  class Iterator {
   public:
    ~Iterator();

    Iterator& operator++() {
      current_ = next_;
      code_point_ = Decode();
      return *this;
    }

    char32_t operator*() const {
      DCHECK_NE(kSentinel, code_point_);
      return code_point_;
    }

    friend inline bool operator==(const Iterator& lhs, const Iterator& rhs) {
      return lhs.current_ == rhs.current_;
    }

   private:
    friend class CodePointView;

    static constexpr char32_t kSentinel = -1;

    explicit Iterator(WideStringView str_view);

    char32_t Decode();

    WideStringView current_;
    WideStringView next_;
    char32_t code_point_;
  };

  explicit CodePointView(WideStringView backing);
  ~CodePointView();

  Iterator begin() const { return Iterator(backing_); }
  Iterator end() const { return Iterator(WideStringView()); }

 private:
  WideStringView backing_;
};

}  // namespace pdfium

#endif  // CORE_FXCRT_CODE_POINT_VIEW_H_
