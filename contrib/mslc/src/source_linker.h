// Copyright (C) 2026 Lubos Dolezel

#pragma once

#include "ast.h"

#include <memory>
#include <string>
#include <vector>

namespace mslc {

struct SourceLinkResult {
	TranslationUnit unit;
	bool usesLibraries = false;
	std::vector<std::shared_ptr<std::string>> storage;
};

// Parses independently preprocessed source texts and links unresolved helpers from the first source to later ones.
SourceLinkResult linkSourceUnits(const std::vector<std::string>& sources);

// Replaces internal source-unit scopes in a diagnostic with the index of the source that wrote the name.
std::string linkedDiagnostic(std::string message, size_t unitCount);

}
