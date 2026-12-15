// Copyright 2018 The PDFium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "xfa/fxfa/parser/cxfa_localevalue.h"

#include "core/fxcrt/cfx_datetime.h"
#include "testing/gtest/include/gtest/gtest.h"

namespace {

// We don't expect more precision than a float's worth from this code.
float MakeDoubleNumAsFloat(const wchar_t* str) {
  return static_cast<float>(
      CXFA_LocaleValue(CXFA_LocaleValue::ValueType::kFloat, str, nullptr)
          .GetDoubleNum());
}

}  // namespace

TEST(CXFALocaleValueTest, GetDoubleNum) {
  EXPECT_EQ(0.0, MakeDoubleNumAsFloat(L""));
  EXPECT_EQ(0.0, MakeDoubleNumAsFloat(L"0"));
  EXPECT_EQ(0.0, MakeDoubleNumAsFloat(L"0."));
  EXPECT_EQ(0.0, MakeDoubleNumAsFloat(L"0.0"));
  EXPECT_EQ(0.0, MakeDoubleNumAsFloat(L"0.x"));
  EXPECT_EQ(7.0, MakeDoubleNumAsFloat(L"7.x"));
  EXPECT_FLOAT_EQ(0.54321f, MakeDoubleNumAsFloat(L".54321"));
  EXPECT_FLOAT_EQ(0.54321f, MakeDoubleNumAsFloat(L"0.54321"));
  EXPECT_FLOAT_EQ(0.54321f, MakeDoubleNumAsFloat(L"+0.54321"));
  EXPECT_FLOAT_EQ(0.54321f, MakeDoubleNumAsFloat(L"   +0.54321"));
  EXPECT_FLOAT_EQ(-0.54321f, MakeDoubleNumAsFloat(L"-.54321"));
  EXPECT_FLOAT_EQ(-0.54321f, MakeDoubleNumAsFloat(L"-0.54321"));
  EXPECT_FLOAT_EQ(-0.54321f, MakeDoubleNumAsFloat(L"  -0.54321"));
  EXPECT_FLOAT_EQ(-0.054321f, MakeDoubleNumAsFloat(L"-0.54321e-1"));
  EXPECT_FLOAT_EQ(-0.54321f, MakeDoubleNumAsFloat(L"-0.54321e0"));
  EXPECT_FLOAT_EQ(-5.4321f, MakeDoubleNumAsFloat(L"-0.54321e1"));
}

TEST(CXFALocaleValueTest, SetTime) {
  CXFA_LocaleValue val;
  val.SetTime(CFX_DateTime(0, 0, 0, 12, 34, 56, 0));
  EXPECT_EQ(CXFA_LocaleValue::ValueType::kTime, val.GetType());
  EXPECT_EQ(L"12:34:56", val.GetValue());
  EXPECT_TRUE(val.ValidateCanonicalTime(val.GetValue()));

  val.SetTime(CFX_DateTime(0, 0, 0, 12, 34, 56, 78));
  EXPECT_EQ(CXFA_LocaleValue::ValueType::kTime, val.GetType());
  EXPECT_EQ(L"12:34:56.078", val.GetValue());
  EXPECT_TRUE(val.ValidateCanonicalTime(val.GetValue()));
}

TEST(CXFALocaleValueTest, SetDateTime) {
  CXFA_LocaleValue val;
  val.SetDateTime(CFX_DateTime(2025, 1, 2, 12, 34, 56, 0));
  EXPECT_EQ(CXFA_LocaleValue::ValueType::kDateTime, val.GetType());
  EXPECT_EQ(L"2025-01-02T12:34:56", val.GetValue());

  val.SetDateTime(CFX_DateTime(2025, 1, 2, 12, 34, 56, 789));
  EXPECT_EQ(CXFA_LocaleValue::ValueType::kDateTime, val.GetType());
  EXPECT_EQ(L"2025-01-02T12:34:56.789", val.GetValue());
}
