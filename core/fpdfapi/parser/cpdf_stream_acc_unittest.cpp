// Copyright 2018 The PDFium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "core/fpdfapi/parser/cpdf_stream_acc.h"

#include <stdint.h>

#include <algorithm>
#include <array>
#include <utility>

#include "core/fpdfapi/parser/cpdf_dictionary.h"
#include "core/fpdfapi/parser/cpdf_name.h"
#include "core/fpdfapi/parser/cpdf_stream.h"
#include "core/fxcodec/flate/flatemodule.h"
#include "core/fxcrt/data_vector.h"
#include "core/fxcrt/fx_safe_types.h"
#include "core/fxcrt/fx_stream.h"
#include "core/fxcrt/numerics/safe_conversions.h"
#include "core/fxcrt/stl_util.h"
#include "testing/gmock/include/gmock/gmock.h"
#include "testing/gtest/include/gtest/gtest.h"
#include "testing/invalid_seekable_read_stream.h"

namespace {

class MutableSeekableReadStream final : public IFX_SeekableReadStream {
 public:
  CONSTRUCT_VIA_MAKE_RETAIN;

  void OverwriteByte(size_t index, uint8_t value) { data_[index] = value; }

  // IFX_SeekableReadStream:
  FX_FILESIZE GetSize() override {
    return pdfium::checked_cast<FX_FILESIZE>(data_.size());
  }
  bool ReadBlockAtOffset(pdfium::span<uint8_t> buffer,
                         FX_FILESIZE offset) override {
    if (buffer.empty() || offset < 0) {
      return false;
    }
    FX_SAFE_SIZE_T end = buffer.size();
    end += offset;
    if (!end.IsValid() || end.ValueOrDie() > data_.size()) {
      return false;
    }
    const size_t start = pdfium::checked_cast<size_t>(offset);
    fxcrt::Copy(pdfium::span(data_).subspan(start, buffer.size()), buffer);
    return true;
  }

 private:
  explicit MutableSeekableReadStream(pdfium::span<const uint8_t> initial)
      : data_(initial.begin(), initial.end()) {}
  ~MutableSeekableReadStream() override = default;

  DataVector<uint8_t> data_;
};

}  // namespace

TEST(StreamAccTest, ReadRawDataFailed) {
  auto stream = pdfium::MakeRetain<CPDF_Stream>(
      pdfium::MakeRetain<InvalidSeekableReadStream>(1024),
      pdfium::MakeRetain<CPDF_Dictionary>());
  auto stream_acc = pdfium::MakeRetain<CPDF_StreamAcc>(std::move(stream));
  stream_acc->LoadAllDataRaw();
  EXPECT_TRUE(stream_acc->GetSpan().empty());
}

// Regression test for crbug.com/1361849. Should not trigger dangling pointer
// failure with UnownedPtr.
TEST(StreamAccTest, DataStreamLifeTime) {
  static constexpr uint8_t kData[] = {'a', 'b', 'c'};
  auto stream = pdfium::MakeRetain<CPDF_Stream>(kData);
  auto stream_acc = pdfium::MakeRetain<CPDF_StreamAcc>(stream);
  stream_acc->LoadAllDataRaw();
  stream.Reset();
  auto span = stream_acc->GetSpan();
  EXPECT_TRUE(
      std::equal(std::begin(kData), std::end(kData), span.begin(), span.end()));
}

TEST(StreamAccTest, MemoryStreamMutationPreservesLoadedData) {
  static constexpr auto kInitial = std::to_array<uint8_t>({'a', 'b', 'c', 'd'});
  static constexpr auto kTakeReplacement = std::to_array<uint8_t>({'x', 'y'});
  static constexpr auto kSetReplacement =
      std::to_array<uint8_t>({'1', '2', '3'});

  auto stream = pdfium::MakeRetain<CPDF_Stream>(kInitial);
  auto stream_acc = pdfium::MakeRetain<CPDF_StreamAcc>(stream);
  stream_acc->LoadAllDataRaw();

  stream->TakeData(
      DataVector<uint8_t>(kTakeReplacement.begin(), kTakeReplacement.end()));
  EXPECT_THAT(stream_acc->GetSpan(), testing::ElementsAre('a', 'b', 'c', 'd'));

  stream->SetData(kSetReplacement);
  EXPECT_THAT(stream_acc->GetSpan(), testing::ElementsAre('a', 'b', 'c', 'd'));
}

TEST(StreamAccTest, ImageAccFlateDataSurvivesStreamMutation) {
  static constexpr auto kImagePayload =
      std::to_array<uint8_t>({'i', 'm', 'g', '_', 'd', 'a', 't', 'a'});
  DataVector<uint8_t> encoded = FlateModule::Encode(kImagePayload);
  ASSERT_FALSE(encoded.empty());
  const DataVector<uint8_t> expected_encoded = encoded;

  auto dict = pdfium::MakeRetain<CPDF_Dictionary>();
  dict->SetNewFor<CPDF_Name>("Subtype", "Image");
  dict->SetNewFor<CPDF_Name>("Filter", "FlateDecode");
  auto stream =
      pdfium::MakeRetain<CPDF_Stream>(std::move(encoded), std::move(dict));

  auto stream_acc = pdfium::MakeRetain<CPDF_StreamAcc>(stream);
  stream_acc->LoadAllDataImageAcc(0);
  EXPECT_EQ("FlateDecode", stream_acc->GetImageDecoder());
  ASSERT_EQ(expected_encoded, DataVector<uint8_t>(stream_acc->GetSpan().begin(),
                                                  stream_acc->GetSpan().end()));

  static constexpr auto kReplacement = std::to_array<uint8_t>({'n', 'e', 'w'});
  stream->SetDataAndRemoveFilter(kReplacement);
  EXPECT_EQ("FlateDecode", stream_acc->GetImageDecoder());
  EXPECT_EQ(expected_encoded, DataVector<uint8_t>(stream_acc->GetSpan().begin(),
                                                  stream_acc->GetSpan().end()));
}

TEST(StreamAccTest, FilteredDataSurvivesStreamMutation) {
  static constexpr auto kPlaintext =
      std::to_array<uint8_t>({'h', 'e', 'l', 'l', 'o'});
  DataVector<uint8_t> encoded = FlateModule::Encode(kPlaintext);
  ASSERT_FALSE(encoded.empty());

  auto dict = pdfium::MakeRetain<CPDF_Dictionary>();
  dict->SetNewFor<CPDF_Name>("Filter", "FlateDecode");
  auto stream =
      pdfium::MakeRetain<CPDF_Stream>(std::move(encoded), std::move(dict));

  auto stream_acc = pdfium::MakeRetain<CPDF_StreamAcc>(stream);
  stream_acc->LoadAllDataFiltered();
  ASSERT_THAT(stream_acc->GetSpan(),
              testing::ElementsAre('h', 'e', 'l', 'l', 'o'));

  stream->TakeData({'z'});
  EXPECT_THAT(stream_acc->GetSpan(),
              testing::ElementsAre('h', 'e', 'l', 'l', 'o'));
}

TEST(StreamAccTest, MutableSeekableStreamSnapshotAndEmptyRead) {
  static constexpr auto kInitial = std::to_array<uint8_t>({'a', 'b', 'c'});
  auto backing = pdfium::MakeRetain<MutableSeekableReadStream>(kInitial);
  EXPECT_FALSE(backing->IsReadOnlySpanStream());

  auto stream = pdfium::MakeRetain<CPDF_Stream>(
      backing, pdfium::MakeRetain<CPDF_Dictionary>());
  auto stream_acc = pdfium::MakeRetain<CPDF_StreamAcc>(stream);
  stream_acc->LoadAllDataRaw();

  RetainPtr<CPDF_Stream> cloned = ToStream(stream->Clone());
  ASSERT_TRUE(cloned);

  // Mutating the non-span backing stream must not affect `stream_acc` or the
  // cloned stream.
  backing->OverwriteByte(0, 'z');
  EXPECT_THAT(stream_acc->GetSpan(), testing::ElementsAre('a', 'b', 'c'));

  auto clone_acc = pdfium::MakeRetain<CPDF_StreamAcc>(cloned);
  clone_acc->LoadAllDataRaw();
  EXPECT_THAT(clone_acc->GetSpan(), testing::ElementsAre('a', 'b', 'c'));

  auto empty_file_stream = pdfium::MakeRetain<CPDF_Stream>(
      pdfium::MakeRetain<InvalidSeekableReadStream>(0),
      pdfium::MakeRetain<CPDF_Dictionary>());
  auto empty_acc = pdfium::MakeRetain<CPDF_StreamAcc>(empty_file_stream);
  empty_acc->LoadAllDataRaw();
  EXPECT_TRUE(empty_acc->GetSpan().empty());
}
