#include <indium/library.private.hpp>

#include <unordered_map>

namespace {
	constexpr size_t headerWords = 5;
	constexpr uint32_t version1_4 = 0x00010400;

	constexpr uint32_t opExtension = 10, opEntryPoint = 15, opExecutionMode = 16, opCapability = 17, opTypePointer = 32,
		opFunction = 54, opFunctionEnd = 56, opVariable = 59, opLoad = 61, opStore = 62,
		opCopyMemory = 63, opCopyMemorySized = 64,
		opDecorate = 71, opMemberDecorate = 72;
	constexpr uint32_t decorationBuiltIn = 11, storageClassInput = 1, storageClassOutput = 3, storageClassPrivate = 6;

	struct FeatureDescription {
		uint32_t capability;
		const char* extension;
		std::unordered_set<uint32_t> builtins;
		std::unordered_set<uint32_t> executionModes;
		std::unordered_set<uint32_t> decorations;
		std::unordered_set<uint32_t> opcodes;
	};

	FeatureDescription describe(Indium::StageIOFeature feature) {
		switch (feature) {
			case Indium::StageIOFeature::StencilExport:
				return { 5013, "SPV_EXT_shader_stencil_export", { 5014 }, { 5027 }, {}, {} };
			case Indium::StageIOFeature::Layer:
				return { 69, nullptr, { 9 }, {}, {}, {} };
			case Indium::StageIOFeature::ViewportIndex:
				return { 70, nullptr, { 10 }, {}, {}, {} };
			case Indium::StageIOFeature::ClipDistance:
				return { 32, nullptr, { 3 }, {}, {}, {} };
			case Indium::StageIOFeature::SampleRateShading:
				return { 35, nullptr, { 18 }, {}, { 17 }, {} };
			case Indium::StageIOFeature::PrimitiveId:
				return { 2, nullptr, { 7 }, {}, {}, {} };
			case Indium::StageIOFeature::DrawParameters:
				return { 4427, nullptr, { 4424, 4425 }, {}, {}, {} };
			case Indium::StageIOFeature::PostDepthCoverage:
				return { 4447, "SPV_KHR_post_depth_coverage", {}, { 4446 }, {}, {} };
			case Indium::StageIOFeature::Barycentric:
				return { 5284, "SPV_KHR_fragment_shader_barycentric", { 5286, 5287 }, {}, {}, {} };
			case Indium::StageIOFeature::PixelInterlock:
				return { 5378, "SPV_EXT_fragment_shader_interlock", {}, { 5366 }, {}, { 5364, 5365 } };
			case Indium::StageIOFeature::SampleInterlock:
				return { 5363, "SPV_EXT_fragment_shader_interlock", {}, { 5368 }, {}, { 5364, 5365 } };
		}
		return {};
	}

	// The literal string operand that starts at `first`, and where the words after it start.
	std::string literalString(const uint32_t* words, size_t first, size_t limit, size_t& end) {
		std::string text;
		size_t at = first;
		for (; at < limit; ++at) {
			bool terminated = false;
			for (int byte = 0; byte < 4; ++byte) {
				char c = static_cast<char>((words[at] >> (8 * byte)) & 0xff);
				if (c == 0) {
					terminated = true;
					break;
				}
				text.push_back(c);
			}
			if (terminated) {
				++at;
				break;
			}
		}
		end = at;
		return text;
	}
};

namespace {
	struct FeatureAnalysis {
		FeatureDescription description;
		std::unordered_set<uint32_t> privateVariables;
		std::unordered_set<uint32_t> decoratedVariables;
		std::unordered_set<uint32_t> decoratedStructs;
		std::unordered_set<uint32_t> interfaceVariables;
		std::unordered_set<uint32_t> entryFunctions;
		std::unordered_map<uint32_t, uint32_t> interfacePointees;
		std::unordered_map<uint32_t, uint32_t> variableTypes;
		std::unordered_set<std::string> functions;
	};

	bool analyze(const uint32_t* words, size_t wordCount, Indium::StageIOFeature feature, FeatureAnalysis& analysis) {
		if (wordCount < headerWords) return false;
		analysis.description = describe(feature);
		bool declared = false;
		for (size_t at = headerWords; at < wordCount;) {
			uint32_t count = words[at] >> 16;
			uint32_t opcode = words[at] & 0xffff;
			if (count == 0 || at + count > wordCount) return false;
			if (opcode == opCapability && count == 2 && words[at + 1] == analysis.description.capability) {
				declared = true;
			} else if (opcode == opDecorate && count >= 3) {
				if (count == 4 && words[at + 2] == decorationBuiltIn
					&& analysis.description.builtins.count(words[at + 3])) {
					analysis.privateVariables.insert(words[at + 1]);
				}
				if (analysis.description.decorations.count(words[at + 2])) {
					analysis.decoratedVariables.insert(words[at + 1]);
				}
			} else if (opcode == opMemberDecorate && count >= 4) {
				if (count == 5 && words[at + 3] == decorationBuiltIn
					&& analysis.description.builtins.count(words[at + 4])) {
					return false;
				}
				if (analysis.description.decorations.count(words[at + 3])) {
					analysis.decoratedStructs.insert(words[at + 1]);
				}
			}
			at += count;
		}
		if (!declared) return false;

		for (size_t at = headerWords; at < wordCount;) {
			uint32_t count = words[at] >> 16;
			uint32_t opcode = words[at] & 0xffff;
			if (opcode == opTypePointer && count == 4
				&& (words[at + 2] == storageClassInput || words[at + 2] == storageClassOutput)) {
				analysis.interfacePointees[words[at + 1]] = words[at + 3];
			} else if (opcode == opVariable && count >= 4
				&& (words[at + 3] == storageClassInput || words[at + 3] == storageClassOutput)) {
				uint32_t variable = words[at + 2];
				uint32_t type = words[at + 1];
				if (analysis.privateVariables.count(variable)) analysis.variableTypes[variable] = type;
				auto pointee = analysis.interfacePointees.find(type);
				if (analysis.privateVariables.count(variable) || analysis.decoratedVariables.count(variable)
					|| (pointee != analysis.interfacePointees.end() && analysis.decoratedStructs.count(pointee->second))) {
					analysis.interfaceVariables.insert(variable);
				}
			}
			at += count;
		}
		for (uint32_t variable: analysis.privateVariables) {
			auto type = analysis.variableTypes.find(variable);
			if (type == analysis.variableTypes.end() || analysis.interfacePointees.count(type->second) == 0) return false;
		}

		std::unordered_map<uint32_t, std::string> entryNames;
		bool relevantMode = false;
		bool inFunctions = false;
		for (size_t at = headerWords; at < wordCount;) {
			uint32_t count = words[at] >> 16;
			uint32_t opcode = words[at] & 0xffff;
			inFunctions = inFunctions || opcode == opFunction;
			if (opcode == opEntryPoint && count >= 4) {
				size_t interface = 0;
				auto name = literalString(words, at + 3, at + count, interface);
				entryNames[words[at + 2]] = name;
				if (feature == Indium::StageIOFeature::PrimitiveId && words[at + 1] == 3) return false;
				for (size_t i = interface; i < at + count; ++i) {
					if (analysis.interfaceVariables.count(words[i])) analysis.functions.insert(name);
				}
			} else if (opcode == opExecutionMode && count >= 3
				&& analysis.description.executionModes.count(words[at + 2])) {
				relevantMode = true;
				analysis.entryFunctions.insert(words[at + 1]);
				auto entry = entryNames.find(words[at + 1]);
				if (entry != entryNames.end()) analysis.functions.insert(entry->second);
			} else if (inFunctions && opcode != opLoad && opcode != opStore
				&& opcode != opCopyMemory && opcode != opCopyMemorySized) {
				for (size_t i = at + 1; i < at + count; ++i) {
					if (analysis.privateVariables.count(words[i])) return false;
				}
			}
			at += count;
		}
		return !analysis.interfaceVariables.empty() || relevantMode;
	}
}

uint32_t Indium::spirvDeclaredStageIOFeatures(const uint32_t* words, size_t wordCount) {
	if (wordCount < headerWords) return 0;
	uint32_t result = 0;
	for (size_t at = headerWords; at < wordCount;) {
		uint32_t count = words[at] >> 16;
		uint32_t opcode = words[at] & 0xffff;
		if (count == 0 || at + count > wordCount) return 0;
		if (opcode == opCapability && count == 2) {
			for (StageIOFeature feature: { StageIOFeature::StencilExport, StageIOFeature::Layer,
				StageIOFeature::ViewportIndex, StageIOFeature::ClipDistance, StageIOFeature::SampleRateShading,
				StageIOFeature::PrimitiveId, StageIOFeature::DrawParameters, StageIOFeature::PostDepthCoverage,
				StageIOFeature::Barycentric, StageIOFeature::PixelInterlock, StageIOFeature::SampleInterlock }) {
				if (words[at + 1] == describe(feature).capability) result |= stageIOFeatureBit(feature);
			}
		}
		at += count;
	}
	return result;
}

bool Indium::spirvStageIOFeatureFunctions(const uint32_t* words, size_t wordCount, StageIOFeature feature,
		std::unordered_set<std::string>& functions) {
	FeatureAnalysis analysis;
	if (!analyze(words, wordCount, feature, analysis)) return false;
	functions.insert(analysis.functions.begin(), analysis.functions.end());
	return true;
}

bool Indium::spirvWithoutStageIOFeature(std::vector<uint32_t>& words, StageIOFeature feature,
		std::unordered_set<std::string>& functions) {
	FeatureAnalysis analysis;
	if (!analyze(words.data(), words.size(), feature, analysis)) return false;

	const bool listsPrivate = words[1] >= version1_4;
	bool keepSharedExtension = false;
	if (feature == StageIOFeature::PixelInterlock || feature == StageIOFeature::SampleInterlock) {
		const uint32_t otherCapability = feature == StageIOFeature::PixelInterlock ? 5363 : 5378;
		for (size_t at = headerWords; at < words.size();) {
			const uint32_t count = words[at] >> 16;
			const uint32_t opcode = words[at] & 0xffff;
			if (opcode == opCapability && count == 2 && words[at + 1] == otherCapability) {
				keepSharedExtension = true;
				break;
			}
			at += count;
		}
	}
	uint32_t bound = words[3];
	std::unordered_map<uint32_t, uint32_t> privatePointers;
	std::vector<uint32_t> result(words.begin(), words.begin() + headerWords);
	result.reserve(words.size() + 4 * analysis.privateVariables.size());
	bool inFeatureEntry = false;
	for (size_t at = headerWords; at < words.size();) {
		uint32_t count = words[at] >> 16;
		uint32_t opcode = words[at] & 0xffff;
		auto first = words.begin() + at;
		at += count;

		if (opcode == opCapability && count == 2 && first[1] == analysis.description.capability) continue;
		if (analysis.description.extension && opcode == opExtension && !keepSharedExtension) {
			size_t end = 0;
			if (literalString(words.data(), at - count + 1, at, end) == analysis.description.extension) continue;
		}
		if (opcode == opExecutionMode && count >= 3 && analysis.description.executionModes.count(first[2])) continue;
		if (opcode == opFunction && count >= 3) inFeatureEntry = analysis.entryFunctions.count(first[2]);
		if (analysis.description.opcodes.count(opcode) && inFeatureEntry) continue;
		if (opcode == opFunctionEnd) inFeatureEntry = false;
		if (opcode == opDecorate && count >= 3) {
			if (analysis.privateVariables.count(first[1])) continue;
			if (analysis.decoratedVariables.count(first[1]) && analysis.description.decorations.count(first[2])) continue;
		}
		if (opcode == opMemberDecorate && count >= 4 && analysis.decoratedStructs.count(first[1])
			&& analysis.description.decorations.count(first[3])) continue;
		if (opcode == opTypePointer && count == 4 && first[2] == storageClassPrivate) {
			privatePointers.emplace(first[3], first[1]);
		}
		if (opcode == opEntryPoint && !listsPrivate && !analysis.privateVariables.empty()) {
			size_t interface = 0;
			literalString(words.data(), at - count + 3, at, interface);
			size_t start = result.size();
			result.insert(result.end(), first, words.begin() + interface);
			for (size_t i = interface; i < at; ++i) {
				if (!analysis.privateVariables.count(words[i])) result.push_back(words[i]);
			}
			result[start] = static_cast<uint32_t>(result.size() - start) << 16 | opcode;
			continue;
		}
		if (opcode == opVariable && count >= 4 && analysis.privateVariables.count(first[2])) {
			uint32_t pointee = analysis.interfacePointees[first[1]];
			auto pointer = privatePointers.find(pointee);
			if (pointer == privatePointers.end()) {
				uint32_t id = bound++;
				result.insert(result.end(), { 4u << 16 | opTypePointer, id, storageClassPrivate, pointee });
				pointer = privatePointers.emplace(pointee, id).first;
			}
			size_t start = result.size();
			result.insert(result.end(), first, first + count);
			result[start + 1] = pointer->second;
			result[start + 3] = storageClassPrivate;
			continue;
		}
		result.insert(result.end(), first, first + count);
	}
	result[3] = bound;
	words.swap(result);
	functions.insert(analysis.functions.begin(), analysis.functions.end());
	return true;
}

bool Indium::spirvWithoutStencilExport(std::vector<uint32_t>& words, std::unordered_set<std::string>& writers) {
	return spirvWithoutStageIOFeature(words, StageIOFeature::StencilExport, writers);
}

bool Indium::spirvLowerDrawParametersToPushConstants(std::vector<uint32_t>& words,
		std::unordered_map<std::string, uint32_t>& functionOffsets) {
	FeatureAnalysis analysis;
	if (!analyze(words.data(), words.size(), StageIOFeature::DrawParameters, analysis)) return false;
	if (analysis.privateVariables.empty()) return false;

	constexpr uint32_t opTypeInt = 21, opTypeFloat = 22, opTypeVector = 23, opTypeStruct = 30,
		opConstant = 43, opAccessChain = 65, opBitcast = 124;
	constexpr uint32_t storageClassPushConstant = 9;
	constexpr uint32_t decorationBlock = 2, decorationOffset = 35;
	constexpr uint32_t builtinBaseVertex = 4424, builtinBaseInstance = 4425;
	// Offset 64 lies past mslc's vertex (0..32) and fragment (32..64) texture_flags push constants
	// and stays within Vulkan's guaranteed 128-byte minimum maxPushConstantsSize.
	// If an entry point's existing PushConstant block already occupies 64..72 (e.g. storage_mip_counts),
	// we pick the first non-overlapping 4-byte-aligned slot in [64, 120] and report it per function.
	constexpr uint32_t defaultDrawParamsOffset = 64;

	std::unordered_map<uint32_t, uint32_t> varToField;
	std::unordered_map<uint32_t, uint32_t> pushPtrPointee;      // ptrTypeId -> structTypeId
	std::unordered_map<uint32_t, uint32_t> existingPushVarPtr;  // pcVarId -> ptrTypeId
	std::unordered_map<uint32_t, std::vector<uint32_t>> structMembers;
	std::unordered_map<uint32_t, std::vector<std::vector<uint32_t>>> structMemberDecorations;
	std::unordered_map<uint32_t, std::unordered_map<uint32_t, uint32_t>> structMemberOffsets;
	std::unordered_map<uint32_t, uint32_t> typeByteSize;
	std::unordered_map<uint32_t, std::string> entryFnToName;
	std::unordered_set<uint32_t> drawParamEntryFns;
	uint32_t existingU32Type = 0;
	bool inFunction = false;

	for (size_t at = headerWords; at < words.size();) {
		const uint32_t count = words[at] >> 16;
		const uint32_t opcode = words[at] & 0xffff;
		if (opcode == opFunction) inFunction = true;
		else if (opcode == opFunctionEnd) inFunction = false;
		if (opcode == opEntryPoint && count >= 4) {
			size_t interface = 0;
			auto name = literalString(words.data(), at + 3, at + count, interface);
			entryFnToName[words[at + 2]] = name;
			if (analysis.functions.count(name)) {
				drawParamEntryFns.insert(words[at + 2]);
			}
		}
		if (opcode == opTypeInt && count == 4) {
			typeByteSize[words[at + 1]] = (words[at + 2] + 7u) / 8u;
			if (words[at + 2] == 32 && words[at + 3] == 0) {
				existingU32Type = words[at + 1];
			}
		} else if (opcode == opTypeFloat && count == 3) {
			typeByteSize[words[at + 1]] = (words[at + 2] + 7u) / 8u;
		} else if (opcode == opTypeVector && count == 4) {
			auto it = typeByteSize.find(words[at + 2]);
			if (it != typeByteSize.end()) typeByteSize[words[at + 1]] = it->second * words[at + 3];
		} else if (opcode == opTypeStruct && count >= 2) {
			std::vector<uint32_t> members;
			for (size_t i = 2; i < count; ++i) members.push_back(words[at + i]);
			structMembers[words[at + 1]] = std::move(members);
		} else if (opcode == opTypePointer && count == 4 && words[at + 2] == storageClassPushConstant) {
			pushPtrPointee[words[at + 1]] = words[at + 3];
		} else if (!inFunction && opcode == opVariable && count >= 4 && words[at + 3] == storageClassPushConstant) {
			existingPushVarPtr[words[at + 2]] = words[at + 1];
		} else if (opcode == opDecorate && count == 4 && words[at + 2] == decorationBuiltIn) {
			if (words[at + 3] == builtinBaseVertex) varToField[words[at + 1]] = 0;
			else if (words[at + 3] == builtinBaseInstance) varToField[words[at + 1]] = 1;
		} else if (opcode == opMemberDecorate && count >= 4) {
			std::vector<uint32_t> inst(words.begin() + at, words.begin() + at + count);
			structMemberDecorations[words[at + 1]].push_back(std::move(inst));
			if (words[at + 3] == decorationOffset && count >= 5) {
				structMemberOffsets[words[at + 1]][words[at + 2]] = words[at + 4];
			}
		}
		at += count;
	}
	if (varToField.empty() || drawParamEntryFns.empty()) return false;

	// Map each entry point that reads BaseVertex/BaseInstance to its existing PushConstant variable, if any.
	std::unordered_map<uint32_t, uint32_t> entryExistingPcVar;
	if (!existingPushVarPtr.empty()) {
		for (size_t at = headerWords; at < words.size();) {
			const uint32_t count = words[at] >> 16;
			const uint32_t opcode = words[at] & 0xffff;
			if (opcode == opEntryPoint && count >= 4 && drawParamEntryFns.count(words[at + 2])) {
				size_t interface = 0;
				literalString(words.data(), at + 3, at + count, interface);
				for (size_t i = interface; i < at + count; ++i) {
					if (existingPushVarPtr.count(words[i])) {
						entryExistingPcVar[words[at + 2]] = words[i];
						break;
					}
				}
			}
			at += count;
		}
		uint32_t curFn = 0;
		for (size_t at = headerWords; at < words.size();) {
			const uint32_t count = words[at] >> 16;
			const uint32_t opcode = words[at] & 0xffff;
			if (opcode == opFunction && count >= 3) curFn = words[at + 2];
			else if (opcode == opFunctionEnd) curFn = 0;
			else if (curFn && drawParamEntryFns.count(curFn) && !entryExistingPcVar.count(curFn)) {
				for (size_t i = 1; i < count; ++i) {
					if (existingPushVarPtr.count(words[at + i])) {
						entryExistingPcVar[curFn] = words[at + i];
						break;
					}
				}
			}
			at += count;
		}
	}

	struct ExpandedPushBlock {
		uint32_t oldStructType = 0;
		uint32_t newStructType = 0;
		uint32_t newPtrType = 0;
		uint32_t field0Const = 0;
		uint32_t field1Const = 0;
		uint32_t drawParamsOffset = defaultDrawParamsOffset;
		uint32_t baseMemberIndex = 0;
	};

	uint32_t bound = words[3];
	const uint32_t u32Type = existingU32Type ? existingU32Type : bound++;
	const uint32_t pcU32PtrType = bound++;

	std::unordered_map<uint32_t, ExpandedPushBlock> expandedPcVars; // pcVarId -> ExpandedPushBlock
	bool needFreshPcVar = false;

	for (uint32_t entryFn: drawParamEntryFns) {
		auto it = entryExistingPcVar.find(entryFn);
		if (it == entryExistingPcVar.end()) {
			needFreshPcVar = true;
			continue;
		}
		const uint32_t pcVarId = it->second;
		if (expandedPcVars.count(pcVarId)) continue;

		const uint32_t oldPtr = existingPushVarPtr[pcVarId];
		auto pointeeIt = pushPtrPointee.find(oldPtr);
		if (pointeeIt == pushPtrPointee.end()) return false;
		const uint32_t oldStruct = pointeeIt->second;
		auto membersIt = structMembers.find(oldStruct);
		if (membersIt == structMembers.end()) return false;

		// Collect byte intervals occupied by existing members so our appended fields never overlap.
		std::vector<std::pair<uint32_t, uint32_t>> usedIntervals;
		const auto& offsetsMap = structMemberOffsets[oldStruct];
		for (size_t m = 0; m < membersIt->second.size(); ++m) {
			auto offIt = offsetsMap.find(static_cast<uint32_t>(m));
			if (offIt == offsetsMap.end()) return false;
			uint32_t sz = 4;
			auto szIt = typeByteSize.find(membersIt->second[m]);
			if (szIt != typeByteSize.end() && szIt->second > 0) sz = szIt->second;
			usedIntervals.push_back({ offIt->second, offIt->second + sz });
		}
		auto overlaps = [&](uint32_t start, uint32_t end) {
			for (const auto& [uStart, uEnd]: usedIntervals) {
				if (start < uEnd && uStart < end) return true;
			}
			return false;
		};
		uint32_t chosenOffset = UINT32_MAX;
		for (uint32_t cand = defaultDrawParamsOffset; cand + 8u <= 128u; cand += 4u) {
			if (!overlaps(cand, cand + 8u)) {
				chosenOffset = cand;
				break;
			}
		}
		if (chosenOffset == UINT32_MAX) return false;

		ExpandedPushBlock exp;
		exp.oldStructType = oldStruct;
		exp.newStructType = bound++;
		exp.newPtrType = bound++;
		exp.field0Const = bound++;
		exp.field1Const = bound++;
		exp.drawParamsOffset = chosenOffset;
		exp.baseMemberIndex = static_cast<uint32_t>(membersIt->second.size());
		expandedPcVars[pcVarId] = exp;
	}

	const uint32_t freshStructType = needFreshPcVar ? bound++ : 0;
	const uint32_t freshPcStructPtrType = needFreshPcVar ? bound++ : 0;
	const uint32_t freshConst0 = needFreshPcVar ? bound++ : 0;
	const uint32_t freshConst1 = needFreshPcVar ? bound++ : 0;
	const uint32_t freshPcVar = needFreshPcVar ? bound++ : 0;

	auto isTypeOrGlobal = [](uint32_t op) {
		return (op >= 19 && op <= 39) || (op >= 41 && op <= 52) || op == opVariable || op == opFunction;
	};

	const bool listsAllGlobals = words[1] >= version1_4;
	std::vector<uint32_t> result(words.begin(), words.begin() + headerWords);
	result.reserve(words.size() + 128);

	bool emittedAnnotations = false;
	bool emittedGlobals = false;
	inFunction = false;
	uint32_t curFn = 0;

	for (size_t at = headerWords; at < words.size();) {
		const uint32_t count = words[at] >> 16;
		const uint32_t opcode = words[at] & 0xffff;
		auto first = words.begin() + at;
		at += count;

		if (!emittedAnnotations && isTypeOrGlobal(opcode)) {
			if (needFreshPcVar) {
				result.insert(result.end(), { 3u << 16 | opDecorate, freshStructType, decorationBlock });
				result.insert(result.end(), { 5u << 16 | opMemberDecorate, freshStructType, 0u, decorationOffset, defaultDrawParamsOffset });
				result.insert(result.end(), { 5u << 16 | opMemberDecorate, freshStructType, 1u, decorationOffset, defaultDrawParamsOffset + 4u });
			}
			for (const auto& [pcVarId, exp]: expandedPcVars) {
				(void)pcVarId;
				result.insert(result.end(), { 3u << 16 | opDecorate, exp.newStructType, decorationBlock });
				auto decIt = structMemberDecorations.find(exp.oldStructType);
				if (decIt != structMemberDecorations.end()) {
					for (auto inst: decIt->second) {
						inst[1] = exp.newStructType;
						result.insert(result.end(), inst.begin(), inst.end());
					}
				}
				result.insert(result.end(), { 5u << 16 | opMemberDecorate, exp.newStructType, exp.baseMemberIndex, decorationOffset, exp.drawParamsOffset });
				result.insert(result.end(), { 5u << 16 | opMemberDecorate, exp.newStructType, exp.baseMemberIndex + 1u, decorationOffset, exp.drawParamsOffset + 4u });
			}
			emittedAnnotations = true;
		}
		if (!emittedGlobals && opcode == opFunction) {
			if (!existingU32Type) {
				result.insert(result.end(), { 4u << 16 | opTypeInt, u32Type, 32u, 0u });
			}
			result.insert(result.end(), { 4u << 16 | opTypePointer, pcU32PtrType, storageClassPushConstant, u32Type });
			if (needFreshPcVar) {
				result.insert(result.end(), { 4u << 16 | opTypeStruct, freshStructType, u32Type, u32Type });
				result.insert(result.end(), { 4u << 16 | opTypePointer, freshPcStructPtrType, storageClassPushConstant, freshStructType });
				result.insert(result.end(), { 4u << 16 | opConstant, u32Type, freshConst0, 0u });
				result.insert(result.end(), { 4u << 16 | opConstant, u32Type, freshConst1, 1u });
				result.insert(result.end(), { 4u << 16 | opVariable, freshPcStructPtrType, freshPcVar, storageClassPushConstant });
			}
			for (const auto& [pcVarId, exp]: expandedPcVars) {
				const auto& oldMembers = structMembers[exp.oldStructType];
				std::vector<uint32_t> structInst;
				structInst.reserve(2 + oldMembers.size() + 2);
				structInst.push_back(static_cast<uint32_t>(2 + oldMembers.size() + 2) << 16 | opTypeStruct);
				structInst.push_back(exp.newStructType);
				structInst.insert(structInst.end(), oldMembers.begin(), oldMembers.end());
				structInst.push_back(u32Type);
				structInst.push_back(u32Type);
				result.insert(result.end(), structInst.begin(), structInst.end());
				result.insert(result.end(), { 4u << 16 | opTypePointer, exp.newPtrType, storageClassPushConstant, exp.newStructType });
				result.insert(result.end(), { 4u << 16 | opConstant, u32Type, exp.field0Const, exp.baseMemberIndex });
				result.insert(result.end(), { 4u << 16 | opConstant, u32Type, exp.field1Const, exp.baseMemberIndex + 1u });
				result.insert(result.end(), { 4u << 16 | opVariable, exp.newPtrType, pcVarId, storageClassPushConstant });
			}
			emittedGlobals = true;
		}

		if (opcode == opCapability && count == 2 && first[1] == analysis.description.capability) continue;
		if (opcode == opDecorate && count >= 3 && varToField.count(first[1])) continue;
		if (!inFunction && opcode == opVariable && count >= 4 && varToField.count(first[2])) continue;
		if (!inFunction && opcode == opVariable && count >= 4 && first[3] == storageClassPushConstant
			&& expandedPcVars.count(first[2])) continue;

		if (opcode == opEntryPoint) {
			size_t interface = 0;
			literalString(words.data(), at - count + 3, at, interface);
			const size_t start = result.size();
			result.insert(result.end(), first, words.begin() + interface);
			for (size_t i = interface; i < at; ++i) {
				if (!varToField.count(words[i])) result.push_back(words[i]);
			}
			if (listsAllGlobals && drawParamEntryFns.count(first[2]) && !entryExistingPcVar.count(first[2])) {
				result.push_back(freshPcVar);
			}
			result[start] = static_cast<uint32_t>(result.size() - start) << 16 | opcode;
			continue;
		}

		if (opcode == opFunction && count >= 3) {
			inFunction = true;
			curFn = first[2];
		} else if (opcode == opFunctionEnd) {
			inFunction = false;
			curFn = 0;
		}

		if (inFunction && opcode == opLoad && count >= 4) {
			auto it = varToField.find(first[3]);
			if (it != varToField.end()) {
				const uint32_t resultType = first[1];
				const uint32_t resultId = first[2];
				uint32_t targetPcVar = freshPcVar;
				uint32_t fieldConst = it->second == 0 ? freshConst0 : freshConst1;
				auto pcIt = entryExistingPcVar.find(curFn);
				if (pcIt != entryExistingPcVar.end()) {
					const auto& exp = expandedPcVars[pcIt->second];
					targetPcVar = pcIt->second;
					fieldConst = it->second == 0 ? exp.field0Const : exp.field1Const;
				} else if (!needFreshPcVar && !expandedPcVars.empty()) {
					const auto& [pcVarId, exp] = *expandedPcVars.begin();
					targetPcVar = pcVarId;
					fieldConst = it->second == 0 ? exp.field0Const : exp.field1Const;
				}
				const uint32_t tmpPtr = bound++;
				result.insert(result.end(), { 5u << 16 | opAccessChain, pcU32PtrType, tmpPtr, targetPcVar, fieldConst });
				if (resultType == u32Type) {
					result.insert(result.end(), { 4u << 16 | opLoad, u32Type, resultId, tmpPtr });
				} else {
					const uint32_t tmpVal = bound++;
					result.insert(result.end(), { 4u << 16 | opLoad, u32Type, tmpVal, tmpPtr });
					result.insert(result.end(), { 4u << 16 | opBitcast, resultType, resultId, tmpVal });
				}
				continue;
			}
		}

		result.insert(result.end(), first, first + count);
	}

	result[3] = bound;
	words.swap(result);
	for (uint32_t entryFn: drawParamEntryFns) {
		auto nameIt = entryFnToName.find(entryFn);
		if (nameIt == entryFnToName.end()) continue;
		uint32_t off = defaultDrawParamsOffset;
		auto pcIt = entryExistingPcVar.find(entryFn);
		if (pcIt != entryExistingPcVar.end()) {
			off = expandedPcVars[pcIt->second].drawParamsOffset;
		}
		functionOffsets[nameIt->second] = off;
	}
	return true;
}
