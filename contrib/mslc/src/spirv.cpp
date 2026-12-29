#include "spirv.h"
#include "translation_budget.h"

#include <cstring>
#include <iterator>

namespace mslc {
namespace spirv {

namespace {

	// Opcodes that belong in a fixed section regardless of where the caller
	// thinks it is. A function body routinely needs a constant, and letting
	// that switch the section would emit the rest of the body into the types
	// block, ahead of the function. Routing here rather than at each call site
	// means the caller cannot get it wrong.
	Section sectionForOpcode(uint16_t opcode) {
		switch (opcode) {
			// Capabilities come first in the logical layout, whatever the
			// caller believes it is emitting. A capability raised while a type
			// was being declared landed in the graph-definitions section, and
			// spirv-val rejects the whole module for it.
			case OpCapability:
				return Section::Capabilities;

			// Likewise an extension, which follows the capabilities.
			case OpExtension:
				return Section::Extensions;

			case OpTypeVoid:
			case OpTypeBool:
			case OpTypeInt:
			case OpTypeFloat:
			case OpTypeVector:
			case OpTypeMatrix:
			case OpTypeArray:
			case OpTypeRuntimeArray:
			case OpTypeStruct:
			case OpTypePointer:
			case OpTypeFunction:
			case OpTypeImage:
			case OpTypeSampler:
			case OpTypeSampledImage:
			case OpConstant:
			case OpConstantTrue:
			case OpConstantFalse:
			case OpConstantComposite:
			case OpConstantNull:
			case OpSpecConstant:
			case OpSpecConstantTrue:
			case OpSpecConstantFalse:
			case OpSpecConstantComposite:
			case OpSpecConstantOp:
			case OpVariable:
			case OpUndef:
				return Section::TypesGlobals;

			case OpFunction:
			case OpFunctionParameter:
			case OpFunctionEnd:
			case OpLabel:
				return Section::Functions;

			// Annotations have their own section, and it comes after the entry
			// points. Emitting a decoration into whatever section the caller
			// happens to be in puts it ahead of OpEntryPoint, which the logical
			// layout forbids and spirv-val rejects as an invalid section.
			case OpDecorate:
			case OpMemberDecorate:
			case OpDecorationGroup:
			case OpGroupDecorate:
			case OpGroupMemberDecorate:
			case OpDecorateId:
			case OpDecorateString:
			case OpMemberDecorateString:
				return Section::Annotations;

			case OpExtInstImport:
				return Section::ExtInstImports;

			// Debug names, which likewise have a fixed section.
			case OpName:
			case OpMemberName:
			case OpSource:
			case OpSourceContinued:
			case OpSourceExtension:
			case OpModuleProcessed:
				return Section::Debug;

			default:
				return Section::Invalid;
		}
	}

	// The section order the specification mandates.
	const Section kSectionOrder[] = {
		Section::Capabilities,
		Section::Extensions,
		Section::ExtInstImports,
		Section::MemoryModel,
		Section::EntryPoints,
		Section::ExecutionModes,
		Section::Debug,
		Section::Annotations,
		Section::TypesGlobals,
		Section::Functions,
	};

}

// The section an opcode belongs in, given where the caller is emitting. A
// member because it reads the current section.
Section Builder::pickSection(uint16_t opcode) const {
	const Section forced = sectionForOpcode(opcode);
	return forced != Section::Invalid ? forced : _currentSection;
}

Id Builder::emit(uint16_t opcode, std::vector<uint32_t> operands) {
	TranslationBudget::currentInstruction("SPIR-V emission", operands.size() * sizeof(uint32_t));
	Instruction instruction;
	instruction.opcode = opcode;
	instruction.words = std::move(operands);

	_sections[pickSection(opcode)].push_back(std::move(instruction));

	// Ids are allocated independently of emission, so the caller decides which
	// value to return. Returning the next id keeps call sites terse.
	return _nextId++;
}

void Builder::emitNoResult(uint16_t opcode, std::vector<uint32_t> operands) {
	TranslationBudget::currentInstruction("SPIR-V emission", operands.size() * sizeof(uint32_t));
	Instruction instruction;
	instruction.opcode = opcode;
	instruction.words = std::move(operands);
	_sections[pickSection(opcode)].push_back(std::move(instruction));
}

void Builder::appendEntryPointInterface(Id entryPointId, Id variable) {
	for (Instruction& instruction: _sections[Section::EntryPoints]) {
		if (instruction.opcode == OpEntryPoint && instruction.words.size() >= 2
			&& instruction.words[1] == entryPointId) {
			instruction.words.push_back(variable);
			return;
		}
	}
}

Id Builder::emitTyped(uint16_t opcode, Id resultType, std::vector<uint32_t> operands) {
	TranslationBudget::currentInstruction("SPIR-V emission", (operands.size() + 2) * sizeof(uint32_t));
	// A value-producing instruction is laid out as
	// [result type, result id, operands...]. Both leading words are needed:
	// omitting the id makes the first real operand be read as the result, which
	// shows up as ids defined twice or as a zero id.
	const Id id = _nextId++;
	operands.insert(operands.begin(), id);
	operands.insert(operands.begin(), resultType);

	Instruction instruction;
	instruction.opcode = opcode;
	instruction.words = std::move(operands);
	_sections[pickSection(opcode)].push_back(std::move(instruction));
	_valueTypes[id] = resultType;
	return id;
}

Id Builder::emitDecl(uint16_t opcode, std::vector<uint32_t> operands) {
	TranslationBudget::currentInstruction("SPIR-V emission", (operands.size() + 1) * sizeof(uint32_t));
	if (opcode >= OpTypeVoid && opcode <= OpTypeFunction) {
		TranslationBudget::currentType("SPIR-V type declaration");
	}
	const Id id = _nextId++;

	// The result id is the first operand of every declaration.
	operands.insert(operands.begin(), id);

	Instruction instruction;
	instruction.opcode = opcode;
	instruction.words = std::move(operands);
	_sections[pickSection(opcode)].push_back(std::move(instruction));

	return id;
}

Id Builder::emitDeclTyped(uint16_t opcode, Id resultType, std::vector<uint32_t> operands) {
	TranslationBudget::currentInstruction("SPIR-V emission", (operands.size() + 2) * sizeof(uint32_t));
	const Id id = _nextId++;

	// A local lives in the function, unlike every other OpVariable.
	const bool isLocal = opcode == OpVariable && !operands.empty()
		&& operands[0] == static_cast<uint32_t>(StorageClass::Function);

	operands.insert(operands.begin(), id);
	operands.insert(operands.begin(), resultType);

	Instruction instruction;
	instruction.opcode = opcode;
	instruction.words = std::move(operands);

	if (isLocal) {
		_functionLocals[_currentFunction].push_back(std::move(instruction));
	} else {
		_sections[pickSection(opcode)].push_back(std::move(instruction));
	}

	// The object a variable names is a value the body can load from, so record
	// its type the same way a value-producing instruction would.
	_valueTypes[id] = resultType;

	return id;
}

void Builder::emitDeclTypedAt(uint16_t opcode, Id resultType, Id resultId,
	std::vector<uint32_t> operands) {
	TranslationBudget::currentInstruction("SPIR-V emission", (operands.size() + 2) * sizeof(uint32_t));

	operands.insert(operands.begin(), resultId);
	operands.insert(operands.begin(), resultType);

	Instruction instruction;
	instruction.opcode = opcode;
	instruction.words = std::move(operands);
	_sections[pickSection(opcode)].push_back(std::move(instruction));

	// A function's id is what its locals are keyed by, and it is known only here,
	// where the OpFunction carrying it is emitted.
	if (opcode == OpFunction) {
		_currentFunction = resultId;
	}

	_valueTypes[resultId] = resultType;
}

size_t Builder::functionsMark() const {
	const auto found = _sections.find(Section::Functions);
	return found == _sections.end() ? 0 : found->second.size();
}

std::vector<Instruction> Builder::takeFunctionsFrom(size_t mark) {
	std::vector<Instruction>& body = _sections[Section::Functions];
	std::vector<Instruction> taken(std::make_move_iterator(body.begin() + static_cast<std::ptrdiff_t>(mark)),
		std::make_move_iterator(body.end()));
	body.erase(body.begin() + static_cast<std::ptrdiff_t>(mark), body.end());
	return taken;
}

size_t Builder::localsMark() const {
	const auto found = _functionLocals.find(_currentFunction);
	return found == _functionLocals.end() ? 0 : found->second.size();
}

void Builder::truncateLocals(size_t mark) {
	const auto found = _functionLocals.find(_currentFunction);
	if (found != _functionLocals.end()) { found->second.resize(mark); }
}

void Builder::appendFunctions(std::vector<Instruction> instructions) {
	std::vector<Instruction>& body = _sections[Section::Functions];
	body.insert(body.end(), std::make_move_iterator(instructions.begin()),
		std::make_move_iterator(instructions.end()));
}

Id Builder::typeOf(Id value) const {
	auto it = _valueTypes.find(value);
	return it == _valueTypes.end() ? InvalidId : it->second;
}

std::optional<uint32_t> Builder::literalOf(Id value) const {
	// An OpConstant is [result type, result id, literal words...].
	if (const auto types = _sections.find(Section::TypesGlobals); types != _sections.end()) {
		for (const Instruction& instruction: types->second) {
			if (instruction.opcode == OpConstant && instruction.words.size() == 3 && instruction.words[1] == value) {
				return instruction.words[2];
			}
		}
	}
	return std::nullopt;
}

void Builder::setType(Id value, Id type) {
	_valueTypes[value] = type;
}

void Builder::appendString(std::vector<uint32_t>& words, const std::string& text) {
	// Padded to a whole number of words, NUL-terminated, packed
	// little-endian regardless of host byte order.
	const size_t wordCount = (text.size() + 1 + 3) / 4;
	const size_t base = words.size();
	words.resize(base + wordCount, 0u);

	auto* bytes = reinterpret_cast<uint8_t*>(words.data() + base);
	std::memcpy(bytes, text.data(), text.size());
}

// Under the Vulkan memory model a barrier orders only non-private accesses, and the Coherent decoration is
// not allowed, so device coherence is said on each access.
bool Builder::makeDeviceCoherent(Id accessScope) {
	for (Instruction& instruction: _sections[Section::MemoryModel]) {
		if (instruction.opcode == OpMemoryModel) {
			instruction.words[1] = static_cast<uint32_t>(MemoryModel::Vulkan);
		}
	}
	const bool deviceCoherence = literalOf(accessScope) == 1;
	const Id uintType = typeOf(accessScope);
	std::map<Id, uint32_t> constants;
	std::map<uint32_t, Id> uintConstants;
	std::map<Id, uint32_t> pointerStorage;
	for (const Instruction& instruction: _sections[Section::TypesGlobals]) {
		if (instruction.opcode == OpTypePointer) {
			pointerStorage[instruction.words[0]] = instruction.words[1];
		} else if (!deviceCoherence && instruction.opcode == OpConstant && instruction.words.size() == 3) {
			const auto& words = instruction.words;
			constants[words[1]] = words[2];
			if (words[0] == uintType) uintConstants[words[2]] = words[1];
		}
	}
	bool usesDeviceScope = false;
	const auto lowerOrdering = [&](std::vector<uint32_t>& words, size_t scope, bool compareExchange = false) {
		usesDeviceScope |= constants.at(words[scope]) == 1;
		for (size_t semantics = scope + 1; semantics <= scope + 1 + size_t(compareExchange); ++semantics) {
			const uint32_t flags = constants.at(words[semantics]);
			const uint32_t available = flags & (0x4 | 0x8) ? 0x2000 : 0;
			const uint32_t visible = flags & (0x2 | 0x8) ? 0x4000 : 0;
			const uint32_t adjusted = flags | available | visible;
			if (adjusted == flags) continue;
			auto [it, inserted] = uintConstants.try_emplace(adjusted, InvalidId);
			if (inserted) it->second = emitDeclTyped(OpConstant, uintType, { adjusted });
			words[semantics] = it->second;
		}
	};

	for (Instruction& instruction: _sections[Section::Functions]) {
		std::vector<uint32_t>& words = instruction.words;
		switch (instruction.opcode) {
			case OpLoad:
			case OpStore: {
				const bool load = instruction.opcode == OpLoad;
				const auto storage = pointerStorage.find(typeOf(words[load ? 2 : 0]));
				if (storage == pointerStorage.end()) {
					return false;
				}
				const bool buffer = storage->second == static_cast<uint32_t>(StorageClass::PhysicalStorageBuffer);
				if (!buffer && storage->second != static_cast<uint32_t>(StorageClass::Workgroup)) {
					break;
				}
				const size_t mask = load ? 3 : 2;
				if (words.size() == mask) {
					words.push_back(0);
				}
				words[mask] |= static_cast<uint32_t>(MemoryAccess::NonPrivatePointer);
				if (buffer && deviceCoherence) {
					words[mask] |= static_cast<uint32_t>(load
						? MemoryAccess::MakePointerVisible : MemoryAccess::MakePointerAvailable);
					// Operands follow in bit order, and only Aligned's literal can be there already.
					words.push_back(accessScope);
				}
				break;
			}
			// Every instruction that reads or writes a texel is non-private, so that barriers order it. A
			// storage image read or write is also visible or available itself; a fetch, sample or gather
			// cannot be: the barrier that orders it is all SPIR-V has for one.
			case OpImageRead:
			case OpImageWrite:
			case OpImageFetch:
			case OpImageSampleImplicitLod:
			case OpImageSampleExplicitLod:
			case OpImageSampleDrefImplicitLod:
			case OpImageSampleDrefExplicitLod:
			case OpImageGather:
			case OpImageDrefGather: {
				// Where the optional image operands mask is, after the fixed operands.
				const size_t mask = instruction.opcode == OpImageWrite ? 3
					: instruction.opcode == OpImageSampleDrefImplicitLod
						|| instruction.opcode == OpImageSampleDrefExplicitLod
						|| instruction.opcode == OpImageGather || instruction.opcode == OpImageDrefGather ? 5 : 4;
				if (words.size() == mask) {
					words.push_back(0);
				}
				words[mask] |= 0x400;  // NonPrivateTexel
				if (instruction.opcode == OpImageRead || instruction.opcode == OpImageWrite) {
					// MakeTexelVisible or MakeTexelAvailable, whose scope follows the other operands.
					words[mask] |= instruction.opcode == OpImageRead ? 0x200 : 0x100;
					words.push_back(accessScope);
				}
				break;
			}
			case OpMemoryBarrier:
			case OpControlBarrier:
				if (!deviceCoherence) lowerOrdering(words, instruction.opcode == OpMemoryBarrier ? 0 : 1);
				break;
			case OpAtomicStore:
				if (!deviceCoherence) lowerOrdering(words, 1);
				break;
			case OpAtomicLoad:
			case OpAtomicExchange:
			case OpAtomicCompareExchange:
			case OpAtomicIAdd:
			case OpAtomicISub:
			case OpAtomicSMin:
			case OpAtomicUMin:
			case OpAtomicSMax:
			case OpAtomicUMax:
			case OpAtomicAnd:
			case OpAtomicOr:
			case OpAtomicXor:
			case OpAtomicFAddEXT:
				if (!deviceCoherence) lowerOrdering(words, 3, instruction.opcode == OpAtomicCompareExchange);
				break;
			// Aggregate copies in MSL lower to loads and stores.
			case OpCopyMemory:
			case OpCopyMemorySized:
			case OpImageSparseRead:
			case OpImageSparseFetch:
			case OpImageSparseSampleImplicitLod:
			case OpImageSparseSampleExplicitLod:
				return false;
			default:
				break;
		}
	}
	if (usesDeviceScope) {
		emitNoResult(OpCapability, { static_cast<uint32_t>(Capability::VulkanMemoryModelDeviceScope) });
	}
	return true;
}

bool Builder::finalize(std::vector<uint8_t>& out) const {
	if (!hasEntryPoint()) {
		return false;
	}
	serialize(out);
	return true;
}

void Builder::finalizeLibrary(std::vector<uint8_t>& out) const {
	serialize(out);
}

void Builder::serialize(std::vector<uint8_t>& out) const {

	// Build the word stream first, since the header needs the total count.
	std::vector<uint32_t> words;
	words.push_back(kSpirvMagic);
	words.push_back(kSpirvVersion);
	words.push_back(0); // generator
	words.push_back(0); // bound
	words.push_back(0); // schema, patched below

	const auto append = [&words](const Instruction& instruction) {
		// The high 16 bits hold the total word count including this one.
		words.push_back((static_cast<uint32_t>(instruction.words.size() + 1) << 16)
			| instruction.opcode);
		words.insert(words.end(), instruction.words.begin(), instruction.words.end());
	};

	// Each function's locals go at the top of that function's first block, so
	// the splice follows the function ids in the Functions section rather than
	// assuming a single module-wide bucket. A local in the wrong function's entry
	// block is a dominance error, and one module can hold a vertex and a fragment
	// entry point.
	Id function = InvalidId;
	bool localsPlaced = false;

	// Metal's safe math never folds these, and a NIR driver does unless the result is
	// NoContraction (exact). Decorated here, over the instructions that survived, so
	// a discarded emission cannot leave a decoration naming a missing id.
	// Per operation, from Apple's -fno-fast-math AIR (#371): fdiv, fmul, fmod, air.dot
	// and the vector*matrix dots carry no fast-math flags, so they are decorated.
	// Deliberately not decorated: OpFNegate (exact, folding a sign is bit-identical),
	// OpMatrixTimesVector/OpMatrixTimesMatrix (Apple emits llvm.fmuladd, so fusing
	// is allowed there) and the GLSL.std.450 ext insts (Apple's intrinsics are opaque
	// calls, Smoothstep contains fmuladd, and NoContraction on an ext inst is not defined).
	std::vector<Instruction> noContraction;
	if (const auto body = _sections.find(Section::Functions); body != _sections.end()) {
		for (const Instruction& instruction: body->second) {
			switch (instruction.opcode) {
				case OpFConvert:
				case OpConvertFToS:
				case OpConvertFToU:
				case OpConvertSToF:
				case OpConvertUToF:
				case OpFAdd:
				case OpFSub:
				case OpFMul:
				case OpFDiv:
				case OpFRem:
				case OpDot:
				case OpMatrixTimesScalar:
				case OpVectorTimesMatrix: {
					Instruction decoration;
					decoration.opcode = OpDecorate;
					decoration.words = { instruction.words[1],
						static_cast<uint32_t>(Decoration::NoContraction) };
					noContraction.push_back(std::move(decoration));
					break;
				}
				default:
					break;
			}
		}
	}

	for (Section section: kSectionOrder) {
		auto it = _sections.find(section);
		if (it == _sections.end()) {
			if (section == Section::Annotations) {
				for (const Instruction& decoration: noContraction) {
					append(decoration);
				}
			}
			continue;
		}

		for (const Instruction& instruction: it->second) {
			if (section == Section::Functions && instruction.opcode == OpFunction) {
				function = instruction.words[1];
				localsPlaced = false;
			}

			append(instruction);

			// OpFunction's first operand is the result type and the second is the
			// function's own id, which is the one OpEntryPoint names.
			if (!localsPlaced && section == Section::Functions && instruction.opcode == OpLabel) {
				const auto locals = _functionLocals.find(function);
				if (locals != _functionLocals.end()) {
					for (const Instruction& local: locals->second) {
						append(local);
					}
				}
				localsPlaced = true;
			}
		}

		if (section == Section::Annotations) {
			for (const Instruction& decoration: noContraction) {
				append(decoration);
			}
		}
	}

	words[3] = _nextId; // bound: one past the highest id handed out

	TranslationBudget::currentOutput(words.size() * sizeof(uint32_t), "SPIR-V output");
	out.resize(words.size() * sizeof(uint32_t));
	std::memcpy(out.data(), words.data(), out.size());

}

}
}
