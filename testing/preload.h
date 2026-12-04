// Copyright 2026 The PDFium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef TESTING_PRELOAD_H_
#define TESTING_PRELOAD_H_

namespace pdfium {

// Preloads symbols on Windows to avoid ASAN symbolization deadlocks. No-op on
// other platforms.
void PreloadSymbols();

}  // namespace pdfium

#endif  // TESTING_PRELOAD_H_
