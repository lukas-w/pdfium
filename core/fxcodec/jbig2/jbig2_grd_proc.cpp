// Copyright 2015 The PDFium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

// Original code copyright 2014 Foxit Software Inc. http://www.foxitsoftware.com

#include "core/fxcodec/jbig2/jbig2_grd_proc.h"

#include <array>
#include <functional>
#include <memory>
#include <utility>

#include "core/fxcodec/fax/faxmodule.h"
#include "core/fxcodec/jbig2/jbig2_arith_decoder.h"
#include "core/fxcodec/jbig2/jbig2_bit_stream.h"
#include "core/fxcodec/jbig2/jbig2_image.h"
#include "core/fxcrt/check_op.h"
#include "core/fxcrt/pauseindicator_iface.h"
#include "core/fxcrt/span.h"

namespace {

// TODO(crbug.com/567627774): Name this constants better or merge some together.
// They are only used by DecodeArithTemplateUnopt().
constexpr std::array<const uint16_t, 3> kOptConstant9 = {
    {0x000c, 0x0009, 0x0007}};
constexpr std::array<const uint16_t, 3> kOptConstant10 = {
    {0x0007, 0x000f, 0x0007}};
constexpr std::array<const uint16_t, 3> kOptConstant11 = {
    {0x001f, 0x001f, 0x000f}};
constexpr std::array<const uint16_t, 3> kOptConstant12 = {
    {0x000f, 0x0007, 0x0003}};

// The generic region templates (6.2.5.3), for the optimized decoders that
// handle the nominal AT pixel positions.
template <int kTemplate>
struct TemplateTraits;

template <>
struct TemplateTraits<0> {
  // The context in which SLTP is decoded (6.2.5.7).
  static constexpr uint32_t kTpContext = 0x9b25;
  static constexpr uint32_t kContextMask = 0x7bf7;
  static constexpr int kRow1Shift = 0;
  static constexpr uint32_t kRow1ContextMask = 0x07f0;
  static constexpr uint32_t kRow1BitMask = 0x0010;
  static constexpr bool kHasRow2 = true;
  static constexpr int kRow2Shift = 6;
  static constexpr uint32_t kRow2ContextMask = 0xf800;
  static constexpr uint32_t kRow2BitMask = 0x0800;
  // TODO(crbug.com/567627774): Why is the height only trimmed for template 0?
  static constexpr bool kTrimHeight = true;
  // Whether the progressive decoder checks for a pause only every 50 rows.
  static constexpr bool kPauseEvery50Rows = false;
};

template <>
struct TemplateTraits<1> {
  static constexpr uint32_t kTpContext = 0x0795;
  static constexpr uint32_t kContextMask = 0x0efb;
  static constexpr int kRow1Shift = 1;
  static constexpr uint32_t kRow1ContextMask = 0x01f8;
  static constexpr uint32_t kRow1BitMask = 0x0008;
  static constexpr bool kHasRow2 = true;
  static constexpr int kRow2Shift = 4;
  static constexpr uint32_t kRow2ContextMask = 0x1e00;
  static constexpr uint32_t kRow2BitMask = 0x0200;
  static constexpr bool kTrimHeight = false;
  static constexpr bool kPauseEvery50Rows = false;
};

template <>
struct TemplateTraits<2> {
  static constexpr uint32_t kTpContext = 0x00e5;
  static constexpr uint32_t kContextMask = 0x01bd;
  static constexpr int kRow1Shift = 3;
  static constexpr uint32_t kRow1ContextMask = 0x007c;
  static constexpr uint32_t kRow1BitMask = 0x0004;
  static constexpr bool kHasRow2 = true;
  static constexpr int kRow2Shift = 1;
  static constexpr uint32_t kRow2ContextMask = 0x0380;
  static constexpr uint32_t kRow2BitMask = 0x0080;
  static constexpr bool kTrimHeight = false;
  static constexpr bool kPauseEvery50Rows = true;
};

template <>
struct TemplateTraits<3> {
  static constexpr uint32_t kTpContext = 0x0195;
  static constexpr uint32_t kContextMask = 0x01f7;
  static constexpr int kRow1Shift = 1;
  static constexpr uint32_t kRow1ContextMask = 0x03f0;
  static constexpr uint32_t kRow1BitMask = 0x0010;
  // Template 3 only looks one row up. kRow2Shift and kRow2ContextMask are
  // only used under `if constexpr (kHasRow2)`.
  static constexpr bool kHasRow2 = false;
  static constexpr uint32_t kRow2BitMask = 0;
  static constexpr bool kTrimHeight = false;
  static constexpr bool kPauseEvery50Rows = false;
};

struct LineLayout {
  uint32_t full_bytes;
  // Range of values is [1, 8].
  uint32_t last_byte_bits;
};

// Decode row `row` of an optimized generic region into `line`. `prev1` and
// `prev2` are the two rows above it. Returns false if data runs out.
template <typename Traits>
bool DecodeOpt3Row(CJBig2_ArithDecoder* decoder,
                   pdfium::span<JBig2ArithCtx> contexts,
                   uint32_t row,
                   pdfium::span<const uint8_t> prev2,
                   pdfium::span<const uint8_t> prev1,
                   pdfium::span<uint8_t> line,
                   const LineLayout& layout) {
  if (row < (Traits::kHasRow2 ? 2u : 1u)) {
    const bool has_prev1 = row > 0;
    uint32_t val_prev = has_prev1 ? prev1[0] : 0;
    uint32_t context =
        (val_prev >> Traits::kRow1Shift) & Traits::kRow1ContextMask;
    for (uint32_t cc = 0; cc < layout.full_bytes; ++cc) {
      if (has_prev1) {
        val_prev = (val_prev << 8) | prev1[cc + 1];
      }
      uint8_t byte = 0;
      for (int32_t k = 7; k >= 0; --k) {
        if (decoder->IsComplete()) {
          return false;
        }
        const int bit = decoder->Decode(&contexts[context]);
        byte |= bit << k;
        context =
            ((context & Traits::kContextMask) << 1) | bit |
            ((val_prev >> (k + Traits::kRow1Shift)) & Traits::kRow1BitMask);
      }
      line[cc] = byte;
    }
    val_prev <<= 8;
    uint8_t byte = 0;
    for (uint32_t k = 0; k < layout.last_byte_bits; ++k) {
      if (decoder->IsComplete()) {
        return false;
      }
      const int bit = decoder->Decode(&contexts[context]);
      byte |= bit << (7 - k);
      context =
          ((context & Traits::kContextMask) << 1) | bit |
          ((val_prev >> (7 - k + Traits::kRow1Shift)) & Traits::kRow1BitMask);
    }
    line[layout.full_bytes] = byte;
    return true;
  }

  uint32_t val_prev2 = 0;
  uint32_t context = 0;
  if constexpr (Traits::kHasRow2) {
    val_prev2 = prev2[0] << Traits::kRow2Shift;
    context = val_prev2 & Traits::kRow2ContextMask;
  }
  uint32_t val_prev1 = prev1[0];
  context |= (val_prev1 >> Traits::kRow1Shift) & Traits::kRow1ContextMask;
  for (uint32_t cc = 0; cc < layout.full_bytes; ++cc) {
    if constexpr (Traits::kHasRow2) {
      val_prev2 = (val_prev2 << 8) | (prev2[cc + 1] << Traits::kRow2Shift);
    }
    val_prev1 = (val_prev1 << 8) | prev1[cc + 1];
    uint8_t byte = 0;
    for (int32_t k = 7; k >= 0; --k) {
      if (decoder->IsComplete()) {
        return false;
      }
      const int bit = decoder->Decode(&contexts[context]);
      byte |= bit << k;
      context =
          ((context & Traits::kContextMask) << 1) | bit |
          ((val_prev2 >> k) & Traits::kRow2BitMask) |
          ((val_prev1 >> (k + Traits::kRow1Shift)) & Traits::kRow1BitMask);
    }
    line[cc] = byte;
  }
  val_prev2 <<= 8;
  val_prev1 <<= 8;
  uint8_t byte = 0;
  for (uint32_t k = 0; k < layout.last_byte_bits; ++k) {
    if (decoder->IsComplete()) {
      return false;
    }
    const int bit = decoder->Decode(&contexts[context]);
    byte |= bit << (7 - k);
    context =
        ((context & Traits::kContextMask) << 1) | bit |
        ((val_prev2 >> (7 - k)) & Traits::kRow2BitMask) |
        ((val_prev1 >> (7 - k + Traits::kRow1Shift)) & Traits::kRow1BitMask);
  }
  line[layout.full_bytes] = byte;
  return true;
}

LineLayout GetLineLayout(uint32_t width) {
  CHECK_GT(width, 0u);
  // Note that this deliberately represents 8 bits as:
  // full_bytes = 0 and last_byte_bits = 8.
  return {.full_bytes = (width - 1) / 8,
          .last_byte_bits = ((width - 1) & 7) + 1};
}

}  // namespace

CJBig2_GRDProc::ProgressiveArithDecodeState::ProgressiveArithDecodeState() =
    default;

CJBig2_GRDProc::ProgressiveArithDecodeState::~ProgressiveArithDecodeState() =
    default;

CJBig2_GRDProc::CJBig2_GRDProc() = default;

CJBig2_GRDProc::~CJBig2_GRDProc() = default;

bool CJBig2_GRDProc::UseTemplate0Opt3() const {
  return (GBAT[0] == 3) && (GBAT[1] == -1) && (GBAT[2] == -3) &&
         (GBAT[3] == -1) && (GBAT[4] == 2) && (GBAT[5] == -2) &&
         (GBAT[6] == -2) && (GBAT[7] == -2) && !USESKIP;
}

bool CJBig2_GRDProc::UseTemplate1Opt3() const {
  return (GBAT[0] == 3) && (GBAT[1] == -1) && !USESKIP;
}

bool CJBig2_GRDProc::UseTemplate23Opt3() const {
  return (GBAT[0] == 2) && (GBAT[1] == -1) && !USESKIP;
}

std::unique_ptr<CJBig2_Image> CJBig2_GRDProc::DecodeArith(
    CJBig2_ArithDecoder* pArithDecoder,
    pdfium::span<JBig2ArithCtx> gbContexts) {
  if (!CJBig2_Image::IsValidImageSize(GBW, GBH)) {
    return std::make_unique<CJBig2_Image>(GBW, GBH);
  }

  switch (GBTEMPLATE) {
    case 0:
      return UseTemplate0Opt3()
                 ? DecodeArithOpt3<0>(pArithDecoder, gbContexts)
                 : DecodeArithTemplateUnopt<0>(pArithDecoder, gbContexts);
    case 1:
      return UseTemplate1Opt3()
                 ? DecodeArithOpt3<1>(pArithDecoder, gbContexts)
                 : DecodeArithTemplateUnopt<1>(pArithDecoder, gbContexts);
    case 2:
      return UseTemplate23Opt3()
                 ? DecodeArithOpt3<2>(pArithDecoder, gbContexts)
                 : DecodeArithTemplateUnopt<2>(pArithDecoder, gbContexts);
    default:
      return UseTemplate23Opt3()
                 ? DecodeArithOpt3<3>(pArithDecoder, gbContexts)
                 : DecodeArithTemplate3Unopt(pArithDecoder, gbContexts);
  }
}

template <int kTemplate>
std::unique_ptr<CJBig2_Image> CJBig2_GRDProc::DecodeArithOpt3(
    CJBig2_ArithDecoder* pArithDecoder,
    pdfium::span<JBig2ArithCtx> gbContexts) {
  using Traits = TemplateTraits<kTemplate>;
  auto GBREG = std::make_unique<CJBig2_Image>(GBW, GBH);
  if (!GBREG->has_data()) {
    return nullptr;
  }

  int LTP = 0;
  const LineLayout layout = GetLineLayout(GBW);
  const uint32_t height = Traits::kTrimHeight ? GBH & 0x7fffffff : GBH;
  pdfium::span<uint8_t> row_write;
  pdfium::span<const uint8_t> row_prev1;
  pdfium::span<const uint8_t> row_prev2;
  for (uint32_t h = 0; h < height; ++h) {
    row_prev2 = row_prev1;
    row_prev1 = row_write;
    row_write = GBREG->GetLine(h);
    if (TPGDON) {
      if (pArithDecoder->IsComplete()) {
        return nullptr;
      }

      LTP = LTP ^ pArithDecoder->Decode(&gbContexts[Traits::kTpContext]);
      if (LTP) {
        GBREG->CopyLine(row_write, row_prev1);
        continue;
      }
    }
    if (!DecodeOpt3Row<Traits>(pArithDecoder, gbContexts, h, row_prev2,
                               row_prev1, row_write, layout)) {
      return nullptr;
    }
  }
  return GBREG;
}

template <int UNOPT>
std::unique_ptr<CJBig2_Image> CJBig2_GRDProc::DecodeArithTemplateUnopt(
    CJBig2_ArithDecoder* pArithDecoder,
    pdfium::span<JBig2ArithCtx> gbContexts) {
  auto GBREG = std::make_unique<CJBig2_Image>(GBW, GBH);
  if (!GBREG->has_data()) {
    return nullptr;
  }

  GBREG->Fill(false);
  int LTP = 0;
  const uint8_t MOD2 = UNOPT % 2;
  const uint8_t DIV2 = UNOPT / 2;
  const uint8_t SHIFT = 4 - UNOPT;
  pdfium::span<uint8_t> row_write;
  pdfium::span<const uint8_t> row_prev1;
  pdfium::span<const uint8_t> row_prev2;
  for (uint32_t h = 0; h < GBH; h++) {
    row_prev2 = row_prev1;
    row_prev1 = row_write;
    row_write = GBREG->GetLine(h);
    if (TPGDON) {
      if (pArithDecoder->IsComplete()) {
        return nullptr;
      }

      LTP = LTP ^ pArithDecoder->Decode(
                      &gbContexts[TemplateTraits<UNOPT>::kTpContext]);
      if (LTP) {
        GBREG->CopyLine(row_write, row_prev1);
        continue;
      }
    }

    pdfium::span<const uint8_t> row_skip;
    if (USESKIP) {
      row_skip = SKIP->GetLine(h);
    }
    pdfium::span<const uint8_t> row_gbat0 = GBREG->GetLine(h + GBAT[1]);
    pdfium::span<const uint8_t> row_gbat1;
    pdfium::span<const uint8_t> row_gbat2;
    pdfium::span<const uint8_t> row_gbat3;
    if (UNOPT == 0) {
      row_gbat1 = GBREG->GetLine(h + GBAT[3]);
      row_gbat2 = GBREG->GetLine(h + GBAT[5]);
      row_gbat3 = GBREG->GetLine(h + GBAT[7]);
    }

    uint32_t val_prev2 = GBREG->GetPixel(1 + MOD2, row_prev2);
    val_prev2 |= GBREG->GetPixel(MOD2, row_prev2) << 1;
    if (UNOPT == 1) {
      val_prev2 |= GBREG->GetPixel(0, row_prev2) << 2;
    }
    uint32_t val_prev1 = GBREG->GetPixel(2 - DIV2, row_prev1);
    val_prev1 |= GBREG->GetPixel(1 - DIV2, row_prev1) << 1;
    if (UNOPT < 2) {
      val_prev1 |= GBREG->GetPixel(0, row_prev1) << 2;
    }
    uint32_t val_current = 0;
    for (uint32_t w = 0; w < GBW; w++) {
      int bVal = 0;
      if (!USESKIP || !SKIP->GetPixel(w, row_skip)) {
        if (pArithDecoder->IsComplete()) {
          return nullptr;
        }

        uint32_t CONTEXT = val_current;
        CONTEXT |= GBREG->GetPixel(w + GBAT[0], row_gbat0) << SHIFT;
        CONTEXT |= val_prev1 << (SHIFT + 1);
        CONTEXT |= val_prev2 << kOptConstant9[UNOPT];
        if (UNOPT == 0) {
          CONTEXT |= GBREG->GetPixel(w + GBAT[2], row_gbat1) << 10;
          CONTEXT |= GBREG->GetPixel(w + GBAT[4], row_gbat2) << 11;
          CONTEXT |= GBREG->GetPixel(w + GBAT[6], row_gbat3) << 15;
        }
        bVal = pArithDecoder->Decode(&gbContexts[CONTEXT]);
        if (bVal) {
          GBREG->SetPixel(w, row_write, bVal);
        }
      }
      val_prev2 =
          ((val_prev2 << 1) | GBREG->GetPixel(w + 2 + MOD2, row_prev2)) &
          kOptConstant10[UNOPT];
      val_prev1 =
          ((val_prev1 << 1) | GBREG->GetPixel(w + 3 - DIV2, row_prev1)) &
          kOptConstant11[UNOPT];
      val_current = ((val_current << 1) | bVal) & kOptConstant12[UNOPT];
    }
  }
  return GBREG;
}

std::unique_ptr<CJBig2_Image> CJBig2_GRDProc::DecodeArithTemplate3Unopt(
    CJBig2_ArithDecoder* pArithDecoder,
    pdfium::span<JBig2ArithCtx> gbContexts) {
  auto GBREG = std::make_unique<CJBig2_Image>(GBW, GBH);
  if (!GBREG->has_data()) {
    return nullptr;
  }

  GBREG->Fill(false);
  int LTP = 0;
  pdfium::span<uint8_t> row_write;
  pdfium::span<const uint8_t> row_prev;
  for (uint32_t h = 0; h < GBH; h++) {
    row_prev = row_write;
    row_write = GBREG->GetLine(h);
    if (TPGDON) {
      if (pArithDecoder->IsComplete()) {
        return nullptr;
      }

      LTP = LTP ^ pArithDecoder->Decode(&gbContexts[0x0195]);
      if (LTP) {
        GBREG->CopyLine(row_write, row_prev);
        continue;
      }
    }

    pdfium::span<const uint8_t> row_skip;
    if (USESKIP) {
      row_skip = SKIP->GetLine(h);
    }
    pdfium::span<const uint8_t> row_gbat = GBREG->GetLine(h + GBAT[1]);

    uint32_t val_prev = GBREG->GetPixel(1, row_prev);
    val_prev |= GBREG->GetPixel(0, row_prev) << 1;
    uint32_t val_current = 0;
    for (uint32_t w = 0; w < GBW; w++) {
      int bVal = 0;
      if (!USESKIP || !SKIP->GetPixel(w, row_skip)) {
        uint32_t CONTEXT = val_current;
        CONTEXT |= GBREG->GetPixel(w + GBAT[0], row_gbat) << 4;
        CONTEXT |= val_prev << 5;
        if (pArithDecoder->IsComplete()) {
          return nullptr;
        }

        bVal = pArithDecoder->Decode(&gbContexts[CONTEXT]);
      }
      if (bVal) {
        GBREG->SetPixel(w, row_write, bVal);
      }
      val_prev = ((val_prev << 1) | GBREG->GetPixel(w + 2, row_prev)) & 0x1f;
      val_current = ((val_current << 1) | bVal) & 0x0f;
    }
  }
  return GBREG;
}

FXCODEC_STATUS CJBig2_GRDProc::StartDecodeArith(
    ProgressiveArithDecodeState* pState) {
  if (!CJBig2_Image::IsValidImageSize(GBW, GBH)) {
    progressive_status_ = FXCODEC_STATUS::kDecodeFinished;
    return FXCODEC_STATUS::kDecodeFinished;
  }
  progressive_status_ = FXCODEC_STATUS::kDecodeReady;
  std::unique_ptr<CJBig2_Image>* pImage = pState->pImage;
  if (!*pImage) {
    *pImage = std::make_unique<CJBig2_Image>(GBW, GBH);
  }
  if (!(*pImage)->has_data()) {
    *pImage = nullptr;
    progressive_status_ = FXCODEC_STATUS::kError;
    return FXCODEC_STATUS::kError;
  }
  pImage->get()->Fill(false);
  decode_type_ = 1;
  ltp_ = 0;
  line_prev2_ = {};
  line_prev1_ = {};
  line_ = {};
  loop_index_ = 0;
  return ProgressiveDecodeArith(pState);
}

FXCODEC_STATUS CJBig2_GRDProc::ProgressiveDecodeArith(
    ProgressiveArithDecodeState* pState) {
  int iline = loop_index_;

  using DecodeFunction = std::function<FXCODEC_STATUS(
      CJBig2_GRDProc&, ProgressiveArithDecodeState*)>;
  DecodeFunction func;
  switch (GBTEMPLATE) {
    case 0:
      func = UseTemplate0Opt3()
                 ? &CJBig2_GRDProc::ProgressiveDecodeArithOpt3<0>
                 : &CJBig2_GRDProc::ProgressiveDecodeArithTemplate0Unopt;
      break;
    case 1:
      func = UseTemplate1Opt3()
                 ? &CJBig2_GRDProc::ProgressiveDecodeArithOpt3<1>
                 : &CJBig2_GRDProc::ProgressiveDecodeArithTemplate1Unopt;
      break;
    case 2:
      func = UseTemplate23Opt3()
                 ? &CJBig2_GRDProc::ProgressiveDecodeArithOpt3<2>
                 : &CJBig2_GRDProc::ProgressiveDecodeArithTemplate2Unopt;
      break;
    default:
      func = UseTemplate23Opt3()
                 ? &CJBig2_GRDProc::ProgressiveDecodeArithOpt3<3>
                 : &CJBig2_GRDProc::ProgressiveDecodeArithTemplate3Unopt;
      break;
  }
  CJBig2_Image* pImage = pState->pImage->get();
  progressive_status_ = func(*this, pState);
  replace_rect_.left = 0;
  replace_rect_.right = pImage->width();
  replace_rect_.top = iline;
  replace_rect_.bottom = loop_index_;
  if (progressive_status_ == FXCODEC_STATUS::kDecodeFinished) {
    loop_index_ = 0;
  }

  return progressive_status_;
}

FXCODEC_STATUS CJBig2_GRDProc::StartDecodeMMR(
    std::unique_ptr<CJBig2_Image>* pImage,
    CJBig2_BitStream* pStream) {
  auto image = std::make_unique<CJBig2_Image>(GBW, GBH);
  auto image_span = image->span();
  if (image_span.empty()) {
    *pImage = nullptr;
    progressive_status_ = FXCODEC_STATUS::kError;
    return progressive_status_;
  }
  uint32_t bitpos = pStream->getBitPos();
  bitpos = FaxModule::FaxG4Decode(pStream->getBufSpan(), bitpos, GBW, GBH,
                                  image->stride(), image_span);
  pStream->setBitPos(bitpos);
  for (uint8_t& elem : image->span()) {
    elem = ~elem;
  }

  progressive_status_ = FXCODEC_STATUS::kDecodeFinished;
  replace_rect_.left = 0;
  replace_rect_.right = image->width();
  replace_rect_.top = 0;
  replace_rect_.bottom = image->height();
  *pImage = std::move(image);
  return progressive_status_;
}

FXCODEC_STATUS CJBig2_GRDProc::ContinueDecode(
    ProgressiveArithDecodeState* pState) {
  if (progressive_status_ != FXCODEC_STATUS::kDecodeToBeContinued) {
    return progressive_status_;
  }

  if (decode_type_ != 1) {
    progressive_status_ = FXCODEC_STATUS::kError;
    return progressive_status_;
  }
  return ProgressiveDecodeArith(pState);
}

void CJBig2_GRDProc::FinishDecode() {
  line_prev2_ = {};
  line_prev1_ = {};
  line_ = {};
}

template <int kTemplate>
FXCODEC_STATUS CJBig2_GRDProc::ProgressiveDecodeArithOpt3(
    ProgressiveArithDecodeState* pState) {
  using Traits = TemplateTraits<kTemplate>;
  CJBig2_Image* pImage = pState->pImage->get();
  if (line_.empty()) {
    line_ = pImage->span();
  }

  const LineLayout layout = GetLineLayout(GBW);
  const uint32_t height = Traits::kTrimHeight ? GBH & 0x7fffffff : GBH;
  for (; loop_index_ < height; loop_index_++) {
    if (TPGDON) {
      if (pState->pArithDecoder->IsComplete()) {
        return FXCODEC_STATUS::kError;
      }

      ltp_ = ltp_ ^ pState->pArithDecoder->Decode(
                        &pState->gbContexts[Traits::kTpContext]);
    }
    if (ltp_) {
      CopyPrevLine(pImage);
    } else if (!DecodeOpt3Row<Traits>(pState->pArithDecoder, pState->gbContexts,
                                      loop_index_, line_prev2_, line_prev1_,
                                      line_, layout)) {
      return FXCODEC_STATUS::kError;
    }

    AdvanceLine(pImage);
    if (pState->pPause &&
        (!Traits::kPauseEvery50Rows || loop_index_ % 50 == 0) &&
        pState->pPause->NeedToPauseNow()) {
      loop_index_++;
      progressive_status_ = FXCODEC_STATUS::kDecodeToBeContinued;
      return FXCODEC_STATUS::kDecodeToBeContinued;
    }
  }
  progressive_status_ = FXCODEC_STATUS::kDecodeFinished;
  return FXCODEC_STATUS::kDecodeFinished;
}

FXCODEC_STATUS CJBig2_GRDProc::ProgressiveDecodeArithTemplate0Unopt(
    ProgressiveArithDecodeState* pState) {
  CJBig2_Image* pImage = pState->pImage->get();
  pdfium::span<JBig2ArithCtx> gbContexts = pState->gbContexts;
  CJBig2_ArithDecoder* pArithDecoder = pState->pArithDecoder;
  pdfium::span<uint8_t> row_write = pImage->GetLine(loop_index_ - 1);
  pdfium::span<const uint8_t> row_prev1 = pImage->GetLine(loop_index_ - 2);
  pdfium::span<const uint8_t> row_prev2;
  for (; loop_index_ < GBH; loop_index_++) {
    row_prev2 = row_prev1;
    row_prev1 = row_write;
    row_write = pImage->GetLine(loop_index_);
    if (TPGDON) {
      if (pArithDecoder->IsComplete()) {
        return FXCODEC_STATUS::kError;
      }

      ltp_ = ltp_ ^ pArithDecoder->Decode(&gbContexts[0x9b25]);
    }
    if (ltp_) {
      pImage->CopyLine(row_write, row_prev1);
    } else {
      pdfium::span<const uint8_t> row_skip;
      if (USESKIP) {
        row_skip = SKIP->GetLine(loop_index_);
      }
      pdfium::span<const uint8_t> row_gbat0 =
          pImage->GetLine(loop_index_ + GBAT[1]);
      pdfium::span<const uint8_t> row_gbat1 =
          pImage->GetLine(loop_index_ + GBAT[3]);
      pdfium::span<const uint8_t> row_gbat2 =
          pImage->GetLine(loop_index_ + GBAT[5]);
      pdfium::span<const uint8_t> row_gbat3 =
          pImage->GetLine(loop_index_ + GBAT[7]);

      uint32_t val_prev2 = pImage->GetPixel(1, row_prev2);
      val_prev2 |= pImage->GetPixel(0, row_prev2) << 1;
      uint32_t val_prev1 = pImage->GetPixel(2, row_prev1);
      val_prev1 |= pImage->GetPixel(1, row_prev1) << 1;
      val_prev1 |= pImage->GetPixel(0, row_prev1) << 2;
      uint32_t val_current = 0;
      for (uint32_t w = 0; w < GBW; w++) {
        int bVal = 0;
        if (!USESKIP || !SKIP->GetPixel(w, row_skip)) {
          uint32_t CONTEXT = val_current;
          CONTEXT |= pImage->GetPixel(w + GBAT[0], row_gbat0) << 4;
          CONTEXT |= val_prev1 << 5;
          CONTEXT |= pImage->GetPixel(w + GBAT[2], row_gbat1) << 10;
          CONTEXT |= pImage->GetPixel(w + GBAT[4], row_gbat2) << 11;
          CONTEXT |= val_prev2 << 12;
          CONTEXT |= pImage->GetPixel(w + GBAT[6], row_gbat3) << 15;
          if (pArithDecoder->IsComplete()) {
            return FXCODEC_STATUS::kError;
          }

          bVal = pArithDecoder->Decode(&gbContexts[CONTEXT]);
        }
        if (bVal) {
          pImage->SetPixel(w, row_write, bVal);
        }
        val_prev2 =
            ((val_prev2 << 1) | pImage->GetPixel(w + 2, row_prev2)) & 0x07;
        val_prev1 =
            ((val_prev1 << 1) | pImage->GetPixel(w + 3, row_prev1)) & 0x1f;
        val_current = ((val_current << 1) | bVal) & 0x0f;
      }
    }
    if (pState->pPause && pState->pPause->NeedToPauseNow()) {
      loop_index_++;
      progressive_status_ = FXCODEC_STATUS::kDecodeToBeContinued;
      return FXCODEC_STATUS::kDecodeToBeContinued;
    }
  }
  progressive_status_ = FXCODEC_STATUS::kDecodeFinished;
  return FXCODEC_STATUS::kDecodeFinished;
}

FXCODEC_STATUS CJBig2_GRDProc::ProgressiveDecodeArithTemplate1Unopt(
    ProgressiveArithDecodeState* pState) {
  CJBig2_Image* pImage = pState->pImage->get();
  pdfium::span<JBig2ArithCtx> gbContexts = pState->gbContexts;
  CJBig2_ArithDecoder* pArithDecoder = pState->pArithDecoder;
  pdfium::span<uint8_t> row_write = pImage->GetLine(loop_index_ - 1);
  pdfium::span<const uint8_t> row_prev1 = pImage->GetLine(loop_index_ - 2);
  pdfium::span<const uint8_t> row_prev2;
  for (; loop_index_ < GBH; loop_index_++) {
    row_prev2 = row_prev1;
    row_prev1 = row_write;
    row_write = pImage->GetLine(loop_index_);
    if (TPGDON) {
      if (pArithDecoder->IsComplete()) {
        return FXCODEC_STATUS::kError;
      }

      ltp_ = ltp_ ^ pArithDecoder->Decode(&gbContexts[0x0795]);
    }
    if (ltp_) {
      pImage->CopyLine(row_write, row_prev1);
    } else {
      pdfium::span<const uint8_t> row_skip;
      if (USESKIP) {
        row_skip = SKIP->GetLine(loop_index_);
      }
      pdfium::span<const uint8_t> row_gbat =
          pImage->GetLine(loop_index_ + GBAT[1]);

      uint32_t val_prev2 = pImage->GetPixel(2, row_prev2);
      val_prev2 |= pImage->GetPixel(1, row_prev2) << 1;
      val_prev2 |= pImage->GetPixel(0, row_prev2) << 2;
      uint32_t val_prev1 = pImage->GetPixel(2, row_prev1);
      val_prev1 |= pImage->GetPixel(1, row_prev1) << 1;
      val_prev1 |= pImage->GetPixel(0, row_prev1) << 2;
      uint32_t val_current = 0;
      for (uint32_t w = 0; w < GBW; w++) {
        int bVal = 0;
        if (!USESKIP || !SKIP->GetPixel(w, row_skip)) {
          uint32_t CONTEXT = val_current;
          CONTEXT |= pImage->GetPixel(w + GBAT[0], row_gbat) << 3;
          CONTEXT |= val_prev1 << 4;
          CONTEXT |= val_prev2 << 9;
          if (pArithDecoder->IsComplete()) {
            return FXCODEC_STATUS::kError;
          }

          bVal = pArithDecoder->Decode(&gbContexts[CONTEXT]);
        }
        if (bVal) {
          pImage->SetPixel(w, row_write, bVal);
        }
        val_prev2 =
            ((val_prev2 << 1) | pImage->GetPixel(w + 3, row_prev2)) & 0x0f;
        val_prev1 =
            ((val_prev1 << 1) | pImage->GetPixel(w + 3, row_prev1)) & 0x1f;
        val_current = ((val_current << 1) | bVal) & 0x07;
      }
    }
    if (pState->pPause && pState->pPause->NeedToPauseNow()) {
      loop_index_++;
      progressive_status_ = FXCODEC_STATUS::kDecodeToBeContinued;
      return FXCODEC_STATUS::kDecodeToBeContinued;
    }
  }
  progressive_status_ = FXCODEC_STATUS::kDecodeFinished;
  return FXCODEC_STATUS::kDecodeFinished;
}

FXCODEC_STATUS CJBig2_GRDProc::ProgressiveDecodeArithTemplate2Unopt(
    ProgressiveArithDecodeState* pState) {
  CJBig2_Image* pImage = pState->pImage->get();
  pdfium::span<JBig2ArithCtx> gbContexts = pState->gbContexts;
  CJBig2_ArithDecoder* pArithDecoder = pState->pArithDecoder;
  pdfium::span<uint8_t> row_write = pImage->GetLine(loop_index_ - 1);
  pdfium::span<const uint8_t> row_prev1 = pImage->GetLine(loop_index_ - 2);
  pdfium::span<const uint8_t> row_prev2;
  for (; loop_index_ < GBH; loop_index_++) {
    row_prev2 = row_prev1;
    row_prev1 = row_write;
    row_write = pImage->GetLine(loop_index_);
    if (TPGDON) {
      if (pArithDecoder->IsComplete()) {
        return FXCODEC_STATUS::kError;
      }

      ltp_ = ltp_ ^ pArithDecoder->Decode(&gbContexts[0x00e5]);
    }
    if (ltp_) {
      pImage->CopyLine(row_write, row_prev1);
    } else {
      pdfium::span<const uint8_t> row_skip;
      if (USESKIP) {
        row_skip = SKIP->GetLine(loop_index_);
      }
      pdfium::span<const uint8_t> row_gbat =
          pImage->GetLine(loop_index_ + GBAT[1]);

      uint32_t val_prev2 = pImage->GetPixel(1, row_prev2);
      val_prev2 |= pImage->GetPixel(0, row_prev2) << 1;
      uint32_t val_prev1 = pImage->GetPixel(1, row_prev1);
      val_prev1 |= pImage->GetPixel(0, row_prev1) << 1;
      uint32_t val_current = 0;
      for (uint32_t w = 0; w < GBW; w++) {
        int bVal = 0;
        if (!USESKIP || !SKIP->GetPixel(w, row_skip)) {
          uint32_t CONTEXT = val_current;
          CONTEXT |= pImage->GetPixel(w + GBAT[0], row_gbat) << 2;
          CONTEXT |= val_prev1 << 3;
          CONTEXT |= val_prev2 << 7;
          if (pArithDecoder->IsComplete()) {
            return FXCODEC_STATUS::kError;
          }

          bVal = pArithDecoder->Decode(&gbContexts[CONTEXT]);
        }
        if (bVal) {
          pImage->SetPixel(w, row_write, bVal);
        }
        val_prev2 =
            ((val_prev2 << 1) | pImage->GetPixel(w + 2, row_prev2)) & 0x07;
        val_prev1 =
            ((val_prev1 << 1) | pImage->GetPixel(w + 2, row_prev1)) & 0x0f;
        val_current = ((val_current << 1) | bVal) & 0x03;
      }
    }
    if (pState->pPause && pState->pPause->NeedToPauseNow()) {
      loop_index_++;
      progressive_status_ = FXCODEC_STATUS::kDecodeToBeContinued;
      return FXCODEC_STATUS::kDecodeToBeContinued;
    }
  }
  progressive_status_ = FXCODEC_STATUS::kDecodeFinished;
  return FXCODEC_STATUS::kDecodeFinished;
}

FXCODEC_STATUS CJBig2_GRDProc::ProgressiveDecodeArithTemplate3Unopt(
    ProgressiveArithDecodeState* pState) {
  CJBig2_Image* pImage = pState->pImage->get();
  pdfium::span<JBig2ArithCtx> gbContexts = pState->gbContexts;
  CJBig2_ArithDecoder* pArithDecoder = pState->pArithDecoder;
  pdfium::span<uint8_t> row_write = pImage->GetLine(loop_index_ - 1);
  pdfium::span<const uint8_t> row_prev;
  for (; loop_index_ < GBH; loop_index_++) {
    row_prev = row_write;
    row_write = pImage->GetLine(loop_index_);
    if (TPGDON) {
      if (pArithDecoder->IsComplete()) {
        return FXCODEC_STATUS::kError;
      }

      ltp_ = ltp_ ^ pArithDecoder->Decode(&gbContexts[0x0195]);
    }
    if (ltp_) {
      pImage->CopyLine(row_write, row_prev);
    } else {
      pdfium::span<const uint8_t> row_skip;
      if (USESKIP) {
        row_skip = SKIP->GetLine(loop_index_);
      }
      pdfium::span<const uint8_t> row_gbat =
          pImage->GetLine(loop_index_ + GBAT[1]);

      uint32_t val_prev = pImage->GetPixel(1, row_prev);
      val_prev |= pImage->GetPixel(0, row_prev) << 1;
      uint32_t val_current = 0;
      for (uint32_t w = 0; w < GBW; w++) {
        int bVal = 0;
        if (!USESKIP || !SKIP->GetPixel(w, row_skip)) {
          uint32_t CONTEXT = val_current;
          CONTEXT |= pImage->GetPixel(w + GBAT[0], row_gbat) << 4;
          CONTEXT |= val_prev << 5;
          if (pArithDecoder->IsComplete()) {
            return FXCODEC_STATUS::kError;
          }

          bVal = pArithDecoder->Decode(&gbContexts[CONTEXT]);
        }
        if (bVal) {
          pImage->SetPixel(w, row_write, bVal);
        }
        val_prev = ((val_prev << 1) | pImage->GetPixel(w + 2, row_prev)) & 0x1f;
        val_current = ((val_current << 1) | bVal) & 0x0f;
      }
    }
    if (pState->pPause && pState->pPause->NeedToPauseNow()) {
      loop_index_++;
      progressive_status_ = FXCODEC_STATUS::kDecodeToBeContinued;
      return FXCODEC_STATUS::kDecodeToBeContinued;
    }
  }
  progressive_status_ = FXCODEC_STATUS::kDecodeFinished;
  return FXCODEC_STATUS::kDecodeFinished;
}

void CJBig2_GRDProc::AdvanceLine(const CJBig2_Image* image) {
  line_prev2_ = std::move(line_prev1_);
  auto next_line = line_.subspan(static_cast<size_t>(image->stride()));
  line_prev1_ = std::move(line_);
  line_ = std::move(next_line);
}

void CJBig2_GRDProc::CopyPrevLine(CJBig2_Image* image) {
  if (!line_prev1_.empty()) {
    image->CopyLine(line_,
                    line_prev1_.first(static_cast<size_t>(image->stride())));
  }
}
