// Copyright 2022 The PDFium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include <limits>

#include "core/fxcrt/fx_safe_types.h"
#include "core/fxcrt/numerics/safe_conversions.h"
#include "testing/gtest/include/gtest/gtest.h"

static_assert(pdfium::truncated_cast<uint8_t>(0x12345678u) == 0x78u);
static_assert(pdfium::truncated_cast<uint16_t>(0x12345678u) == 0x5678u);
static_assert(pdfium::truncated_cast<uint32_t>(uint64_t{0x0123456789abcdef}) ==
              0x89abcdefu);

template <typename Dst, typename Src>
concept CanSignCast = requires(Src s) { pdfium::sign_cast<Dst>(s); };

static_assert(pdfium::sign_cast<uint32_t>(-1) == 0xffffffffu);
static_assert(pdfium::sign_cast<int32_t>(0xffffffffu) == -1);
static_assert(pdfium::sign_cast<uint32_t>(42u) == 42u);
static_assert(pdfium::sign_cast<int32_t>(-42) == -42);

static_assert(pdfium::sign_cast<uint8_t>(int8_t{-2}) == 0xfeu);
static_assert(pdfium::sign_cast<int8_t>(uint8_t{0xfe}) == -2);
static_assert(pdfium::sign_cast<uint16_t>(int16_t{-1}) == 0xffffu);
static_assert(pdfium::sign_cast<uint64_t>(int64_t{-1}) ==
              0xffffffffffffffffull);
static_assert(pdfium::sign_cast<uint8_t>('\x7f') == 0x7fu);

static_assert(CanSignCast<uint32_t, int32_t>);
static_assert(CanSignCast<uint32_t, uint32_t>);
static_assert(!CanSignCast<uint16_t, uint32_t>);
static_assert(!CanSignCast<uint64_t, uint32_t>);
static_assert(!CanSignCast<uint32_t, int8_t>);
static_assert(!CanSignCast<uint32_t, float>);
static_assert(!CanSignCast<float, uint32_t>);
static_assert(!CanSignCast<uint8_t, bool>);
static_assert(!CanSignCast<bool, uint8_t>);
static_assert(!CanSignCast<uintptr_t, void*>);

// PDFium relies on safe types handling the --2147483648 boundary
// condition without overflow.
TEST(FXSafeTypes, UnaryMinus) {
  FX_SAFE_INT32 safe_val = std::numeric_limits<int32_t>::min();
  EXPECT_TRUE(safe_val.IsValid());
  EXPECT_FALSE((-safe_val).IsValid());
}

TEST(FXSafeTypes, SubtractFromZero) {
  FX_SAFE_INT32 safe_val = std::numeric_limits<int32_t>::min();
  EXPECT_TRUE(safe_val.IsValid());
  EXPECT_FALSE((0 - safe_val).IsValid());
}
