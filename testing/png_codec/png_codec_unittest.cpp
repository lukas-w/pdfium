// Copyright 2025 The PDFium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include <stdint.h>

#include <array>
#include <vector>

#include "testing/gtest/include/gtest/gtest.h"
#include "testing/png_codec/png_codec.h"

namespace png_codec {

namespace {

// Test helper to decode `input` bytes into RGBA output, expecting a 1x1 image.
//
// When successful, a vector of exactly 4 bytes is returned.
// An empty vector indicates that an error has occurred.
std::vector<uint8_t> Decode1x1PNGToRGBA(pdfium::span<const uint8_t> input) {
  constexpr bool kReverseByteOrder = false;  // This asks for RGBA output.

  int output_width = -1;
  int output_height = -1;
  std::vector<uint8_t> rgba_output =
      Decode(input, kReverseByteOrder, &output_width, &output_height);
  EXPECT_EQ(output_height, 1);
  EXPECT_EQ(output_width, 1);
  return rgba_output;
}

}  // namespace

TEST(PngCodec, EncodeBGRAAndDiscardTransparency) {
  const std::vector<uint8_t> bgrx_input = {1, 2, 3, /*ignored_alpha=*/4};
  std::vector<uint8_t> png = EncodeBGRA(bgrx_input,
                                        /*width=*/1,
                                        /*height=*/1,
                                        /*row_byte_width=*/4,
                                        /*discard_transparency=*/true);
  ASSERT_FALSE(png.empty());

  std::vector<uint8_t> rgba_output = Decode1x1PNGToRGBA(png);
  ASSERT_EQ(rgba_output.size(), 4u);

  // Verifying that the RGB / BGR pixels are preserved.
  EXPECT_EQ(rgba_output[0], bgrx_input[2]);
  EXPECT_EQ(rgba_output[1], bgrx_input[1]);
  EXPECT_EQ(rgba_output[2], bgrx_input[0]);

  // Verifying that the decoded pixels are fully opaque
  // (i.e. that the `4` in input got discarded / ignored).
  EXPECT_EQ(rgba_output[3], 255);
}

TEST(PngCodec, EncodeBGRAAndPreserveTransparency) {
  const std::vector<uint8_t> bgra_input = {1, 2, 3, 4};
  std::vector<uint8_t> png = EncodeBGRA(bgra_input,
                                        /*width=*/1,
                                        /*height=*/1,
                                        /*row_byte_width=*/4,
                                        /*discard_transparency=*/false);
  ASSERT_FALSE(png.empty());

  std::vector<uint8_t> rgba_output = Decode1x1PNGToRGBA(png);
  ASSERT_EQ(rgba_output.size(), 4u);

  // Verifying that all the RGBA / BGRA pixels are preserved.
  EXPECT_EQ(rgba_output[0], bgra_input[2]);
  EXPECT_EQ(rgba_output[1], bgra_input[1]);
  EXPECT_EQ(rgba_output[2], bgra_input[0]);
  EXPECT_EQ(rgba_output[3], bgra_input[3]);
}

TEST(PngCodec, EncodeBGR) {
  std::vector<uint8_t> bgr_input = {1, 2, 3};
  std::vector<uint8_t> png = EncodeBGR(bgr_input,
                                       /*width=*/1,
                                       /*height=*/1,
                                       /*row_byte_width=*/3);
  ASSERT_FALSE(png.empty());

  std::vector<uint8_t> rgba_output = Decode1x1PNGToRGBA(png);
  ASSERT_EQ(rgba_output.size(), 4u);

  // Verifying that all the RGB / BGR pixels are preserved.
  EXPECT_EQ(rgba_output[0], bgr_input[2]);
  EXPECT_EQ(rgba_output[1], bgr_input[1]);
  EXPECT_EQ(rgba_output[2], bgr_input[0]);

  // Verifying that alpha is opaque.
  EXPECT_EQ(rgba_output[3], 255);
}

TEST(PngCodec, EncodeRGBA) {
  std::vector<uint8_t> rgba_input = {1, 2, 3, 4};
  std::vector<uint8_t> png = EncodeRGBA(rgba_input,
                                        /*width=*/1,
                                        /*height=*/1,
                                        /*row_byte_width=*/4);
  ASSERT_FALSE(png.empty());

  std::vector<uint8_t> rgba_output = Decode1x1PNGToRGBA(png);
  ASSERT_EQ(rgba_output.size(), 4u);

  // Verifying that all the RGBA values are preserved.
  EXPECT_EQ(rgba_output[0], rgba_input[0]);
  EXPECT_EQ(rgba_output[1], rgba_input[1]);
  EXPECT_EQ(rgba_output[2], rgba_input[2]);
  EXPECT_EQ(rgba_output[3], rgba_input[3]);
}

TEST(PngCodec, EncodeGray) {
  std::vector<uint8_t> grayscale_input = {123};
  std::vector<uint8_t> png = EncodeGray(grayscale_input,
                                        /*width=*/1,
                                        /*height=*/1,
                                        /*row_byte_width=*/1);
  ASSERT_FALSE(png.empty());

  std::vector<uint8_t> rgba_output = Decode1x1PNGToRGBA(png);
  ASSERT_EQ(rgba_output.size(), 4u);

  // Verifying that all the RGBA values correspond to the input.
  EXPECT_EQ(rgba_output[0], grayscale_input[0]);  // R=gray
  EXPECT_EQ(rgba_output[1], grayscale_input[0]);  // G=gray
  EXPECT_EQ(rgba_output[2], grayscale_input[0]);  // B=gray
  EXPECT_EQ(rgba_output[3], 255);                 // A=opaque
}

TEST(PngCodec, DecodeRejectsOversizedDimensions) {
  // Minimal 8-bit grayscale PNGs with valid CRCs and empty IDAT chunks.
  static constexpr std::array<std::array<uint8_t, 57>, 4> kInputs = {{
      // 1,000,001 x 1 (exceeds `PNG_USER_WIDTH_MAX`).
      {0x89, 0x50, 0x4e, 0x47, 0x0d, 0x0a, 0x1a, 0x0a, 0x00, 0x00, 0x00, 0x0d,
       0x49, 0x48, 0x44, 0x52, 0x00, 0x0f, 0x42, 0x41, 0x00, 0x00, 0x00, 0x01,
       0x08, 0x00, 0x00, 0x00, 0x00, 0x58, 0x74, 0xa3, 0xaa, 0x00, 0x00, 0x00,
       0x00, 0x49, 0x44, 0x41, 0x54, 0x35, 0xaf, 0x06, 0x1e, 0x00, 0x00, 0x00,
       0x00, 0x49, 0x45, 0x4e, 0x44, 0xae, 0x42, 0x60, 0x82},
      // 1 x 1,000,001 (exceeds `PNG_USER_HEIGHT_MAX`).
      {0x89, 0x50, 0x4e, 0x47, 0x0d, 0x0a, 0x1a, 0x0a, 0x00, 0x00, 0x00, 0x0d,
       0x49, 0x48, 0x44, 0x52, 0x00, 0x00, 0x00, 0x01, 0x00, 0x0f, 0x42, 0x41,
       0x08, 0x00, 0x00, 0x00, 0x00, 0x3f, 0x92, 0xe7, 0xc5, 0x00, 0x00, 0x00,
       0x00, 0x49, 0x44, 0x41, 0x54, 0x35, 0xaf, 0x06, 0x1e, 0x00, 0x00, 0x00,
       0x00, 0x49, 0x45, 0x4e, 0x44, 0xae, 0x42, 0x60, 0x82},
      // 30,000 x 30,000 (exceeds `(1 << 29) - 1` total pixels).
      {0x89, 0x50, 0x4e, 0x47, 0x0d, 0x0a, 0x1a, 0x0a, 0x00, 0x00, 0x00, 0x0d,
       0x49, 0x48, 0x44, 0x52, 0x00, 0x00, 0x75, 0x30, 0x00, 0x00, 0x75, 0x30,
       0x08, 0x00, 0x00, 0x00, 0x00, 0x43, 0x4c, 0xa7, 0x66, 0x00, 0x00, 0x00,
       0x00, 0x49, 0x44, 0x41, 0x54, 0x35, 0xaf, 0x06, 0x1e, 0x00, 0x00, 0x00,
       0x00, 0x49, 0x45, 0x4e, 0x44, 0xae, 0x42, 0x60, 0x82},
      // 65,536 x 65,536 (4,294,967,296 pixels; overflows `uint32_t`).
      {0x89, 0x50, 0x4e, 0x47, 0x0d, 0x0a, 0x1a, 0x0a, 0x00, 0x00, 0x00, 0x0d,
       0x49, 0x48, 0x44, 0x52, 0x00, 0x01, 0x00, 0x00, 0x00, 0x01, 0x00, 0x00,
       0x08, 0x00, 0x00, 0x00, 0x00, 0x49, 0xef, 0x6f, 0x3f, 0x00, 0x00, 0x00,
       0x00, 0x49, 0x44, 0x41, 0x54, 0x35, 0xaf, 0x06, 0x1e, 0x00, 0x00, 0x00,
       0x00, 0x49, 0x45, 0x4e, 0x44, 0xae, 0x42, 0x60, 0x82},
  }};

  for (const auto& input : kInputs) {
    int width = -1;
    int height = -1;
    EXPECT_TRUE(
        Decode(input, /*reverse_byte_order=*/false, &width, &height).empty());
    EXPECT_EQ(width, -1);
    EXPECT_EQ(height, -1);
  }
}

}  // namespace png_codec
