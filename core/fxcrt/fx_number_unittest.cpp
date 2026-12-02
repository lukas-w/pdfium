// Copyright 2018 The PDFium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include <limits>

#include "core/fxcrt/fx_number.h"
#include "testing/gtest/include/gtest/gtest.h"

TEST(fxnumber, Default) {
  FX_Number number;
  EXPECT_TRUE(number.IsInteger());
  EXPECT_FALSE(number.IsSigned());
  EXPECT_EQ(0, number.GetSigned());
  EXPECT_FLOAT_EQ(0.0f, number.GetFloat());
}

TEST(fxnumber, FromSigned) {
  FX_Number number(-128);
  EXPECT_TRUE(number.IsInteger());
  EXPECT_TRUE(number.IsSigned());
  EXPECT_EQ(-128, number.GetSigned());
  EXPECT_FLOAT_EQ(-128.0f, number.GetFloat());

  // Show that assignment works.
  FX_Number number2 = number;
  EXPECT_TRUE(number2.IsInteger());
  EXPECT_TRUE(number2.IsSigned());
  EXPECT_EQ(-128, number2.GetSigned());
  EXPECT_FLOAT_EQ(-128.0f, number2.GetFloat());
}

TEST(fxnumber, FromFloat) {
  FX_Number number(-100.001f);
  EXPECT_FALSE(number.IsInteger());
  EXPECT_TRUE(number.IsSigned());
  EXPECT_EQ(-100, number.GetSigned());
  EXPECT_FLOAT_EQ(-100.001f, number.GetFloat());

  // Show that assignment works.
  FX_Number number2 = number;
  EXPECT_FALSE(number2.IsInteger());
  EXPECT_TRUE(number2.IsSigned());
  EXPECT_EQ(-100, number2.GetSigned());
  EXPECT_FLOAT_EQ(-100.001f, number2.GetFloat());

  // Show positive saturation.
  FX_Number number3(1e17f);
  EXPECT_FALSE(number3.IsInteger());
  EXPECT_TRUE(number3.IsSigned());
  EXPECT_EQ(std::numeric_limits<int32_t>::max(), number3.GetSigned());

  // Show negative saturation.
  FX_Number number4(-1e17f);
  EXPECT_FALSE(number4.IsInteger());
  EXPECT_TRUE(number4.IsSigned());
  EXPECT_EQ(std::numeric_limits<int32_t>::min(), number4.GetSigned());
}

TEST(fxnumber, FromStringUnsigned) {
  struct TestCase {
    const char* input;
    int expected_output;
  };

  auto test_func = [](pdfium::span<const TestCase> test_cases) {
    for (const auto& test : test_cases) {
      FX_Number number(test.input);
      EXPECT_TRUE(number.IsInteger());
      EXPECT_FALSE(number.IsSigned());
      EXPECT_EQ(test.expected_output, number.GetSigned());
    }
  };

  static constexpr TestCase kNormalCases[] = {
      {"", 0},
      {"0", 0},
      {"10", 10},
  };
  test_func(kNormalCases);

  // Values exceeding uint32_t overflow to float.
  struct FloatOverflowTestCase {
    const char* input;
    float expected_float;
  };
  static constexpr FloatOverflowTestCase kOverflowCases[] = {
      {"4294967296", 4294967296.0f},
      {"4294967297", 4294967296.0f},
      {"5000000000", 5000000000.0f},
      {"5000000000e5", 5000000000.0f},
      {"4223423494965252", 4223423494965252.0f},
      {"9223372036854775807", 9223372036854775808.0f},
  };
  for (const auto& test : kOverflowCases) {
    FX_Number number(test.input);
    EXPECT_FALSE(number.IsInteger());
    EXPECT_TRUE(number.IsSigned());
    EXPECT_EQ(std::numeric_limits<int32_t>::max(), number.GetSigned());
    EXPECT_FLOAT_EQ(test.expected_float, number.GetFloat());
  }
  {
    // Value exceeds float range and overflows to +infinity.
    FX_Number number("999999999999999999999999999999999999999");
    EXPECT_FALSE(number.IsInteger());
    EXPECT_TRUE(number.IsSigned());
    EXPECT_EQ(std::numeric_limits<int32_t>::max(), number.GetSigned());
    EXPECT_EQ(std::numeric_limits<float>::infinity(), number.GetFloat());
  }

  // No explicit sign will allow the number to go negative if retrieved as a
  // signed value. This is needed for things like the encryption permissions
  // flag (ISO 32000-1:2008 spec, table 22.)
  static constexpr TestCase kNegativeCases[] = {
      {"4294965252", -2044}, {"4294967247", -49}, {"4294967248", -48},
      {"4294967292", -4},    {"4294967295", -1},
  };
  test_func(kNegativeCases);
}

TEST(fxnumber, FromStringSigned) {
  {
    FX_Number number("-0");
    EXPECT_TRUE(number.IsInteger());
    EXPECT_TRUE(number.IsSigned());
    EXPECT_EQ(0, number.GetSigned());
  }
  {
    FX_Number number("+0");
    EXPECT_TRUE(number.IsInteger());
    EXPECT_TRUE(number.IsSigned());
    EXPECT_EQ(0, number.GetSigned());
  }
  {
    FX_Number number("-10");
    EXPECT_TRUE(number.IsInteger());
    EXPECT_TRUE(number.IsSigned());
    EXPECT_EQ(-10, number.GetSigned());
  }
  {
    FX_Number number("+10");
    EXPECT_TRUE(number.IsInteger());
    EXPECT_TRUE(number.IsSigned());
    EXPECT_EQ(10, number.GetSigned());
  }
  {
    FX_Number number("-2147483648");
    EXPECT_TRUE(number.IsInteger());
    EXPECT_TRUE(number.IsSigned());
    EXPECT_EQ(std::numeric_limits<int32_t>::min(), number.GetSigned());
  }
  {
    FX_Number number("+2147483647");
    EXPECT_TRUE(number.IsInteger());
    EXPECT_TRUE(number.IsSigned());
    EXPECT_EQ(std::numeric_limits<int32_t>::max(), number.GetSigned());
  }
  // Values outside signed int32_t range become float.
  struct FloatOverflowTestCase {
    const char* input;
    int32_t expected_signed;
    float expected_float;
  };
  static constexpr FloatOverflowTestCase kOverflowCases[] = {
      {"-2147483649", std::numeric_limits<int32_t>::min(), -2147483648.0f},
      {"-2147483649e5", std::numeric_limits<int32_t>::min(), -2147483648.0f},
      {"+2147483648", std::numeric_limits<int32_t>::max(), 2147483648.0f},
      {"+2147483648e5", std::numeric_limits<int32_t>::max(), 2147483648.0f},
      {"-4294967295", std::numeric_limits<int32_t>::min(), -4294967296.0f},
      {"+4294967295", std::numeric_limits<int32_t>::max(), 4294967296.0f},
      {"-4294967296", std::numeric_limits<int32_t>::min(), -4294967296.0f},
      {"+4294967296", std::numeric_limits<int32_t>::max(), 4294967296.0f},
      {"-5000000000e5", std::numeric_limits<int32_t>::min(), -5000000000.0f},
      {"+5000000000e5", std::numeric_limits<int32_t>::max(), 5000000000.0f},
      {"-9223372036854775808", std::numeric_limits<int32_t>::min(),
       -9223372036854775808.0f},
      {"+9223372036854775807", std::numeric_limits<int32_t>::max(),
       9223372036854775808.0f},
  };
  for (const auto& test : kOverflowCases) {
    FX_Number number(test.input);
    EXPECT_FALSE(number.IsInteger());
    EXPECT_TRUE(number.IsSigned());
    EXPECT_EQ(test.expected_signed, number.GetSigned());
    EXPECT_FLOAT_EQ(test.expected_float, number.GetFloat());
  }
  {
    // Value exceeds negative float range and overflows to -infinity.
    FX_Number number("-999999999999999999999999999999999999999");
    EXPECT_FALSE(number.IsInteger());
    EXPECT_TRUE(number.IsSigned());
    EXPECT_EQ(std::numeric_limits<int32_t>::min(), number.GetSigned());
    EXPECT_EQ(-std::numeric_limits<float>::infinity(), number.GetFloat());
  }
  {
    // Value exceeds positive float range and overflows to +infinity.
    FX_Number number("+999999999999999999999999999999999999999");
    EXPECT_FALSE(number.IsInteger());
    EXPECT_TRUE(number.IsSigned());
    EXPECT_EQ(std::numeric_limits<int32_t>::max(), number.GetSigned());
    EXPECT_EQ(std::numeric_limits<float>::infinity(), number.GetFloat());
  }
}

TEST(fxnumber, FromStringFloat) {
  FX_Number number("3.24");
  EXPECT_FLOAT_EQ(3.24f, number.GetFloat());
}
