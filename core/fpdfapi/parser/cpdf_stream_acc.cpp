// Copyright 2016 The PDFium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

// Original code copyright 2014 Foxit Software Inc. http://www.foxitsoftware.com

#include "core/fpdfapi/parser/cpdf_stream_acc.h"

#include <utility>

#include "core/fdrm/fx_crypt.h"
#include "core/fpdfapi/parser/cpdf_dictionary.h"
#include "core/fpdfapi/parser/cpdf_stream.h"
#include "core/fpdfapi/parser/fpdf_parser_decode.h"
#include "core/fxcrt/cfx_read_only_container_stream.h"
#include "core/fxcrt/check_op.h"
#include "core/fxcrt/compiler_specific.h"
#include "core/fxcrt/data_vector.h"

CPDF_StreamAcc::CPDF_StreamAcc(RetainPtr<const CPDF_Stream> pStream)
    : stream_(std::move(pStream)) {}

CPDF_StreamAcc::~CPDF_StreamAcc() = default;

void CPDF_StreamAcc::LoadAllData(bool bRawAccess,
                                 uint32_t estimated_size,
                                 bool bImageAcc) {
  if (bRawAccess) {
    DCHECK(!estimated_size);
    DCHECK(!bImageAcc);
  }

  if (!stream_) {
    return;
  }

  bool bProcessRawData = bRawAccess || !stream_->HasFilter();
  if (bProcessRawData) {
    ProcessRawData();
  } else {
    ProcessFilteredData(estimated_size, bImageAcc);
  }
}

void CPDF_StreamAcc::LoadAllDataFiltered() {
  LoadAllData(false, 0, false);
}

void CPDF_StreamAcc::LoadAllDataFilteredWithEstimatedSize(
    uint32_t estimated_size) {
  LoadAllData(false, estimated_size, false);
}

void CPDF_StreamAcc::LoadAllDataImageAcc(uint32_t estimated_size) {
  LoadAllData(false, estimated_size, true);
}

void CPDF_StreamAcc::LoadAllDataRaw() {
  LoadAllData(true, 0, false);
}

RetainPtr<const CPDF_Stream> CPDF_StreamAcc::GetStream() const {
  return stream_;
}

int CPDF_StreamAcc::GetLength1ForTest() const {
  return stream_->GetDict()->GetIntegerFor("Length1");
}

RetainPtr<const CPDF_Dictionary> CPDF_StreamAcc::GetImageParam() const {
  return image_param_;
}

uint32_t CPDF_StreamAcc::GetSize() const {
  return GetSpan().size();
}

pdfium::span<const uint8_t> CPDF_StreamAcc::GetSpan() const {
  return data_ ? data_->span() : pdfium::span<const uint8_t>();
}

uint64_t CPDF_StreamAcc::KeyForCache() const {
  return stream_ ? stream_->KeyForCache() : 0;
}

DataVector<uint8_t> CPDF_StreamAcc::ComputeDigest() const {
  return CryptSha1Generate(GetSpan());
}

void CPDF_StreamAcc::ProcessRawData() {
  data_ = stream_->SnapshotData();
}

void CPDF_StreamAcc::ProcessFilteredData(uint32_t estimated_size,
                                         bool bImageAcc) {
  data_ = stream_->SnapshotData();
  if (!data_) {
    return;
  }

  std::optional<DecoderArray> decoder_array =
      GetDecoderArray(stream_->GetDict());
  if (!decoder_array.has_value() || decoder_array.value().empty()) {
    return;
  }

  std::optional<PDFDataDecodeResult> result = PDF_DataDecode(
      GetSpan(), estimated_size, bImageAcc, decoder_array.value());
  if (!result.has_value()) {
    return;
  }

  image_decoder_ = std::move(result.value().image_encoding);
  image_param_ = std::move(result.value().image_params);

  if (result.value().data.empty()) {
    return;
  }

  data_ = pdfium::MakeRetain<CFX_ReadOnlyDataVectorStream>(
      std::move(result.value().data));
}
