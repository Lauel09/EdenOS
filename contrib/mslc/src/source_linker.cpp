// Copyright (C) 2026 Lubos Dolezel

#include "source_linker.h"

#include "lexer.h"
#include "parser.h"

#include <algorithm>
#include <map>
#include <set>
#include <utility>

namespace mslc {
namespace {

constexpr size_t kMaxSeedRounds = 64;

std::string unitScope(size_t index) {
	return "__mslc_source_unit_" + std::to_string(index);
}

std::string unitPrefix(size_t index) {
	return unitScope(index) + "::";
}

std::string sourceName(const std::string& name, size_t index) {
	const std::string prefix = unitPrefix(index);
	return name.compare(0, prefix.size(), prefix) == 0 ? name.substr(prefix.size()) : name;
}

TranslationUnit parseUnit(const std::shared_ptr<std::string>& text, size_t index) {
	std::vector<ClassInstanceSeed> seeds;
	for (;;) {
		Parser parser(tokenize(*text));
		parser.setSeeds(seeds);
		try {
			return parser.parse();
		} catch (const NeedClassInstance& need) {
			if (seeds.size() >= kMaxSeedRounds) {
				throw CompileError("source unit " + std::to_string(index)
					+ " names too many class template instances");
			}
			auto found = std::find_if(seeds.begin(), seeds.end(), [&](const ClassInstanceSeed& seed) {
				return seed.instance == need.seed.instance;
			});
			if (found == seeds.end()) seeds.push_back(need.seed);
			else if (need.seed.notBefore < found->notBefore) found->notBefore = need.seed.notBefore;
			else throw CompileError("source unit " + std::to_string(index)
				+ " needs a class template instance repeatedly");
		} catch (const CompileError& error) {
			throw CompileError("source unit " + std::to_string(index) + ": " + error.what());
		}
	}
}

void collectCalls(const Expression& expression, std::set<std::string>& names) {
	if (expression.constantValue) return;
	if (expression.kind == ExpressionKind::Call && expression.left
		&& expression.left->kind == ExpressionKind::Identifier) {
		names.insert(expression.left->name);
		for (const std::string& overload: expression.left->overloadNames) names.insert(overload);
	}
	for (const ExpressionPtr* child: { &expression.left, &expression.right }) {
		if (*child) collectCalls(**child, names);
	}
	for (const ExpressionPtr& argument: expression.arguments) collectCalls(*argument, names);
	for (const InitializerElement& element: expression.elements) collectCalls(*element.value, names);
}

void collectCalls(const VariableDeclaration& declaration, std::set<std::string>& names) {
	if (declaration.initializer) collectCalls(*declaration.initializer, names);
}

void collectCalls(const Statement& statement, std::set<std::string>& names) {
	for (const StatementPtr& child: statement.children) collectCalls(*child, names);
	for (const ExpressionPtr* expression: { &statement.expression, &statement.forCondition,
		&statement.forIncrement, &statement.whileCondition, &statement.assertCondition }) {
		if (*expression) collectCalls(**expression, names);
	}
	if (statement.declaration) collectCalls(*statement.declaration, names);
	if (statement.forInitializer) collectCalls(*statement.forInitializer, names);
	for (const StatementPtr* branch: { &statement.thenBranch, &statement.elseBranch,
		&statement.forBody, &statement.whileBody }) {
		if (*branch) collectCalls(**branch, names);
	}
	for (const SwitchCase& item: statement.switchCases) {
		if (item.value) collectCalls(*item.value, names);
		for (const StatementPtr& child: item.body) collectCalls(*child, names);
	}
	for (const StatementPtr& child: statement.switchPreamble) collectCalls(*child, names);
}

bool unresolvedNameIsCalled(const TranslationUnit& unit) {
	std::set<std::string> unresolved;
	for (const FunctionDecl& declaration: unit.helpers) {
		if (declaration.body) continue;
		const bool defined = std::any_of(unit.helpers.begin(), unit.helpers.end(), [&](const FunctionDecl& other) {
			return other.body && other.name == declaration.name && sameParameterTypes(other, declaration);
		});
		if (!defined) unresolved.insert(declaration.name);
	}
	if (unresolved.empty()) return false;
	std::set<std::string> calls;
	for (const FunctionDecl& function: unit.functions) if (function.body) collectCalls(*function.body, calls);
	for (const FunctionDecl& helper: unit.helpers) if (helper.body) collectCalls(*helper.body, calls);
	return std::any_of(unresolved.begin(), unresolved.end(), [&](const std::string& name) {
		return calls.count(name) != 0;
	});
}

struct Units {
	std::deque<TranslationUnit> parsed;
	std::vector<size_t> globalBases;
};

const StructDecl* structFor(const TranslationUnit& unit, const Type& type) {
	return type.namedType.empty() ? nullptr : unit.findStruct(type.namedType);
}

bool sameLinkedType(const Type& left, const TranslationUnit& leftUnit, size_t leftIndex,
	const Type& right, const TranslationUnit& rightUnit, size_t rightIndex, std::string& difference,
	std::set<std::pair<std::string, std::string>>& visited);

bool sameStruct(const StructDecl& left, const TranslationUnit& leftUnit, size_t leftIndex,
	const StructDecl& right, const TranslationUnit& rightUnit, size_t rightIndex, std::string& difference,
	std::set<std::pair<std::string, std::string>>& visited) {
	const std::string leftName = sourceName(left.name, leftIndex);
	const std::string rightName = sourceName(right.name, rightIndex);
	if (leftName != rightName) return false;
	if (!visited.emplace(left.name, right.name).second) return true;
	if (left.fields.size() != right.fields.size()) {
		difference = "struct \"" + leftName + "\" has " + std::to_string(left.fields.size())
			+ " members in source unit " + std::to_string(leftIndex) + " and "
			+ std::to_string(right.fields.size()) + " in source unit " + std::to_string(rightIndex);
		return false;
	}
	if (left.alignment != right.alignment || left.isPacked != right.isPacked || left.isUnion != right.isUnion
		|| left.unionCount != right.unionCount) {
		difference = "struct \"" + leftName + "\" has a different layout in source unit "
			+ std::to_string(rightIndex);
		return false;
	}
	for (size_t i = 0; i < left.fields.size(); ++i) {
		const StructField& a = left.fields[i];
		const StructField& b = right.fields[i];
		if (a.name != b.name) {
			difference = "struct \"" + leftName + "\" member " + std::to_string(i) + " is named \""
				+ a.name + "\" in source unit " + std::to_string(leftIndex) + " and \"" + b.name
				+ "\" in source unit " + std::to_string(rightIndex);
			return false;
		}
		if (a.alignment != b.alignment || a.alternativeAlignment != b.alternativeAlignment
			|| a.unionAlignment != b.unionAlignment || a.isPacked != b.isPacked
			|| a.unionId != b.unionId || a.alternative != b.alternative) {
			difference = "struct \"" + leftName + "\" member \"" + a.name
				+ "\" has a different layout in source unit " + std::to_string(rightIndex);
			return false;
		}
		if (!sameLinkedType(a.type, leftUnit, leftIndex, b.type, rightUnit, rightIndex, difference, visited)) {
			if (difference.empty()) difference = "struct \"" + leftName + "\" member \"" + a.name
				+ "\" has a different type in source unit " + std::to_string(rightIndex);
			return false;
		}
	}
	return true;
}

bool sameLinkedType(const Type& a, const TranslationUnit& aUnit, size_t aIndex,
	const Type& b, const TranslationUnit& bUnit, size_t bIndex, std::string& difference,
	std::set<std::pair<std::string, std::string>>& visited) {
	if (a.scalar != b.scalar || a.vectorWidth != b.vectorWidth || a.vectorWidthParam != b.vectorWidthParam
		|| a.matrixColumns != b.matrixColumns || a.matrixColumnsParam != b.matrixColumnsParam
		|| a.isPacked != b.isPacked || a.isAtomic != b.isAtomic || a.isPointer != b.isPointer
		|| a.isConst != b.isConst || a.isPointerConst != b.isPointerConst || a.isVolatile != b.isVolatile
		|| a.coherent != b.coherent || a.addressSpace != b.addressSpace || a.arrayLength != b.arrayLength
		|| a.isStdArray != b.isStdArray || a.innerArrayLengths != b.innerArrayLengths
		|| a.resource != b.resource || a.textureAccess != b.textureAccess || a.isDepth != b.isDepth
		|| a.isMultisampled != b.isMultisampled) return false;
	if (sourceName(a.aliasName, aIndex) != sourceName(b.aliasName, bIndex)) return false;
	if (sourceName(a.enumName, aIndex) != sourceName(b.enumName, bIndex)) return false;
	if (!a.enumName.empty()) {
		const auto aMembers = aUnit.enumMembers.find(a.enumName);
		const auto bMembers = bUnit.enumMembers.find(b.enumName);
		if (aMembers == aUnit.enumMembers.end() || bMembers == bUnit.enumMembers.end()
			|| aMembers->second.size() != bMembers->second.size()) {
			difference = "enum \"" + sourceName(a.enumName, aIndex) + "\" has different members in source unit "
				+ std::to_string(bIndex);
			return false;
		}
		for (size_t i = 0; i < aMembers->second.size(); ++i) {
			if (sourceName(aMembers->second[i].first, aIndex) != sourceName(bMembers->second[i].first, bIndex)
				|| aMembers->second[i].second != bMembers->second[i].second) {
				difference = "enum \"" + sourceName(a.enumName, aIndex) + "\" member " + std::to_string(i)
					+ " differs in source unit " + std::to_string(bIndex);
				return false;
			}
		}
	}
	const std::string aName = sourceName(a.namedType, aIndex);
	const std::string bName = sourceName(b.namedType, bIndex);
	if (aName != bName) return false;
	const StructDecl* aStruct = structFor(aUnit, a);
	const StructDecl* bStruct = structFor(bUnit, b);
	if (static_cast<bool>(aStruct) != static_cast<bool>(bStruct)) return false;
	return !aStruct || sameStruct(*aStruct, aUnit, aIndex, *bStruct, bUnit, bIndex, difference, visited);
}

bool sameSignature(const FunctionDecl& a, const TranslationUnit& aUnit, size_t aIndex,
	const FunctionDecl& b, const TranslationUnit& bUnit, size_t bIndex, std::string& difference) {
	if (a.parameters.size() != b.parameters.size() || a.returnsReference != b.returnsReference
		|| a.referenceSpace != b.referenceSpace) return false;
	std::set<std::pair<std::string, std::string>> visited;
	if (!sameLinkedType(a.returnType, aUnit, aIndex, b.returnType, bUnit, bIndex, difference, visited)) return false;
	for (size_t i = 0; i < a.parameters.size(); ++i) {
		const Parameter& x = a.parameters[i];
		const Parameter& y = b.parameters[i];
		if (x.isReference != y.isReference || x.atomicReference != y.atomicReference
			|| x.referencedLength != y.referencedLength || x.referencedLengthParam != y.referencedLengthParam
			|| !sameLinkedType(x.type, aUnit, aIndex, y.type, bUnit, bIndex, difference, visited)) return false;
	}
	return true;
}

void adjustOrders(TranslationUnit& unit, size_t globalBase) {
	for (FunctionDecl& function: unit.functions) function.globalsBefore += globalBase;
	for (FunctionDecl& helper: unit.helpers) helper.globalsBefore += globalBase;
	for (FunctionTemplate& item: unit.templates) item.globalsBefore += globalBase;
	for (FunctionTemplate& item: unit.entryTemplates) item.globalsBefore += globalBase;
}

void resolveDeclarations(Units& units) {
	for (size_t callerIndex = 0; callerIndex < units.parsed.size(); ++callerIndex) {
		TranslationUnit& caller = units.parsed[callerIndex];
		std::vector<FunctionDecl> definitions;
		for (const FunctionDecl& declaration: caller.helpers) {
			if (declaration.body) continue;
			const bool localDefinition = std::any_of(caller.helpers.begin(), caller.helpers.end(),
				[&](const FunctionDecl& other) {
					return other.body && other.name == declaration.name && sameParameterTypes(other, declaration);
				});
			if (localDefinition) continue;
			const std::string wantedName = sourceName(declaration.name, callerIndex);
			std::string mismatch;
			for (size_t providerIndex = 1; providerIndex < units.parsed.size(); ++providerIndex) {
				if (providerIndex == callerIndex) continue;
				for (const FunctionDecl& provider: units.parsed[providerIndex].helpers) {
					if (!provider.body || provider.isLocal
						|| sourceName(provider.name, providerIndex) != wantedName) continue;
					std::string difference;
					if (!sameSignature(declaration, caller, callerIndex, provider,
						units.parsed[providerIndex], providerIndex, difference)) {
						if (!difference.empty() && mismatch.empty()) mismatch = difference;
						continue;
					}
					FunctionDecl linked = provider;
					linked.name = declaration.name;
					linked.returnType = declaration.returnType;
					for (size_t i = 0; i < linked.parameters.size(); ++i) {
						linked.parameters[i].type = declaration.parameters[i].type;
						linked.parameters[i].isReference = declaration.parameters[i].isReference;
						linked.parameters[i].atomicReference = declaration.parameters[i].atomicReference;
					}
					definitions.push_back(std::move(linked));
					goto resolved;
				}
			}
			if (!mismatch.empty()) {
				throw CompileError("cannot link function \"" + wantedName + "(" + parameterSignature(declaration)
					+ ")\" from source unit " + std::to_string(callerIndex) + ": " + mismatch);
			}
		resolved:;
		}
		for (FunctionDecl& definition: definitions) caller.helpers.push_back(std::move(definition));
	}
}

template<typename T>
void append(std::vector<T>& target, std::vector<T>& source) {
	target.insert(target.end(), std::make_move_iterator(source.begin()), std::make_move_iterator(source.end()));
}

template<typename T>
void append(std::deque<T>& target, std::deque<T>& source) {
	target.insert(target.end(), std::make_move_iterator(source.begin()), std::make_move_iterator(source.end()));
}

void mergeInto(TranslationUnit& target, TranslationUnit&& source) {
	append(target.structs, source.structs);
	append(target.helpers, source.helpers);
	append(target.templates, source.templates);
	append(target.specializations, source.specializations);
	append(target.globals, source.globals);
	target.deviceCoherence = target.deviceCoherence || source.deviceCoherence;
	target.namesPackedType = target.namesPackedType || source.namesPackedType;
	target.declaredNames.insert(source.declaredNames.begin(), source.declaredNames.end());
	target.scopedEnums.insert(source.scopedEnums.begin(), source.scopedEnums.end());
	target.fixedEnums.insert(source.fixedEnums.begin(), source.fixedEnums.end());
	for (auto& item: source.enumMembers) target.enumMembers.emplace(std::move(item));
	target.functionTemplates.insert(source.functionTemplates.begin(), source.functionTemplates.end());
	target.inlineNamespaces.insert(source.inlineNamespaces.begin(), source.inlineNamespaces.end());
	for (auto& item: source.lambdaScopes) target.lambdaScopes.emplace(std::move(item));
}

}

SourceLinkResult linkSourceUnits(const std::vector<std::string>& sources) {
	if (sources.empty()) throw CompileError("no source units given");
	Units units;
	std::vector<std::shared_ptr<std::string>> storage;
	for (size_t i = 0; i < sources.size(); ++i) {
		storage.push_back(std::make_shared<std::string>(i == 0 ? sources[i]
			: "namespace " + unitScope(i) + " {\n" + sources[i] + "\n}\n"));
		units.parsed.push_back(parseUnit(storage.back(), i));
	}
	if (!unresolvedNameIsCalled(units.parsed.front())) return { {}, false, std::move(storage) };

	size_t globals = 0;
	for (size_t i = 0; i < units.parsed.size(); ++i) {
		units.globalBases.push_back(globals);
		adjustOrders(units.parsed[i], globals);
		for (VariableDeclaration& global: units.parsed[i].globals) {
			if (i != 0 && global.functionConstantIndex) global.reflectionName = sourceName(global.name, i);
		}
		globals += units.parsed[i].globals.size();
	}
	resolveDeclarations(units);
	TranslationUnit result = std::move(units.parsed.front());
	for (size_t i = 1; i < units.parsed.size(); ++i) mergeInto(result, std::move(units.parsed[i]));
	return { std::move(result), true, std::move(storage) };
}

std::string linkedDiagnostic(std::string message, size_t unitCount) {
	for (size_t i = 1; i < unitCount; ++i) {
		const std::string prefix = unitPrefix(i);
		const std::string replacement = "[source unit " + std::to_string(i) + "] ";
		for (size_t at = message.find(prefix); at != std::string::npos; at = message.find(prefix, at + replacement.size())) {
			message.replace(at, prefix.size(), replacement);
		}
	}
	return message;
}

}
