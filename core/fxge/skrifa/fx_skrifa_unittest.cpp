// Copyright 2026 The PDFium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include <algorithm>
#include <array>
#include <memory>
#include <string>
#include <vector>

#include "core/fxcrt/cfx_read_only_span_stream.h"
#include "core/fxcrt/compiler_specific.h"
#include "core/fxcrt/span.h"
#include "core/fxge/cfx_face.h"
#include "core/fxge/cfx_gemodule.h"
#include "core/fxge/cfx_glyphbitmap.h"
#include "core/fxge/cfx_path.h"
#include "core/fxge/dib/cfx_dibitmap.h"
#include "core/fxge/fontdata/chromefontdata/chromefontdata.h"
#include "core/fxge/fx_font.h"
#include "core/fxge/fx_fontencoding.h"
#include "core/fxge/skrifa/src/main.rs.h"
#include "testing/gtest/include/gtest/gtest.h"
#include "testing/utils/file_util.h"
#include "testing/utils/path_service.h"

TEST(FxSkrifaTest, TestFoxitFixedCff) {
  std::string font_path = PathService::GetTestFilePath("fonts/foxit_fixed.cff");
  std::vector<uint8_t> bytes = GetFileContents(font_path.c_str());

  auto font = skrifa::new_font(rust::Slice<const uint8_t>(bytes), 0);
  ASSERT_TRUE(font->is_ok());

  EXPECT_EQ(font->postscript_name(), "ChromFixedOTF");
  EXPECT_EQ(font->family_name(), "Chrom Fixed OTF");
  EXPECT_EQ(font->font_type(), skrifa::FaceFormat::Cff);
  EXPECT_FALSE(font->is_sfnt());
  EXPECT_FALSE(font->is_fixed_pitch());
  EXPECT_EQ(font->units_per_em(), 1000);
  EXPECT_EQ(font->num_glyphs(), 244u);
  EXPECT_EQ(font->encoding(), skrifa::PsEncodingKind::Standard);
  EXPECT_TRUE(font->has_glyph_names());

  uint32_t gid_from_code = font->code_to_gid(120);
  uint32_t gid = font->unicode_to_gid('x');
  EXPECT_EQ(gid_from_code, gid);
  EXPECT_EQ(font->glyph_name(gid), "x");
  EXPECT_EQ(font->name_index("x"), gid);

  uint32_t gid_a = font->code_to_gid('A');
  EXPECT_NE(gid_a, 0u);
  EXPECT_NE(gid_a, gid);
  EXPECT_EQ(font->unicode_to_gid('A'), gid_a);
  EXPECT_EQ(font->glyph_name(gid_a), "A");

  skrifa::Outline outline;
  EXPECT_TRUE(font->unscaled_outline(gid, outline));
  EXPECT_EQ(outline.verbs.size(), 29u);
  EXPECT_EQ(outline.points.size(), 28u);
  EXPECT_FLOAT_EQ(outline.advance_width, 600.0f);

  EXPECT_TRUE(font->scaled_outline(gid, 16.0f, outline));
  EXPECT_EQ(outline.verbs.size(), 29u);
  EXPECT_EQ(outline.points.size(), 28u);
  EXPECT_FLOAT_EQ(outline.advance_width, 9.59375f);

  uint32_t period_unicode = 0;
  EXPECT_TRUE(skrifa::agl_name_to_unicode("period", period_unicode));
  EXPECT_EQ(period_unicode, static_cast<uint32_t>('.'));

  std::array<uint8_t, 64> period_name = {};
  auto period_slice =
      skrifa::agl_unicode_to_name('.', rust::Slice<uint8_t>(period_name));
  EXPECT_EQ(ByteStringView(period_slice), "period");
}

TEST(FxSkrifaTest, TestGetOs2CodePageRange) {
  std::string font_path = PathService::GetTestFilePath("fonts/bug_2094.ttf");
  std::vector<uint8_t> bytes = GetFileContents(font_path.c_str());

  auto font = skrifa::new_font(rust::Slice<const uint8_t>(bytes), 0);
  ASSERT_TRUE(font->is_ok());

  skrifa::CodePageRange range;
  EXPECT_TRUE(font->get_os2_code_page_range(range));
  EXPECT_EQ(range.range1, 0u);
  EXPECT_EQ(range.range2, 0u);
}

TEST(FxSkrifaTest, TestGetOs2Panose) {
  std::string font_path = PathService::GetTestFilePath("fonts/bug_2094.ttf");
  std::vector<uint8_t> bytes = GetFileContents(font_path.c_str());

  auto font = skrifa::new_font(rust::Slice<const uint8_t>(bytes), 0);
  ASSERT_TRUE(font->is_ok());

  skrifa::Os2Panose panose;
  EXPECT_TRUE(font->get_os2_panose(panose));
  EXPECT_EQ(panose.b0, 2);
  EXPECT_EQ(panose.b1, 0);
}

TEST(FxSkrifaTest, TestGetOs2FsType) {
  std::string font_path = PathService::GetTestFilePath("fonts/bug_2094.ttf");
  std::vector<uint8_t> bytes = GetFileContents(font_path.c_str());

  auto font = skrifa::new_font(rust::Slice<const uint8_t>(bytes), 0);
  ASSERT_TRUE(font->is_ok());

  uint16_t fs_type = 0x1234;  // Show that is is updated.
  EXPECT_TRUE(font->get_os2_fs_type(fs_type));
  EXPECT_EQ(fs_type, 0u);
}

TEST(FxSkrifaTest, TestGetCharCodesAndIndices) {
  std::string font_path = PathService::GetTestFilePath("fonts/ahem/Ahem.ttf");
  std::vector<uint8_t> bytes = GetFileContents(font_path.c_str());

  auto font = skrifa::new_font(rust::Slice<const uint8_t>(bytes), 0);
  ASSERT_TRUE(font->is_ok());

  auto results = font->get_char_codes_and_indices(0xFFFF);
  ASSERT_EQ(278u, results.size());
  EXPECT_EQ(skrifa::CharCodeAndIndex(32, 3), results[0]);
  EXPECT_EQ(skrifa::CharCodeAndIndex(33, 4), results[1]);
  EXPECT_EQ(skrifa::CharCodeAndIndex(65279, 245), results[277]);
}

TEST(FxSkrifaTest, TestIsTricky) {
  std::string font_path = PathService::GetTestFilePath("fonts/bug_2094.ttf");
  std::vector<uint8_t> bytes = GetFileContents(font_path.c_str());

  auto font = skrifa::new_font(rust::Slice<const uint8_t>(bytes), 0);
  ASSERT_TRUE(font->is_ok());

  EXPECT_FALSE(font->is_tricky());
}

TEST(FxSkrifaTest, TestGetNumFaces) {
  std::string font_path = PathService::GetTestFilePath("fonts/bug_2094.ttf");
  std::vector<uint8_t> bytes = GetFileContents(font_path.c_str());

  EXPECT_EQ(skrifa::get_num_faces(rust::Slice<const uint8_t>(bytes)), 1u);
}

TEST(FxSkrifaTest, TestHasOutline) {
  std::string font_path = PathService::GetTestFilePath("fonts/bug_2094.ttf");
  std::vector<uint8_t> bytes = GetFileContents(font_path.c_str());

  auto font = skrifa::new_font(rust::Slice<const uint8_t>(bytes), 0);
  ASSERT_TRUE(font->is_ok());

  EXPECT_TRUE(font->has_outline(0));
}

TEST(FxSkrifaTest, TestRobotoGlyph167Bounds) {
  std::string font_path = PathService::GetTestFilePath(
      "../../third_party/harfbuzz/src/perf/fonts/Roboto-Regular.ttf");
  std::vector<uint8_t> bytes = GetFileContents(font_path.c_str());
  ASSERT_FALSE(bytes.empty());

  auto skrifa_font = skrifa::new_font(rust::Slice<const uint8_t>(bytes), 0);
  ASSERT_TRUE(skrifa_font->is_ok());
  EXPECT_EQ(skrifa_font->units_per_em(), 2048);

  skrifa::BoundingBox skrifa_bbox = skrifa_font->glyph_bounds(167);
  EXPECT_EQ(skrifa_bbox.x_min, 85.0f);
  EXPECT_EQ(skrifa_bbox.y_min, -21.0f);
  EXPECT_EQ(skrifa_bbox.x_max, 1135.0f);
  EXPECT_EQ(skrifa_bbox.y_max, 1477.0f);

  EXPECT_TRUE(skrifa_font->is_sfnt());
  EXPECT_FALSE(skrifa_font->is_italic());
  EXPECT_FALSE(skrifa_font->is_bold());
  skrifa::BoundingBox font_bbox;
  EXPECT_TRUE(skrifa_font->get_font_bbox(font_bbox));
  EXPECT_EQ(font_bbox.x_min, -1825.0f);
  EXPECT_EQ(font_bbox.y_min, -555.0f);
  EXPECT_EQ(font_bbox.x_max, 4188.0f);
  EXPECT_EQ(font_bbox.y_max, 2163.0f);
}

TEST(FxSkrifaTest, TestMinionCff) {
  std::string font_path = PathService::GetTestFilePath("fonts/minion.cff");
  std::vector<uint8_t> bytes = GetFileContents(font_path.c_str());
  ASSERT_FALSE(bytes.empty());

  auto skrifa_font = skrifa::new_font(rust::Slice<const uint8_t>(bytes), 0);
  ASSERT_TRUE(skrifa_font->is_ok());

  EXPECT_EQ(skrifa_font->num_glyphs(), 1250u);

  auto family_name = skrifa_font->family_name();
  auto ps_name = skrifa_font->postscript_name();

  ByteString sk_family =
      UNSAFE_BUFFERS(ByteString(family_name.data(), family_name.size()));
  MaybeRemoveSubsettedFontPrefix(sk_family);
  EXPECT_EQ(sk_family, "MinionPro-Regular");

  ByteString sk_ps = UNSAFE_BUFFERS(ByteString(ps_name.data(), ps_name.size()));
  MaybeRemoveSubsettedFontPrefix(sk_ps);
  EXPECT_EQ(sk_ps, "MinionPro-Regular");

  EXPECT_TRUE(skrifa_font->has_outline(55));
}

TEST(FxSkrifaTest, TestTimesBoldGlyph104Bounds) {
  std::string font_path = PathService::GetTestFilePath("fonts/times_bold.ttf");
  std::vector<uint8_t> bytes = GetFileContents(font_path.c_str());
  ASSERT_FALSE(bytes.empty());

  auto skrifa_font = skrifa::new_font(rust::Slice<const uint8_t>(bytes), 0);
  ASSERT_TRUE(skrifa_font->is_ok());

  skrifa::BoundingBox skrifa_bbox = skrifa_font->glyph_bounds(104);
  EXPECT_EQ(skrifa_bbox.x_min, 48.0f);
  EXPECT_EQ(skrifa_bbox.y_min, -32.0f);
  EXPECT_EQ(skrifa_bbox.x_max, 1444.0f);
  EXPECT_EQ(skrifa_bbox.y_max, 1756.0f);

  EXPECT_TRUE(skrifa_font->is_sfnt());
  EXPECT_FALSE(skrifa_font->is_italic());
  EXPECT_TRUE(skrifa_font->is_bold());
  skrifa::BoundingBox font_bbox;
  EXPECT_TRUE(skrifa_font->get_font_bbox(font_bbox));
  EXPECT_EQ(font_bbox.x_min, -1143.0f);
  EXPECT_EQ(font_bbox.y_min, -628.0f);
  EXPECT_EQ(font_bbox.x_max, 4096.0f);
  EXPECT_EQ(font_bbox.y_max, 2101.0f);
}

TEST(FxSkrifaTest, TestRobotoGlyph2344Bounds) {
  std::string font_path = PathService::GetTestFilePath("fonts/roboto.ttf");
  std::vector<uint8_t> bytes = GetFileContents(font_path.c_str());
  ASSERT_FALSE(bytes.empty());

  auto skrifa_font = skrifa::new_font(rust::Slice<const uint8_t>(bytes), 0);
  ASSERT_TRUE(skrifa_font->is_ok());

  skrifa::BoundingBox skrifa_bbox = skrifa_font->glyph_bounds(2344);
  EXPECT_EQ(skrifa_bbox.x_min, -74.0f);
  EXPECT_EQ(skrifa_bbox.y_min, 0.0f);
  EXPECT_EQ(skrifa_bbox.x_max, 634.0f);
  EXPECT_EQ(skrifa_bbox.y_max, 1838.0f);
}

TEST(FxSkrifaTest, TestType1Face) {
  EXPECT_EQ(UnicodeFromAdobeName("period"), L'.');
  EXPECT_EQ(UnicodeFromAdobeName("A"), L'A');
  EXPECT_EQ(AdobeNameFromUnicode(L'.'), "period");
  EXPECT_EQ(AdobeNameFromUnicode(L'A'), "A");

  if (!CFX_GEModule::IsFontations()) {
    return;
  }

  auto stream =
      pdfium::MakeRetain<CFX_ReadOnlySpanStream>(kFoxitSansMMFontData);
  auto face = CFX_Face::New(nullptr, stream, 0);
  ASSERT_TRUE(face);

  EXPECT_EQ(face->GetFontFormat(), "Type 1");
  EXPECT_EQ(face->GetFamilyName(), "Chrome Sans MM");
  EXPECT_EQ(face->GetPostscriptName(), "ChromeSansMM");
  EXPECT_EQ(face->GetGlyphCount(), 230);
  EXPECT_EQ(face->GetUnitsPerEm(), 1000);
  EXPECT_FALSE(face->IsTtOt());
  EXPECT_FALSE(face->IsItalic());
  EXPECT_FALSE(face->IsBold());
  EXPECT_NE(face->GetBBox(), FX_RECT(-1000, -1000, 1000, 1000));

  EXPECT_TRUE(face->SelectCharMap(fxge::FontEncoding::kAdobeCustom));
  uint32_t gid_x = face->GetCharIndex(120);
  EXPECT_EQ(gid_x, 103u);

  EXPECT_TRUE(face->SelectCharMap(fxge::FontEncoding::kUnicode));
  EXPECT_EQ(face->GetCharIndex(L'x'), gid_x);

  std::unique_ptr<CFX_Path> path =
      face->LoadGlyphPath(gid_x, 0, false, nullptr);
  ASSERT_TRUE(path);
  EXPECT_EQ(path->GetPoints().size(), 12u);

#if defined(PDF_ENABLE_FREETYPE)
  auto glyph_bitmap =
      face->RenderGlyph(gid_x, /*is_cid_font=*/false, /*is_vertical=*/false,
                        CFX_Matrix(12.0f, 0, 0, 12.0f, 0, 0), /*dest_width=*/0,
                        FontAntiAliasingMode::kNormal, /*subst_font=*/nullptr);
  ASSERT_TRUE(glyph_bitmap);
  EXPECT_TRUE(glyph_bitmap->GetBitmap());
  EXPECT_EQ(glyph_bitmap->GetBitmap()->GetWidth(), 6);
  EXPECT_EQ(glyph_bitmap->GetBitmap()->GetHeight(), 7);

  auto glyph_lcd =
      face->RenderGlyph(gid_x, /*is_cid_font=*/false, /*is_vertical=*/false,
                        CFX_Matrix(12.0f, 0, 0, 12.0f, 0, 0), /*dest_width=*/0,
                        FontAntiAliasingMode::kLcd, /*subst_font=*/nullptr);
  ASSERT_TRUE(glyph_lcd);
  EXPECT_TRUE(glyph_lcd->GetBitmap());
  EXPECT_EQ(glyph_lcd->GetBitmap()->GetWidth(), 24);
  EXPECT_EQ(glyph_lcd->GetBitmap()->GetHeight(), 7);

  auto glyph_mono =
      face->RenderGlyph(gid_x, /*is_cid_font=*/false, /*is_vertical=*/false,
                        CFX_Matrix(12.0f, 0, 0, 12.0f, 0, 0), /*dest_width=*/0,
                        FontAntiAliasingMode::kMono, /*subst_font=*/nullptr);
  ASSERT_TRUE(glyph_mono);
  EXPECT_TRUE(glyph_mono->GetBitmap());
  EXPECT_EQ(glyph_mono->GetBitmap()->GetWidth(), 6);
  EXPECT_EQ(glyph_mono->GetBitmap()->GetHeight(), 6);
#endif  // defined(PDF_ENABLE_FREETYPE)
}

TEST(FxSkrifaTest, TestBareCffFace) {
  if (!CFX_GEModule::IsFontations()) {
    GTEST_SKIP();
  }

  auto stream = pdfium::MakeRetain<CFX_ReadOnlySpanStream>(kFoxitSansFontData);
  auto face = CFX_Face::New(nullptr, stream, 0);
  ASSERT_TRUE(face);

  EXPECT_EQ(face->GetFontFormat(), "CFF");
  EXPECT_FALSE(face->IsTtOt());
  EXPECT_EQ(face->GetCharMapCount(), 2u);
  EXPECT_EQ(face->GetCharMapPlatformIdByIndex(0), kPlatformAppleUnicode);
  EXPECT_EQ(face->GetCharMapIdPairByIndex(0).encoding_id,
            kAppleUnicodeEncodingUnicode2_0);
  EXPECT_EQ(face->GetCharMapEncodingByIndex(0), fxge::FontEncoding::kUnicode);
  EXPECT_EQ(face->GetCharMapPlatformIdByIndex(1), kPlatformAdobe);
  EXPECT_EQ(face->GetCharMapIdPairByIndex(1).encoding_id, kAdobeEncodingCustom);
  EXPECT_EQ(face->GetCharMapEncodingByIndex(1),
            fxge::FontEncoding::kAdobeCustom);

  EXPECT_TRUE(face->SelectCharMap(fxge::FontEncoding::kAdobeCustom));
  uint32_t gid_x = face->GetCharIndex(120);
  EXPECT_EQ(gid_x, 222u);

  EXPECT_TRUE(face->SelectCharMap(fxge::FontEncoding::kUnicode));
  EXPECT_EQ(face->GetCharIndex(L'x'), gid_x);

  std::unique_ptr<CFX_Path> path =
      face->LoadGlyphPath(gid_x, 0, false, nullptr);
  ASSERT_TRUE(path);
  EXPECT_EQ(path->GetPoints().size(), 12u);
}

TEST(FxSkrifaTest, TestGetSfntTable) {
  std::string font_path = PathService::GetTestFilePath("fonts/ahem/Ahem.ttf");
  std::vector<uint8_t> bytes = GetFileContents(font_path.c_str());

  auto font = skrifa::new_font(rust::Slice<const uint8_t>(bytes), 0);
  ASSERT_TRUE(font->is_ok());

  // 'head' table (0x68656164) is 54 bytes in TrueType fonts.
  constexpr uint32_t kHeadTag = 0x68656164;
  size_t length = font->get_sfnt_table(kHeadTag, rust::Slice<uint8_t>());
  ASSERT_EQ(54u, length);

  std::vector<uint8_t> head_data(length);
  size_t read_bytes =
      font->get_sfnt_table(kHeadTag, rust::Slice<uint8_t>(head_data));
  EXPECT_EQ(54u, read_bytes);

  // Missing table tag returns 0.
  constexpr uint32_t kMissingTag = 0x78797a77;
  EXPECT_EQ(0u, font->get_sfnt_table(kMissingTag, rust::Slice<uint8_t>()));
}

TEST(FxSkrifaTest, TestCharmaps) {
  std::string font_path = PathService::GetTestFilePath("fonts/ahem/Ahem.ttf");
  std::vector<uint8_t> bytes = GetFileContents(font_path.c_str());

  auto font = skrifa::new_font(rust::Slice<const uint8_t>(bytes), 0);
  ASSERT_TRUE(font->is_ok());

  size_t count = font->get_charmap_count();
  EXPECT_EQ(count, 2u);

  // Verify charmap info and map characters to glyph IDs.
  size_t found_unicode_times = 0;
  for (size_t i = 0; i < count; ++i) {
    skrifa::CharMapInfo info;
    EXPECT_TRUE(font->get_charmap_info(i, info));
    if (info.platform_id == kPlatformWindows &&
        info.encoding_id == kWindowsEncodingUnicode) {
      ++found_unicode_times;
      // In Ahem, space (32) maps to glyph ID 3.
      EXPECT_EQ(3u, font->cmap_char_to_gid(i, 32));
      // 'A' (65) should map to non-zero glyph ID.
      EXPECT_EQ(35u, font->cmap_char_to_gid(i, 65));
    }
  }
  EXPECT_EQ(found_unicode_times, 1u);

  // Out-of-bounds queries.
  skrifa::CharMapInfo dummy_info;
  EXPECT_FALSE(font->get_charmap_info(count, dummy_info));
  EXPECT_EQ(0u, font->cmap_char_to_gid(count, 32));
}
