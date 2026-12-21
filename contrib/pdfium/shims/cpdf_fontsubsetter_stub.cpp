// SPDX-License-Identifier: MPL-2.0
// Minimal CPDF_FontSubsetter stub when harfbuzz-subset is not enabled in PDFium.
#include "core/fpdfapi/edit/cpdf_fontsubsetter.h"

#include "core/fpdfapi/parser/cpdf_dictionary.h"
#include "core/fpdfapi/parser/cpdf_object.h"
#include "core/fpdfapi/parser/cpdf_stream.h"

CPDF_FontSubsetter::CPDF_FontSubsetter(CPDF_Document* doc) : doc_(doc) {}
CPDF_FontSubsetter::~CPDF_FontSubsetter() = default;

std::map<uint32_t, RetainPtr<const CPDF_Object>>
CPDF_FontSubsetter::GenerateObjectOverrides(
    pdfium::span<const uint32_t> new_obj_nums) {
  (void)new_obj_nums;
  return {};
}

CPDF_FontSubsetter::SubsetCandidate::SubsetCandidate() = default;
CPDF_FontSubsetter::SubsetCandidate::~SubsetCandidate() = default;
