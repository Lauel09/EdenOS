#include "mslc/mslc.h"

#include "lexer.h"
#include "parser.h"
#include "preprocessor.h"
#include "sema.h"
#include "simdgroup_matrix.h"
#include "spirv.h"

#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <exception>
#include <new>
#include <string>
#include <vector>

namespace {

	const char* const kVersion = "0.1.0";

	mslc::Stage stageFromApi(MslcStage stage) {
		switch (stage) {
			case MSLC_STAGE_VERTEX: return mslc::Stage::Vertex;
			case MSLC_STAGE_FRAGMENT: return mslc::Stage::Fragment;
			case MSLC_STAGE_KERNEL: return mslc::Stage::Kernel;
			case MSLC_STAGE_UNKNOWN: return mslc::Stage::None;
		}

		return mslc::Stage::None;
	}

	// Copies a string into a malloc'd buffer, since the C API hands ownership
	// to the caller and has no other way to say so.
	char* duplicate(const std::string& text) {
		auto* buffer = static_cast<char*>(std::malloc(text.size() + 1));
		if (!buffer) {
			return nullptr;
		}

		std::memcpy(buffer, text.c_str(), text.size() + 1);
		return buffer;
	}

	enum class ArtifactKind { VulkanExecutable, LinkageObject };

	void compileWith(const char* source, size_t sourceLength, const MslcOptions& effective,
		ArtifactKind kind, const std::vector<mslc::ClassInstanceSeed>& seeds, std::vector<uint8_t>& module,
		std::string& reflection) {
		mslc::PreprocessOptions preprocessOptions;
		if (effective.sourcePath) {
			preprocessOptions.sourcePath = effective.sourcePath;
		}
		if (effective.includeDirCount > 0 && !effective.includeDirs) {
			throw mslc::CompileError("includeDirCount is nonzero but includeDirs is NULL");
		}
		for (size_t i = 0; i < effective.includeDirCount; ++i) {
			if (!effective.includeDirs[i]) {
				throw mslc::CompileError("includeDirs has a NULL entry");
			}
			preprocessOptions.includeDirs.emplace_back(effective.includeDirs[i]);
		}

		if (effective.macroCount > 0 && !effective.macroNames) {
			throw mslc::CompileError("macroCount is nonzero but macroNames is NULL");
		}
		for (size_t i = 0; i < effective.macroCount; ++i) {
			if (!effective.macroNames[i]) {
				throw mslc::CompileError("macroNames has a NULL entry");
			}
			const char* value = effective.macroValues ? effective.macroValues[i] : nullptr;
			preprocessOptions.macros.emplace_back(effective.macroNames[i], value ? value : "1");
		}

		mslc::PreprocessedSource preprocessed = mslc::preprocess(
			std::string_view(source, sourceLength), preprocessOptions);
		mslc::addSimdgroupMatrixLibrary(preprocessed);
		mslc::Parser parser(preprocessed.tokens);
		parser.setSeeds(seeds);
		// Not const: the emitter adds the closure types of lambdas to it.
		mslc::TranslationUnit unit = [&]() {
			try {
				return parser.parse();
			} catch (const mslc::CompileError& error) {
				throw mslc::CompileError(mslc::describeOrigin(preprocessed, parser.position()) + ": "
					+ error.what());
			}
		}();
		mslc::expandResourceParameters(unit);

		mslc::spirv::Builder builder;
		const bool declaresFunctions = !unit.functions.empty() || !unit.helpers.empty();
		if (kind == ArtifactKind::LinkageObject) {
			if (effective.stage != MSLC_STAGE_UNKNOWN) {
				throw mslc::CompileError("library compilation requires stage UNKNOWN");
			}
			// Linked modules share one memory model, and a library cannot know its caller's.
			if (unit.deviceCoherence) {
				throw mslc::CompileError("coherent device memory is not lowered in a library compile");
			}
		}
		if (kind == ArtifactKind::LinkageObject && !declaresFunctions) {
			const auto& tokens = preprocessed.tokens;
			for (size_t i = 0; i < tokens.size();) {
				if (tokens[i].kind == mslc::TokenKind::EndOfFile
					|| tokens[i].kind == mslc::TokenKind::Semicolon) {
					++i;
					continue;
				}
				if (tokens.size() - i >= 4
					&& tokens[i].kind == mslc::TokenKind::Identifier && tokens[i].text == "using"
					&& tokens[i + 1].kind == mslc::TokenKind::Identifier && tokens[i + 1].text == "namespace"
					&& tokens[i + 2].kind == mslc::TokenKind::Identifier && tokens[i + 2].text == "metal"
					&& tokens[i + 3].kind == mslc::TokenKind::Semicolon) {
					i += 4;
					continue;
				}
				throw mslc::CompileError(mslc::describeOrigin(preprocessed, i)
					+ ": library compilation supports only empty translation units");
			}
			using namespace mslc::spirv;
			builder.emit(OpCapability, {static_cast<uint32_t>(Capability::Shader)});
			builder.emit(OpCapability, {static_cast<uint32_t>(Capability::Linkage)});
			builder.emit(OpCapability, {static_cast<uint32_t>(Capability::PhysicalStorageBufferAddresses)});
			builder.setSection(Section::MemoryModel);
			builder.emit(OpMemoryModel, {static_cast<uint32_t>(AddressingModel::PhysicalStorageBuffer64),
				static_cast<uint32_t>(MemoryModel::GLSL450)});
			builder.finalizeLibrary(module);
			return;
		}

		const bool object = kind == ArtifactKind::LinkageObject;
		// A Linkage object may be all helpers; a Vulkan executable may not.
		const bool hasEntryPoint = std::any_of(unit.functions.begin(), unit.functions.end(),
			[](const mslc::FunctionDecl& function) { return !function.isHelper(); });
		if (!object && !hasEntryPoint && effective.stage == MSLC_STAGE_UNKNOWN) {
			// Metal makes a library with no functions of a source with no entry point, and Vulkan has no module
			// without one, so there is no module. The source is still compiled as a Linkage object would be, so
			// an error in it is reported, and the reflection lists no entry point.
			mslc::ModuleOptions libraryOptions;
			libraryOptions.linkageObject = true;
			mslc::spirv::Builder scratch;
			reflection = mslc::emitModule(scratch, unit, {}, libraryOptions);
			module.clear();
			return;
		}
		const auto entryPoints = object && !hasEntryPoint ? std::vector<const mslc::FunctionDecl*>()
			: mslc::selectEntryPoints(unit, stageFromApi(effective.stage));
		mslc::ModuleOptions moduleOptions;
		moduleOptions.localSizeX = effective.localSizeX ? effective.localSizeX : 1;
		moduleOptions.localSizeY = effective.localSizeY ? effective.localSizeY : 1;
		moduleOptions.localSizeZ = effective.localSizeZ ? effective.localSizeZ : 1;
		moduleOptions.separateImageSet = effective.imageSetPolicy == MSLC_SET_IMAGES;
		moduleOptions.maskGridSize = effective.maskGridSize != 0;
		moduleOptions.storageMipCounts = effective.storageMipCounts != 0;
		moduleOptions.linkageObject = object;
		reflection = mslc::emitModule(builder, unit, entryPoints, moduleOptions);
		if (object) {
			builder.finalizeLibrary(module);
			return;
		}
		if (!builder.finalize(module)) {
			throw mslc::CompileError("emitted no entry point, so the module is not loadable");
		}
	}

	// A function template's instance can name an instance of a class template that nothing made before (see
	// NeedClassInstance): the file is compiled again with that instance made up front. Each round adds one,
	// and a repeat is an error, so the rounds end; one asked for again by an earlier function template is made earlier.
	void compile(const char* source, size_t sourceLength, const MslcOptions& effective,
		ArtifactKind kind, std::vector<uint8_t>& module, std::string& reflection) {
		constexpr size_t kMaxSeedRounds = 64;
		std::vector<mslc::ClassInstanceSeed> seeds;
		for (;;) {
			try {
				compileWith(source, sourceLength, effective, kind, seeds, module, reflection);
				return;
			} catch (const mslc::NeedClassInstance& need) {
				if (seeds.size() >= kMaxSeedRounds) {
					throw mslc::CompileError("function templates name more than " + std::to_string(kMaxSeedRounds)
						+ " class template instances that nothing else names (at \"" + need.seed.instance + "\")");
				}
				const auto seeded = std::find_if(seeds.begin(), seeds.end(), [&](const mslc::ClassInstanceSeed& each) {
					return each.instance == need.seed.instance;
				});
				if (seeded == seeds.end()) {
					seeds.push_back(need.seed);
				} else if (need.seed.notBefore < seeded->notBefore) {
					// A function template declared earlier names it too: it is made where that one ends.
					seeded->notBefore = need.seed.notBefore;
				} else {
					throw mslc::CompileError("the class template instance \"" + need.seed.instance + "\" is asked for again "
						"where it was already made");
				}
			}
		}
	}

#ifdef MSLC_LIBRARY_ALLOCATION_TEST
	thread_local int libraryFailAllocation = 0;
#endif
	void* libraryAllocate(size_t size, int site) noexcept {
#ifdef MSLC_LIBRARY_ALLOCATION_TEST
		if (libraryFailAllocation == site) {
			return nullptr;
		}
#else
		(void)site;
#endif
		return std::malloc(size);
	}

	// A struct declared in a block is kept under "<local N>::Name"; a diagnostic names it as the source does.
	std::string asWritten(std::string message) {
		for (size_t at = 0; (at = message.find("<local ", at)) != std::string::npos;) {
			const size_t end = message.find(">::", at);
			if (end == std::string::npos) {
				break;
			}
			message.erase(at, end + 3 - at);
		}
		return message;
	}

	int libraryError(const char* text, int status, char** outError) noexcept {
		if (outError) {
			const size_t size = std::strlen(text) + 1;
			*outError = static_cast<char*>(libraryAllocate(size, 2));
			if (!*outError) {
				return 2;
			}
			std::memcpy(*outError, text, size);
		}
		return status;
	}

}

extern "C" {

#ifdef MSLC_LIBRARY_ALLOCATION_TEST
void mslc_test_library_fail_allocation(int site) {
	libraryFailAllocation = site;
}
#endif

int mslc_compile_library(const char* source, size_t sourceLength, const MslcOptions* options,
	uint8_t** outSpirv, size_t* outSpirvSize, char** outError) {
	if (outSpirv) *outSpirv = nullptr;
	if (outSpirvSize) *outSpirvSize = 0;
	if (outError) *outError = nullptr;
	try {
		if (!source) return libraryError("no source given", 1, outError);
		MslcOptions effective;
		mslc_default_options(&effective);
		if (options) effective = *options;
		std::vector<uint8_t> module;
		std::string reflection;
		compile(source, sourceLength, effective, ArtifactKind::LinkageObject, module, reflection);
		auto* buffer = static_cast<uint8_t*>(libraryAllocate(module.size(), 1));
		if (!buffer) return libraryError("internal error: allocation failure", 2, outError);
		std::memcpy(buffer, module.data(), module.size());
		if (outSpirv) *outSpirv = buffer;
		else std::free(buffer);
		if (outSpirvSize) *outSpirvSize = module.size();
		return 0;
	} catch (const mslc::CompileError& error) {
		return libraryError(asWritten(error.what()).c_str(), 1, outError);
	} catch (const std::exception& error) {
		return libraryError(error.what(), 2, outError);
	} catch (...) {
		return libraryError("internal error: unknown exception", 2, outError);
	}
}

void mslc_default_options(MslcOptions* options) {
	if (!options) {
		return;
	}

	options->stage = MSLC_STAGE_UNKNOWN;
	options->localSizeX = 1;
	options->localSizeY = 1;
	options->localSizeZ = 1;
	options->imageSetPolicy = MSLC_SET_COMBINED;
	options->sourcePath = nullptr;
	options->includeDirs = nullptr;
	options->includeDirCount = 0;
	options->macroNames = nullptr;
	options->macroValues = nullptr;
	options->macroCount = 0;
	options->maskGridSize = 0;
	options->storageMipCounts = 0;
}

int mslc_translate(const char* source, size_t sourceLength, const MslcOptions* options,
	uint8_t** outSpirv, size_t* outSpirvSize, char** outReflection, char** outError) {

	if (outSpirv) {
		*outSpirv = nullptr;
	}
	if (outSpirvSize) {
		*outSpirvSize = 0;
	}
	if (outReflection) {
		*outReflection = nullptr;
	}
	if (outError) {
		*outError = nullptr;
	}

	if (!source) {
		if (outError) {
			*outError = duplicate("no source given");
		}
		return 1;
	}

	MslcOptions effective;
	mslc_default_options(&effective);
	if (options) {
		effective = *options;
	}

	try {
		std::vector<uint8_t> module;
		std::string reflection;
		compile(source, sourceLength, effective, ArtifactKind::VulkanExecutable, module, reflection);

		// The reflection is a complete document already: the emitter built it
		// around the entry points it emitted, and there is more than one of them
		// whenever the source declared more than one.
		const std::string& document = reflection;

		if (!module.empty()) {
			auto* buffer = static_cast<uint8_t*>(std::malloc(module.size()));
			if (!buffer) {
				throw std::bad_alloc();
			}
			std::memcpy(buffer, module.data(), module.size());

			if (outSpirv) {
				*outSpirv = buffer;
			} else {
				std::free(buffer);
			}

			if (outSpirvSize) {
				*outSpirvSize = module.size();
			}
		}

		if (outReflection) {
			*outReflection = duplicate(document);
		}

		return 0;
	} catch (const mslc::CompileError& error) {
		if (outError) {
			*outError = duplicate(asWritten(error.what()).c_str());
		}
		return 1;
	} catch (const std::exception& error) {
		if (outError) {
			*outError = duplicate(std::string("internal error: ") + error.what());
		}
		return 2;
	}
}

int mslc_validate(const uint8_t* spirv, size_t spirvSize, char** outError) {
	// Structural validation is done by spirv-val, which mslc does not link.
	// Reporting that honestly is better than returning success for a check
	// that did not run.
	(void)spirv;
	(void)spirvSize;

	if (outError) {
		*outError = duplicate("mslc was built without SPIRV-Tools, so mslc_validate cannot run; "
			"validate with spirv-val instead");
	}

	return 1;
}

void mslc_free(void* buffer) {
	std::free(buffer);
}

const char* mslc_version(void) {
	return kVersion;
}

}
