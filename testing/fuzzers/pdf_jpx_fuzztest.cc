// Copyright 2026 The PDFium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include <array>
#include <stdint.h>
#include <string>
#include <tuple>
#include <vector>

#include "core/fxcodec/jpx/cjpx_decoder.h"
#include "core/fxcrt/check.h"
#include "core/fxcrt/span.h"
#include "testing/fuzzers/pdf_jpx_fuzzer_common.h"
#include "testing/utils/path_service.h"
#include "third_party/fuzztest/src/fuzztest/fuzztest.h"

namespace {

using JpxSeed = std::tuple<CJPX_Decoder::ColorSpaceOption,
                           uint8_t,
                           bool,
                           std::vector<uint8_t>>;

// Relative to the source root.
constexpr char kCorpusDir[] = "pdf/pdfium/fuzzers/corpora/pdf_jpx";

// The seed corpus consists of plain JPEG 2000 files, so pair each file with
// the kNone color space option and default values for the other parameters.
std::vector<JpxSeed> JpxSeeds() {
  const std::string source_dir = PathService::GetSourceDir();
  CHECK(!source_dir.empty());
  const std::string corpus_dir = source_dir + "/" + kCorpusDir;

  std::vector<JpxSeed> seeds;
  for (const auto& [contents] : fuzztest::ReadFilesFromDirectory(corpus_dir)) {
    std::vector<uint8_t> data(contents.begin(), contents.end());
    seeds.emplace_back(CJPX_Decoder::ColorSpaceOption::kNone,
                       /*resolution_levels_to_skip=*/0,
                       /*strict_mode=*/false, std::move(data));
  }
  // JPX seed corpus not found.
  CHECK(!seeds.empty());
  return seeds;
}

void DecodeJpx(CJPX_Decoder::ColorSpaceOption color_space_option,
               uint8_t resolution_levels_to_skip,
               bool strict_mode,
               pdfium::span<const uint8_t> data) {
  DecodeJpxForFuzzing(data, color_space_option,
                      resolution_levels_to_skip, strict_mode);
}

}  // namespace

FUZZ_TEST(PdfJpxFuzzTest, DecodeJpx).WithDomains(
                 fuzztest::ElementOf({
                     CJPX_Decoder::ColorSpaceOption::kNone,
                     CJPX_Decoder::ColorSpaceOption::kNormal,
                     CJPX_Decoder::ColorSpaceOption::kIndexed,
                 }),
                 fuzztest::Arbitrary<uint8_t>(),
                 fuzztest::Arbitrary<bool>(),
                 fuzztest::Arbitrary<std::vector<uint8_t>>())
    .WithSeeds(JpxSeeds);
