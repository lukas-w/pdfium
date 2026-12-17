// Copyright 2017 The PDFium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

// Original code copyright 2014 Foxit Software Inc. http://www.foxitsoftware.com

#ifndef CORE_FXCRT_FX_RANDOM_H_
#define CORE_FXCRT_FX_RANDOM_H_

#include <stddef.h>
#include <stdint.h>

#include <array>

#include "core/fxcrt/span.h"

// A Mersenne Twister (MT) pseudo-random number generator.
class FX_Random {
 public:
  // Callback that fills `length` bytes starting at `buffer` with random bytes.
  // Returns non-zero on success and zero on failure. This deliberately matches
  // the FPDF_ENTROPY_SOURCE signature in public/fpdfview.h, rather than using
  // a bool return type and a single span.
  using EntropySource = int (*)(uint8_t* buffer, size_t length);

  // Sets the entropy source callback used by Fill(), or restores the default
  // generator when `source` is nullptr.
  static void SetEntropySource(EntropySource source);

  // Fills `buffer` with random 32-bit unsigned integers. Uses the configured
  // entropy source when set; falls back to a temporary MT generator when unset
  // or when the entropy source returns zero.
  static void Fill(pdfium::span<uint32_t> buffer);

 private:
  static constexpr size_t kStateSize = 624;
  static constexpr size_t kTwistOffset = 397;

  explicit FX_Random(uint32_t seed);

  FX_Random(const FX_Random&) = delete;
  FX_Random& operator=(const FX_Random&) = delete;

  ~FX_Random();

  // Returns a single random 32-bit unsigned integer.
  uint32_t Generate();

  uint32_t next_index_ = kStateSize;
  std::array<uint32_t, kStateSize> state_;
};

#endif  // CORE_FXCRT_FX_RANDOM_H_
