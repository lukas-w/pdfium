// Copyright 2017 The PDFium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "core/fxcrt/fx_random.h"

#include <stddef.h>
#include <stdint.h>

#include <algorithm>
#include <array>
#include <numeric>
#include <set>

#include "core/fxcrt/check.h"
#include "core/fxcrt/compiler_specific.h"
#include "core/fxcrt/span.h"
#include "testing/gmock/include/gmock/gmock.h"
#include "testing/gtest/include/gtest/gtest.h"

namespace {

using ::testing::_;
using ::testing::ElementsAre;
using ::testing::Mock;
using ::testing::NotNull;
using ::testing::StrictMock;

class MockEntropySource {
 public:
  MOCK_METHOD(int, Generate, (uint8_t* buffer, size_t length));
};

MockEntropySource* g_mock_entropy_source = nullptr;

class ScopedMockEntropySource {
 public:
  ScopedMockEntropySource() {
    CHECK(!g_mock_entropy_source);
    g_mock_entropy_source = &mock_;
    FX_Random::SetEntropySource(&Call);
  }
  ~ScopedMockEntropySource() {
    FX_Random::SetEntropySource(nullptr);
    g_mock_entropy_source = nullptr;
  }

  MockEntropySource& mock() { return mock_; }

 private:
  static int Call(uint8_t* buffer, size_t length) {
    return g_mock_entropy_source->Generate(buffer, length);
  }

  StrictMock<MockEntropySource> mock_;
};

}  // namespace

TEST(FXRandomTest, Fill3600times) {
  // Prove this doesn't spin wait for a second each time.
  // Since our global seeds are sequential, they wont't collide once
  // seeded until 2^32 calls, and if the PNRG is any good, we won't
  // get the same sequence from different seeds, esp. with this few
  // iterations.
  std::set<std::array<uint32_t, 16>> seen;
  std::array<uint32_t, 16> current;
  for (int i = 0; i < 3600; ++i) {
    FX_Random::Fill(current);
    EXPECT_TRUE(seen.insert(current).second);
  }
}

TEST(FXRandomTest, SetEntropySource) {
  ScopedMockEntropySource scoped;
  EXPECT_CALL(scoped.mock(), Generate(NotNull(), 8))
      .WillOnce([](uint8_t* buffer, size_t length) {
        // SAFETY: FX_Random::Fill() provides `length` writable bytes.
        auto output = UNSAFE_BUFFERS(pdfium::span(buffer, length));
        std::iota(output.begin(), output.end(), 1u);
        return 1;
      });

  std::array<uint32_t, 2> buffer = {};
  FX_Random::Fill(buffer);
  EXPECT_THAT(pdfium::as_byte_span(buffer),
              ElementsAre(1, 2, 3, 4, 5, 6, 7, 8));
  EXPECT_TRUE(Mock::VerifyAndClearExpectations(&scoped.mock()));

  FX_Random::SetEntropySource(nullptr);
  EXPECT_CALL(scoped.mock(), Generate(_, _)).Times(0);
  FX_Random::Fill(buffer);
}

TEST(FXRandomTest, SetEntropySourceEmptyBuffer) {
  ScopedMockEntropySource scoped;
  EXPECT_CALL(scoped.mock(), Generate(_, _)).Times(0);
  FX_Random::Fill({});
}

TEST(FXRandomTest, SetEntropySourceFailureFallsBack) {
  static constexpr std::array<uint32_t, 2> kSentinel = {0xAAAAAAAAu,
                                                        0xAAAAAAAAu};
  ScopedMockEntropySource scoped;
  EXPECT_CALL(scoped.mock(), Generate(NotNull(), 8))
      .WillOnce([](uint8_t* buffer, size_t length) {
        // SAFETY: FX_Random::Fill() provides `length` writable bytes.
        auto output = UNSAFE_BUFFERS(pdfium::span(buffer, length));
        std::ranges::fill(output, 0xAAu);
        return 0;
      });

  std::array<uint32_t, 2> buffer = {};
  FX_Random::Fill(buffer);
  EXPECT_NE(kSentinel, buffer);
}
