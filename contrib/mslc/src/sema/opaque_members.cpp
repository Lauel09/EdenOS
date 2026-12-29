// Copyright (C) 2026 Lubos Dolezel

// A struct that holds a texture or a sampler by value ("struct Image { texture2d<half> tex; sampler smp; };"), or a
// pointer to thread or threadgroup memory beside other members, is a value of the language but has no SPIR-V form:
// an image cannot be a member of a value struct, and Logical addressing stores no pointer. Such a variable is
// therefore taken apart before lowering. Each opaque member (a "leaf") becomes a variable of its own, named by its
// dotted path, and the other members stay together in a struct of their own (the "rest"), which keeps the
// variable's name, so that accesses to them read as written. A helper takes the rest and then each leaf, in
// declaration order; a helper that returns such a struct returns the rest, and its caller names the leaves the
// helper returned (each has to be one of its parameters). Which descriptor a leaf names is settled while
// compiling, so an assignment to one is taken where the variable is declared only, not under a condition or in a
// loop.

#include "ast.h"
#include "lexer.h"
#include "sema.h"

#include <algorithm>
#include <iterator>
#include <map>
#include <memory>
#include <optional>
#include <set>

namespace mslc {

namespace {

// How a type divides into leaves and a rest.
struct Shape {
	enum class Kind { Plain, Leaf, Struct, Array };
	Kind kind = Kind::Plain;
	Type type;
	// Struct: the original declaration. Array: unused.
	const StructDecl* decl = nullptr;
	// Struct: one per field. Array: one per element.
	std::vector<std::shared_ptr<const Shape>> children;
	// The rest: the type left when the leaves are taken out. Meaningful unless kind is Leaf.
	Type rest;
	// An array of leaves only, which has no rest.
	bool noRest = false;

	bool splits() const { return kind != Kind::Plain; }
};
using ShapePtr = std::shared_ptr<const Shape>;

struct Variable {
	ShapePtr shape;
	std::string name;
	// Leaf path ("", ".tex", "[1].smp") to the name it is bound to now; absent while unassigned.
	std::map<std::string, std::string> leaves;
	unsigned depth = 0;
	// A reference parameter, or a part of it: its leaves are the caller's and are not assigned.
	bool isReference = false;
};
using VariablePtr = std::shared_ptr<Variable>;

struct Aggregate {
	ExpressionPtr rest;
	// Leaf path relative to the aggregate, and what it names. Null where unassigned.
	std::vector<std::pair<std::string, std::string>> leaves;
};

struct Signature {
	const FunctionDecl* function = nullptr;
	std::vector<ShapePtr> parameters;
	// Which parameters a call may leave out; kept here because the function's own list is rewritten.
	std::vector<bool> defaulted;
	ShapePtr result;
	// For each leaf of the result: the parameter it is, and the path of the leaf in that parameter.
	std::optional<std::vector<std::pair<size_t, std::string>>> returned;
};

ExpressionPtr identifier(const std::string& name, size_t line) {
	auto node = std::make_unique<Expression>();
	node->kind = ExpressionKind::Identifier;
	node->name = name;
	node->line = line;
	return node;
}

std::string describe(const Shape& shape) {
	return shape.decl ? "struct \"" + shape.decl->name + "\"" : "an array of textures, samplers or pointers";
}

class Splitter {
public:
	explicit Splitter(TranslationUnit& unit): _unit(unit) {}

	void run() {
		for (FunctionDecl& helper: _unit.helpers) {
			collect(helper);
		}
		for (size_t i = 0; i < _unit.helpers.size(); ++i) {
			process(_unit.helpers[i], false);
		}
		for (FunctionDecl& function: _unit.functions) {
			try {
				process(function, true);
			} catch (const CompileError& error) {
				// An entry point --stage leaves out must not fail the module.
				function.expansionError = error.what();
			}
		}
	}

private:
	TranslationUnit& _unit;
	std::map<std::string, ShapePtr> _structs;
	// Helpers that take or return a split struct, by name.
	std::map<std::string, std::vector<Signature>> _signatures;
	std::map<std::string, VariablePtr> _variables;
	Signature* _current = nullptr;
	std::vector<std::string> _parameterNames;
	std::set<std::string> _used;
	unsigned _depth = 0;

	// A value of this type is a leaf: it has no SPIR-V form as a struct member.
	static bool isLeaf(const Type& type) {
		if (type.resource != ResourceKind::None) {
			return true;
		}
		return type.isPointer && (type.addressSpace == AddressSpace::Thread
			|| type.addressSpace == AddressSpace::Threadgroup || type.addressSpace == AddressSpace::None);
	}

	// Whether a struct holds a texture or sampler by value, or a thread or threadgroup pointer beside other
	// members. A struct of thread pointers to textures and samplers only is lowered as it stands
	// (resource_structs.cpp).
	void survey(const StructDecl& decl, bool& value, bool& pointer, bool& other, unsigned depth) const {
		for (const StructField& field: decl.fields) {
			const Type& type = field.type;
			if (type.resource != ResourceKind::None) {
				(type.isPointer ? pointer : value) = true;
				continue;
			}
			if (isLeaf(type)) {
				pointer = other = true;
				continue;
			}
			const StructDecl* nested = type.isPointer || type.namedType.empty() ? nullptr
				: _unit.findStruct(type.namedType);
			if (nested && depth < 16) {
				survey(*nested, value, pointer, other, depth + 1);
			} else {
				other = true;
			}
		}
	}

	bool needsSplit(const StructDecl& decl) const {
		if (decl.isUnion || decl.unionCount || decl.hasConstructors || decl.lambda || decl.pixel || decl.interpolant) {
			return false;
		}
		bool value = false;
		bool pointer = false;
		bool other = false;
		survey(decl, value, pointer, other, 0);
		return value || (pointer && other);
	}

	static bool isBufferPointer(const Type& type) {
		return type.isPointer && type.resource == ResourceKind::None && !type.arrayLength
			&& (type.addressSpace == AddressSpace::Device || type.addressSpace == AddressSpace::Constant);
	}

	// A struct of resources (MSL 2.12.2): textures, samplers, device and constant pointers and structs of those
	// only. Passed to a function it is its members, each a parameter (expandResourceParameters), so its
	// pointers are leaves too.
	bool isResourceStruct(const StructDecl& decl, unsigned depth = 0) const {
		return depth < 16 && !decl.fields.empty()
			&& std::all_of(decl.fields.begin(), decl.fields.end(), [&](const StructField& field) {
				const Type& type = field.type;
				if (field.unionId || field.attributes.id || type.arrayLength) {
					return false;
				}
				if (type.resource != ResourceKind::None) {
					return !type.isPointer;
				}
				if (isBufferPointer(type)) {
					return true;
				}
				const StructDecl* nested = type.isPointer || type.namedType.empty() ? nullptr
					: _unit.findStruct(type.namedType);
				return nested && isResourceStruct(*nested, depth + 1);
			});
	}

	ShapePtr shapeOfStruct(const StructDecl& decl, bool member) {
		const bool resources = isResourceStruct(decl);
		const std::string key = decl.name + (member && resources ? " in resources" : "");
		const auto found = _structs.find(key);
		if (found != _structs.end()) {
			return found->second;
		}
		auto shape = std::make_shared<Shape>();
		shape->type.namedType = decl.name;
		shape->rest = shape->type;
		_structs[key] = shape;
		// A struct of pointers alone is split only as a member of a struct of resources.
		if (!needsSplit(decl) && !(member && resources)) {
			return shape;
		}
		shape->kind = Shape::Kind::Struct;
		shape->decl = &decl;
		StructDecl rest;
		rest.name = decl.name + (member && resources ? "$members" : "$rest");
		rest.alignment = decl.alignment;
		rest.isPacked = decl.isPacked;
		for (const StructField& field: decl.fields) {
			const ShapePtr child = resources && isBufferPointer(field.type) ? leaf(field.type)
				: shapeOf(field.type, resources);
			shape->children.push_back(child);
			if (child->kind == Shape::Kind::Leaf || child->noRest) {
				continue;
			}
			StructField kept = field;
			kept.type = child->rest;
			rest.fields.push_back(std::move(kept));
		}
		shape->noRest = rest.fields.empty();
		shape->rest.namedType = rest.name;
		_unit.structs.push_back(std::move(rest));
		return shape;
	}

	static ShapePtr leaf(const Type& type) {
		auto shape = std::make_shared<Shape>();
		shape->kind = Shape::Kind::Leaf;
		shape->type = type;
		shape->type.addressSpace = type.isPointer ? type.addressSpace : AddressSpace::None;
		return shape;
	}

	ShapePtr shapeOf(const Type& type, bool member = false) {
		auto plain = [&]() {
			auto shape = std::make_shared<Shape>();
			shape->type = shape->rest = type;
			return shape;
		};
		if (type.arrayLength) {
			Type element = type;
			element.dropOuterDimension();
			const ShapePtr inner = shapeOf(element, member);
			if (!inner->splits()) {
				return plain();
			}
			if (*type.arrayLength > 1024) {
				throw CompileError("an array of more than 1024 textures, samplers or structs of them is not lowered "
					"in thread memory");
			}
			auto shape = std::make_shared<Shape>();
			shape->kind = Shape::Kind::Array;
			shape->type = type;
			shape->rest = inner->rest;
			shape->noRest = inner->kind == Shape::Kind::Leaf || inner->noRest;
			shape->rest.arrayLength = type.arrayLength;
			shape->rest.isStdArray = type.isStdArray;
			shape->rest.innerArrayLengths = type.innerArrayLengths;
			shape->children.assign(*type.arrayLength, inner);
			return shape;
		}
		if (isLeaf(type)) {
			return leaf(type);
		}
		if (type.isPointer || type.namedType.empty()) {
			return plain();
		}
		const StructDecl* decl = _unit.findStruct(type.namedType);
		if (!decl) {
			return plain();
		}
		const ShapePtr shape = shapeOfStruct(*decl, member);
		return shape->splits() ? shape : plain();
	}

	// The shape a parameter is split by: a by-value one or a thread reference. Anything in device, constant or
	// threadgroup memory is memory, not a set of variables.
	ShapePtr parameterShape(const Parameter& parameter) {
		const Type& type = parameter.type;
		if (type.isPointer || type.resource != ResourceKind::None || type.namedType.empty()
			|| (type.addressSpace != AddressSpace::None && type.addressSpace != AddressSpace::Thread)) {
			return nullptr;
		}
		const ShapePtr shape = shapeOf(type);
		return shape->splits() ? shape : nullptr;
	}

	void collect(const FunctionDecl& function) {
		Signature signature;
		signature.function = &function;
		bool any = false;
		for (const Parameter& parameter: function.parameters) {
			signature.parameters.push_back(parameterShape(parameter));
			signature.defaulted.push_back(parameter.hasDefault);
			any = any || signature.parameters.back();
		}
		if (!function.returnsReference && !function.returnType.isPointer && !function.returnType.namedType.empty()) {
			const ShapePtr result = shapeOf(function.returnType);
			if (result->splits()) {
				signature.result = result;
				any = true;
			}
		}
		if (any || _signatures.count(function.name)) {
			_signatures[function.name].push_back(std::move(signature));
		}
	}

	static void leafPaths(const Shape& shape, const std::string& path, std::vector<std::pair<std::string, const Shape*>>& out) {
		if (shape.kind == Shape::Kind::Leaf) {
			out.emplace_back(path, &shape);
		} else if (shape.kind == Shape::Kind::Struct) {
			for (size_t i = 0; i < shape.children.size(); ++i) {
				leafPaths(*shape.children[i], path + "." + shape.decl->fields[i].name, out);
			}
		} else if (shape.kind == Shape::Kind::Array) {
			for (size_t i = 0; i < shape.children.size(); ++i) {
				leafPaths(*shape.children[i], path + "[" + std::to_string(i) + "]", out);
			}
		}
	}

	std::string freshName(const std::string& wanted) {
		std::string name = wanted;
		for (unsigned version = 2; !_used.insert(name).second; ++version) {
			name = wanted + "#" + std::to_string(version);
		}
		return name;
	}

	void process(FunctionDecl& function, bool entry) {
		_variables.clear();
		_used.clear();
		_parameterNames.clear();
		_origins.clear();
		_calls.clear();
		// Left over from an entry point that failed.
		_pending.clear();
		_unset.clear();
		_unsetDeclarations.clear();
		_depth = 0;
		_current = nullptr;
		if (const auto found = _signatures.find(function.name); found != _signatures.end()) {
			for (Signature& signature: found->second) {
				if (signature.function == &function) {
					_current = &signature;
				}
			}
		}
		if (entry && !function.returnType.isPointer && !function.returnType.namedType.empty()
			&& shapeOf(function.returnType)->splits()) {
			return;
		}
		std::vector<Parameter> parameters;
		bool changed = false;
		for (size_t i = 0; i < function.parameters.size(); ++i) {
			const Parameter& parameter = function.parameters[i];
			_parameterNames.push_back(parameter.name);
			const ShapePtr shape = function.body || !entry ? parameterShape(parameter) : nullptr;
			if (!shape) {
				parameters.push_back(parameter);
				continue;
			}
			auto variable = std::make_shared<Variable>();
			variable->shape = shape;
			variable->name = parameter.name;
			variable->isReference = parameter.isReference;
			std::vector<std::pair<std::string, const Shape*>> leaves;
			leafPaths(*shape, "", leaves);
			std::vector<Parameter> split;
			for (const auto& [path, leaf]: leaves) {
				Parameter made;
				made.type = leaf->type;
				made.name = parameter.name.empty() ? std::string() : freshName(parameter.name + path);
				if (!parameter.name.empty()) {
					variable->leaves[path] = made.name;
				}
				split.push_back(std::move(made));
			}
			if (!parameter.name.empty()) {
				_variables[parameter.name] = variable;
			}
			// An entry point's struct of resources alone is flattened by expandResourceParameters, which names its
			// members by the same paths.
			if (entry) {
				parameters.push_back(parameter);
				continue;
			}
			changed = true;
			if (parameter.hasDefault) {
				throw CompileError("a default argument for " + describe(*shape) + " is not lowered");
			}
			if (shape->noRest) {
				parameters.insert(parameters.end(), split.begin(), split.end());
				continue;
			}
			Parameter rest = parameter;
			rest.type = shape->rest;
			rest.type.addressSpace = parameter.type.addressSpace;
			rest.type.isConst = parameter.type.isConst;
			parameters.push_back(std::move(rest));
			parameters.insert(parameters.end(), split.begin(), split.end());
		}
		if (function.body) {
			statement(*function.body);
			// At the top of the function, so that a call in a loop's condition finds them.
			std::vector<StatementPtr>& statements = function.body->children;
			statements.insert(statements.begin(), std::make_move_iterator(_unsetDeclarations.begin()),
				std::make_move_iterator(_unsetDeclarations.end()));
		}
		if (_current && _current->result) {
			function.returnType = _current->result->rest;
			if (!_current->returned && function.body) {
				throw CompileError("\"" + function.name + "\" returns " + describe(*_current->result)
					+ " and has no return statement that names it");
			}
		}
		if (changed) {
			function.parameters = std::move(parameters);
		}
	}

	// What a chain of members and literal elements from a split variable names.
	struct Place {
		VariablePtr variable;
		std::string path;
		const Shape* shape;
	};

	std::optional<Place> place(Expression& node) {
		if (node.kind == ExpressionKind::Identifier) {
			const auto found = node.fileScope ? _variables.end() : _variables.find(node.name);
			if (found == _variables.end()) {
				return std::nullopt;
			}
			return Place{ found->second, "", found->second->shape.get() };
		}
		if ((node.kind != ExpressionKind::Member || node.isArrow) && node.kind != ExpressionKind::Index) {
			return std::nullopt;
		}
		if (!node.left) {
			return std::nullopt;
		}
		std::optional<Place> base = place(*node.left);
		if (!base || base->shape->kind == Shape::Kind::Leaf) {
			return std::nullopt;
		}
		if (base->shape->kind == Shape::Kind::Plain) {
			// Part of the rest: the chain stays as written.
			for (ExpressionPtr& argument: node.arguments) {
				expression(argument);
			}
			return base;
		}
		if (node.kind == ExpressionKind::Member) {
			if (base->shape->kind != Shape::Kind::Struct) {
				return std::nullopt;
			}
			const std::vector<StructField>& fields = base->shape->decl->fields;
			for (size_t i = 0; i < fields.size(); ++i) {
				if (fields[i].name == node.memberName) {
					return Place{ base->variable, base->path + "." + node.memberName, base->shape->children[i].get() };
				}
			}
			throw CompileError(describe(*base->shape) + " has no member \"" + node.memberName + "\"");
		}
		if (base->shape->kind != Shape::Kind::Array || node.arguments.size() != 1) {
			return std::nullopt;
		}
		const Expression* index = node.arguments[0].get();
		while (index->constantValue) {
			index = index->constantValue.get();
		}
		if (index->kind != ExpressionKind::IntLiteral) {
			// Elements without leaves may be chosen at run time, but every element of this array has one.
			throw CompileError("\"" + base->variable->name + base->path + "\" holds a texture, sampler or pointer in "
				"each element, so it is indexed by a constant only: the descriptor is chosen while compiling");
		}
		if (index->intValue >= base->shape->children.size()) {
			throw CompileError("the index " + std::to_string(index->intValue) + " is outside the array \""
				+ base->variable->name + base->path + "\"");
		}
		return Place{ base->variable, base->path + "[" + std::to_string(index->intValue) + "]",
			base->shape->children[index->intValue].get() };
	}

	static std::string leafName(const Place& at, const std::string& suffix = std::string()) {
		const auto found = at.variable->leaves.find(at.path + suffix);
		if (found == at.variable->leaves.end()) {
			throw CompileError("\"" + at.variable->name + at.path + suffix + "\" is used before it is assigned");
		}
		return found->second;
	}

	// The names the leaves of an aggregate place are bound to; empty where unassigned.
	static std::vector<std::pair<std::string, std::string>> placeLeaves(const Place& at) {
		std::vector<std::pair<std::string, const Shape*>> paths;
		leafPaths(*at.shape, "", paths);
		std::vector<std::pair<std::string, std::string>> leaves;
		for (const auto& [path, shape]: paths) {
			const auto found = at.variable->leaves.find(at.path + path);
			leaves.emplace_back(path, found == at.variable->leaves.end() ? std::string() : found->second);
		}
		return leaves;
	}

	static bool isVoid(const Type& type) {
		return type.scalar == ScalarKind::Void && type.namedType.empty() && !type.isPointer && !type.arrayLength
			&& type.resource == ResourceKind::None && !type.vectorWidth && !type.matrixColumns;
	}

	void expression(ExpressionPtr& node) {
		if (!node) {
			return;
		}
		if (const std::optional<Place> at = place(*node)) {
			if (at->shape->kind == Shape::Kind::Leaf) {
				node = identifier(leafName(*at), node->line);
			} else if (at->shape->splits()) {
				throw CompileError("\"" + at->variable->name + at->path + "\" is " + describe(*at->shape) + " with a "
					"texture, sampler or pointer member; mslc lowers it passed, copied, returned or assigned, and "
					"not used as a value here");
			}
			return;
		}
		// "(void)s;" uses nothing of s.
		if (node->kind == ExpressionKind::Construct && node->constructType && node->arguments.size() == 1
			&& isVoid(*node->constructType)) {
			if (const std::optional<Place> at = place(*node->arguments[0]); at && at->shape->splits()) {
				auto zero = std::make_unique<Expression>();
				zero->kind = ExpressionKind::IntLiteral;
				zero->line = node->line;
				node->arguments[0] = std::move(zero);
				return;
			}
		}
		if (node->kind == ExpressionKind::Call && node->left && node->left->kind == ExpressionKind::Identifier) {
			call(*node);
			if (const Signature* signature = called(*node); signature && signature->result) {
				throw CompileError("the result of \"" + signature->function->name + "\" holds a texture, sampler or "
					"pointer; mslc lowers it initialising or assigned to a variable, or passed to a function");
			}
			return;
		}
		if (node->kind == ExpressionKind::Assign && node->left) {
			if (const std::optional<Place> at = place(*node->left); at && at->shape->splits()) {
				throw CompileError("\"" + at->variable->name + at->path + "\" holds a texture, sampler or pointer, so "
					"an assignment to it is lowered only as a statement of its own");
			}
		}
		expression(node->left);
		expression(node->right);
		for (ExpressionPtr& argument: node->arguments) {
			expression(argument);
		}
		for (InitializerElement& element: node->elements) {
			expression(element.value);
		}
	}

	std::vector<std::string> namesOf(const Expression& node) const {
		std::vector<std::string> names = node.left->overloadNames;
		if (names.empty()) {
			names.push_back(node.left->name);
		}
		return names;
	}

	// The signature a rewritten call was resolved to, for its result.
	std::map<const Expression*, const Signature*> _calls;
	const Signature* called(const Expression& node) const {
		const auto found = _calls.find(&node);
		return found == _calls.end() ? nullptr : found->second;
	}

	// Whether an argument, not yet rewritten, can be a value of this split type.
	bool fits(Expression& argument, const Shape* wanted) {
		if (argument.kind == ExpressionKind::InitList) {
			return !argument.constructType || (wanted && argument.constructType->namedType == wanted->type.namedType
				&& !argument.constructType->arrayLength) || (!wanted && !splitsType(*argument.constructType));
		}
		if (argument.kind == ExpressionKind::Call && argument.left && argument.left->kind == ExpressionKind::Identifier) {
			for (const std::string& name: namesOf(argument)) {
				const auto found = _signatures.find(name);
				if (found != _signatures.end() && !found->second.empty() && found->second.front().result) {
					return wanted && found->second.front().result->decl == wanted->decl;
				}
			}
			return true;
		}
		const std::optional<Place> at = place(argument);
		if (at && at->shape->splits() && at->shape->kind != Shape::Kind::Leaf) {
			return wanted && at->shape->decl == wanted->decl;
		}
		return !wanted;
	}

	bool splitsType(const Type& type) {
		return !type.isPointer && shapeOf(type)->splits();
	}

	// Rewrites the arguments of a call: one for a split struct becomes its rest and its leaves.
	void call(Expression& node) {
		const Signature* chosen = nullptr;
		bool listed = false;
		for (const std::string& name: namesOf(node)) {
			const auto found = _signatures.find(name);
			if (found == _signatures.end()) {
				continue;
			}
			listed = true;
			for (const Signature& signature: found->second) {
				const size_t count = node.arguments.size();
				if (count > signature.parameters.size()) {
					continue;
				}
				bool matches = true;
				for (size_t i = 0; i < signature.parameters.size() && matches; ++i) {
					matches = i < count ? fits(*node.arguments[i], signature.parameters[i].get())
						: signature.defaulted[i] && !signature.parameters[i];
				}
				if (!matches) {
					continue;
				}
				if (chosen) {
					// Overloads that differ elsewhere are chosen between after the rewrite.
					for (size_t i = 0; i < count; ++i) {
						const Shape* first = i < chosen->parameters.size() ? chosen->parameters[i].get() : nullptr;
						if (first != signature.parameters[i].get()) {
							throw CompileError("the overloads of \"" + name + "\" take different structs of textures, "
								"samplers or pointers for argument " + std::to_string(i + 1) + ", which mslc does not "
								"tell apart");
						}
					}
					if (chosen->result != signature.result) {
						throw CompileError("the overloads of \"" + name + "\" return different structs, which mslc "
							"does not tell apart");
					}
					continue;
				}
				chosen = &signature;
			}
		}
		if (!chosen) {
			for (ExpressionPtr& argument: node.arguments) {
				expression(argument);
			}
			if (listed) {
				_calls.erase(&node);
			}
			return;
		}
		std::vector<ExpressionPtr> expanded;
		for (size_t i = 0; i < node.arguments.size(); ++i) {
			const ShapePtr& shape = chosen->parameters[i];
			if (!shape) {
				expression(node.arguments[i]);
				expanded.push_back(std::move(node.arguments[i]));
				continue;
			}
			const size_t line = node.arguments[i]->line;
			Aggregate value = aggregate(node.arguments[i], *shape);
			if (!shape->noRest) {
				expanded.push_back(std::move(value.rest));
			} else if (value.rest && value.rest->kind == ExpressionKind::Call) {
				throw CompileError("assign the result of a call to a variable before passing it on");
			}
			std::vector<std::pair<std::string, const Shape*>> paths;
			leafPaths(*shape, "", paths);
			if (value.leaves.size() != paths.size()) {
				throw CompileError("argument " + std::to_string(i + 1) + " of the call to \"" + chosen->function->name
					+ "\" is an array of another length");
			}
			for (size_t leaf = 0; leaf < paths.size(); ++leaf) {
				const std::string& path = paths[leaf].first;
				std::string name = value.leaves[leaf].second;
				if (name.empty()) {
					name = unsetPointer(*paths[leaf].second);
				}
				if (name.empty()) {
					throw CompileError("argument " + std::to_string(i + 1) + " of the call to \""
						+ chosen->function->name + "\": its member \"" + path + "\" is not assigned");
				}
				expanded.push_back(identifier(name, line));
			}
		}
		node.arguments = std::move(expanded);
		_calls[&node] = chosen;
	}

	// A struct may be passed with a pointer nothing was assigned to, as long as nothing reads it: a thread one points
	// at a variable of its own, a device or constant one is null. Empty where nothing can stand in for the leaf.
	std::map<const Shape*, std::string> _unset;
	std::vector<StatementPtr> _unsetDeclarations;
	std::string unsetPointer(const Shape& leaf) {
		const Type& type = leaf.type;
		const StructDecl* decl = type.namedType.empty() ? nullptr : _unit.findStruct(type.namedType);
		const bool buffer = isBufferPointer(type);
		if (!buffer && (type.resource != ResourceKind::None || type.addressSpace != AddressSpace::Thread || type.isAtomic
			|| (decl && !_unit.defaultConstructsTrivially(*decl)))) {
			return std::string();
		}
		std::string& name = _unset[&leaf];
		if (!name.empty()) {
			return name;
		}
		if (buffer) {
			auto null = std::make_unique<Expression>();
			null->kind = ExpressionKind::InitList;
			name = declare(freshName("$leaf"), type, std::move(null), _unsetDeclarations);
			return name;
		}
		Type pointee = type;
		pointee.isPointer = false;
		pointee.isConst = false;
		pointee.addressSpace = AddressSpace::None;
		auto address = std::make_unique<Expression>();
		address->kind = ExpressionKind::Unary;
		address->unaryOperator = UnaryOperator::AddressOf;
		address->left = identifier(declare(freshName("$unset"), pointee, nullptr, _unsetDeclarations), 0);
		name = declare(freshName("$leaf"), type, std::move(address), _unsetDeclarations);
		return name;
	}

	bool standsIn(const std::string& name) const {
		return std::any_of(_unset.begin(), _unset.end(), [&](const auto& entry) { return entry.second == name; });
	}

	static ExpressionPtr emptyList(const Type& type, size_t line) {
		auto list = std::make_unique<Expression>();
		list->kind = ExpressionKind::InitList;
		list->constructType = type;
		list->namesConcreteStruct = true;
		list->line = line;
		return list;
	}

	// A value of a split type, taken apart. "node" is consumed.
	Aggregate aggregate(ExpressionPtr& node, const Shape& shape) {
		const size_t line = node->line;
		Aggregate result;
		if (const std::optional<Place> at = place(*node)) {
			if (at->shape->splits() && at->shape->decl == shape.decl && at->shape->kind == shape.kind) {
				result.leaves = placeLeaves(*at);
				result.rest = at->shape->noRest ? emptyList(at->shape->rest, line) : std::move(node);
				return result;
			}
			throw CompileError("\"" + at->variable->name + at->path + "\" is not " + describe(shape));
		}
		if (node->kind == ExpressionKind::InitList) {
			return list(*node, shape);
		}
		if (node->kind == ExpressionKind::Call && node->left && node->left->kind == ExpressionKind::Identifier) {
			call(*node);
			const Signature* signature = called(*node);
			if (!signature || !signature->result || signature->result->decl != shape.decl) {
				throw CompileError("a call that initialises " + describe(shape) + " has to be of a function "
					"defined above that returns one");
			}
			if (!signature->returned) {
				throw CompileError("\"" + signature->function->name + "\" is used before its definition, which says "
					"which of its parameters it returns");
			}
			std::vector<std::pair<std::string, const Shape*>> paths;
			leafPaths(shape, "", paths);
			// The argument each parameter's leaf was passed as.
			std::map<std::pair<size_t, std::string>, const Expression*> passed;
			size_t position = 0;
			for (size_t i = 0; i < signature->parameters.size(); ++i) {
				if (!signature->parameters[i]) {
					if (position < node->arguments.size()) {
						passed[{ i, "" }] = node->arguments[position].get();
					}
					++position;
					continue;
				}
				std::vector<std::pair<std::string, const Shape*>> inner;
				leafPaths(*signature->parameters[i], "", inner);
				position += signature->parameters[i]->noRest ? 0 : 1;
				for (const auto& [path, leaf]: inner) {
					passed[{ i, path }] = node->arguments[position++].get();
				}
			}
			for (size_t i = 0; i < paths.size(); ++i) {
				const auto found = passed.find((*signature->returned)[i]);
				if (found == passed.end() || found->second->kind != ExpressionKind::Identifier) {
					throw CompileError("\"" + signature->function->name + "\" returns one of its parameters in a "
						"texture, sampler or pointer member, so the call has to name it");
				}
				const std::string& name = found->second->name;
				// What stood in for an unassigned pointer is not a value the caller may read.
				result.leaves.emplace_back(paths[i].first, standsIn(name) ? std::string() : name);
			}
			result.rest = std::move(node);
			return result;
		}
		throw CompileError(describe(shape) + " is made by a braced list, a copy or a function that returns it; other "
			"expressions of it are not lowered");
	}

	// A braced list where its type is already given (a member's, or a declaration's) is written without one.
	static void untype(Expression& list) {
		if (list.kind == ExpressionKind::InitList) {
			list.constructType.reset();
			list.namesConcreteStruct = false;
		}
	}

	Aggregate list(Expression& node, const Shape& shape) {
		if (node.constructType && node.constructType->namedType != shape.type.namedType
			&& shape.kind == Shape::Kind::Struct) {
			throw CompileError("a " + node.constructType->namedType + " does not initialise " + describe(shape));
		}
		Aggregate result;
		std::vector<std::pair<std::string, const Shape*>> paths;
		leafPaths(shape, "", paths);
		std::map<std::string, std::string> assigned;
		ExpressionPtr rest = emptyList(shape.rest, node.line);
		if (shape.kind == Shape::Kind::Array) {
			rest->namesConcreteStruct = false;
		}
		size_t next = 0;
		for (InitializerElement& element: node.elements) {
			std::string step;
			if (!element.fieldName.empty()) {
				if (shape.kind != Shape::Kind::Struct) {
					throw CompileError("a field designator requires a struct initializer");
				}
				for (next = 0; next < shape.children.size() && shape.decl->fields[next].name != element.fieldName;) {
					++next;
				}
			}
			if (next >= shape.children.size()) {
				throw CompileError("excess or unknown elements in the initializer of " + describe(shape));
			}
			const Shape& child = *shape.children[next];
			InitializerElement kept;
			if (shape.kind == Shape::Kind::Struct) {
				// By name: the rest has fewer fields, so the position says nothing there.
				kept.fieldName = shape.decl->fields[next].name;
				step = "." + kept.fieldName;
			} else {
				step = "[" + std::to_string(next) + "]";
			}
			++next;
			if (child.kind == Shape::Kind::Leaf) {
				assigned[step] = leafValue(element.value, child);
				continue;
			}
			if (child.splits()) {
				Aggregate inner = aggregate(element.value, child);
				for (const auto& [path, name]: inner.leaves) {
					if (!name.empty()) {
						assigned[step + path] = name;
					}
				}
				if (child.noRest) {
					continue;
				}
				kept.value = std::move(inner.rest);
				untype(*kept.value);
			} else {
				expression(element.value);
				kept.value = std::move(element.value);
			}
			rest->elements.push_back(std::move(kept));
		}
		for (const auto& [path, leaf]: paths) {
			result.leaves.emplace_back(path, assigned[path]);
		}
		result.rest = std::move(rest);
		return result;
	}

	// The name a leaf is bound to by this expression: a name it already has, or one declared for it in
	// "_pending" (a sampler's or pointer's initialiser is an expression of its own).
	std::vector<StatementPtr> _pending;
	std::string leafValue(ExpressionPtr& value, const Shape& leaf) {
		expression(value);
		if (value->kind == ExpressionKind::Identifier && !value->fileScope) {
			return value->name;
		}
		return declare(freshName("$leaf"), leaf.type, std::move(value), _pending);
	}

	static std::string declare(const std::string& name, const Type& type, ExpressionPtr initializer,
		std::vector<StatementPtr>& out) {
		auto statement = std::make_unique<Statement>();
		statement->kind = StatementKind::DeclarationStatement;
		statement->line = initializer ? initializer->line : 0;
		statement->declaration.emplace();
		statement->declaration->type = type;
		statement->declaration->name = name;
		statement->declaration->initializer = std::move(initializer);
		out.push_back(std::move(statement));
		return name;
	}

	// Binds the leaves of "at" to what was assigned, by a declaration of each.
	void bindLeaves(const Place& at, const std::vector<std::pair<std::string, std::string>>& leaves,
		std::vector<StatementPtr>& out, size_t line) {
		std::vector<std::pair<std::string, const Shape*>> shapes;
		leafPaths(*at.shape, "", shapes);
		for (size_t i = 0; i < shapes.size(); ++i) {
			const std::string path = at.path + shapes[i].first;
			if (leaves[i].second.empty()) {
				at.variable->leaves.erase(path);
				continue;
			}
			at.variable->leaves[path] = declare(freshName(at.variable->name + path), shapes[i].second->type,
				identifier(leaves[i].second, line), out);
		}
	}

	void assignable(const Place& at) const {
		if (at.variable->isReference) {
			throw CompileError("\"" + at.variable->name + at.path + "\" belongs to a reference parameter; mslc does "
				"not assign a texture, sampler or pointer member of the caller's struct");
		}
		if (_depth != at.variable->depth) {
			throw CompileError("\"" + at.variable->name + at.path + "\" is assigned under a condition or in a loop, "
				"which would choose the texture, sampler or pointer it names at run time; mslc lowers an assignment "
				"where the variable is declared");
		}
	}

	// An assignment statement to a leaf or to a split aggregate.
	bool assignment(Statement& node, std::vector<StatementPtr>& out) {
		Expression* assign = node.expression.get();
		if (node.kind != StatementKind::ExpressionStatement || !assign || assign->kind != ExpressionKind::Assign
			|| !assign->left) {
			return false;
		}
		const std::optional<Place> at = place(*assign->left);
		if (!at || !at->shape->splits()) {
			return false;
		}
		if (assign->compoundOperator) {
			throw CompileError("only = assigns \"" + at->variable->name + at->path + "\"");
		}
		assignable(*at);
		const size_t line = assign->line;
		if (at->shape->kind == Shape::Kind::Leaf) {
			expression(assign->right);
			at->variable->leaves[at->path] = declare(freshName(at->variable->name + at->path), at->shape->type,
				std::move(assign->right), _pending);
			flush(out);
			return true;
		}
		Aggregate value = aggregate(assign->right, *at->shape);
		flush(out);
		if (!at->shape->noRest) {
			assign->right = std::move(value.rest);
			auto kept = std::make_unique<Statement>();
			kept->kind = StatementKind::ExpressionStatement;
			kept->line = node.line;
			kept->expression = std::move(node.expression);
			out.push_back(std::move(kept));
		} else if (value.rest && value.rest->kind == ExpressionKind::Call) {
			dropped(std::move(value.rest), line, out);
		}
		bindLeaves(*at, value.leaves, out, line);
		return true;
	}

	static void dropped(ExpressionPtr call, size_t line, std::vector<StatementPtr>& out) {
		auto statement = std::make_unique<Statement>();
		statement->kind = StatementKind::ExpressionStatement;
		statement->line = line;
		statement->expression = std::move(call);
		out.push_back(std::move(statement));
	}

	void flush(std::vector<StatementPtr>& out) {
		for (StatementPtr& statement: _pending) {
			out.push_back(std::move(statement));
		}
		_pending.clear();
	}

	// Whether an initialiser is one aggregate() takes apart.
	bool takenApart(Expression& initializer) {
		if (initializer.kind == ExpressionKind::InitList) {
			return true;
		}
		if (initializer.kind == ExpressionKind::Call && initializer.left
			&& initializer.left->kind == ExpressionKind::Identifier) {
			const std::vector<std::string> names = namesOf(initializer);
			return std::any_of(names.begin(), names.end(), [&](const std::string& name) {
				const auto found = _signatures.find(name);
				return found != _signatures.end() && !found->second.empty() && found->second.front().result;
			});
		}
		const std::optional<Place> at = place(initializer);
		return at && at->shape->splits();
	}

	bool declaration(Statement& node, std::vector<StatementPtr>& out) {
		if (node.kind != StatementKind::DeclarationStatement || !node.declaration) {
			return false;
		}
		VariableDeclaration& declared = *node.declaration;
		Type type = declared.type;
		if (type.isAuto && declared.initializer) {
			if (const std::optional<Place> at = place(*declared.initializer); at && at->shape->splits()) {
				type = at->shape->type;
			}
		}
		const bool local = !type.isPointer && type.resource == ResourceKind::None && (type.arrayLength
			|| !type.namedType.empty()) && (type.addressSpace == AddressSpace::None
			|| type.addressSpace == AddressSpace::Thread) && declared.deferredLengths.empty();
		const ShapePtr shape = local ? shapeOf(type) : nullptr;
		if (!shape || !shape->splits() || shape->kind == Shape::Kind::Leaf) {
			return false;
		}
		if (declared.initializer && !takenApart(*declared.initializer)) {
			return false;
		}
		if (declared.isReference) {
			// A reference names the variable or the part of one it is bound to.
			if (!declared.initializer) {
				return false;
			}
			const std::optional<Place> at = place(*declared.initializer);
			if (!at || !at->path.empty()) {
				throw CompileError("the reference \"" + declared.name + "\" to " + describe(*shape) + " is lowered "
					"bound to a whole variable only");
			}
			_variables[declared.name] = at->variable;
			return true;
		}
		auto variable = std::make_shared<Variable>();
		variable->shape = shape;
		variable->name = declared.name;
		variable->depth = _depth;
		std::optional<Aggregate> value;
		if (declared.initializer) {
			value = aggregate(declared.initializer, *shape);
		}
		flush(out);
		const size_t line = node.line;
		if (shape->noRest && value && value->rest && value->rest->kind == ExpressionKind::Call) {
			dropped(std::move(value->rest), line, out);
		}
		if (!shape->noRest) {
			declared.type = shape->rest;
			declared.type.isConst = type.isConst;
			declared.type.addressSpace = type.addressSpace;
			declared.initializer = value ? std::move(value->rest) : nullptr;
			if (declared.initializer) {
				untype(*declared.initializer);
			}
			auto kept = std::make_unique<Statement>();
			kept->kind = StatementKind::DeclarationStatement;
			kept->line = line;
			kept->declaration = std::move(node.declaration);
			out.push_back(std::move(kept));
		}
		_variables[variable->name] = variable;
		if (value) {
			bindLeaves(Place{ variable, "", shape.get() }, value->leaves, out, line);
		}
		return true;
	}

	void returned(Statement& node, std::vector<StatementPtr>& out) {
		Aggregate value = aggregate(node.expression, *_current->result);
		flush(out);
		std::vector<std::pair<size_t, std::string>> origins;
		for (const auto& [path, name]: value.leaves) {
			std::optional<std::pair<size_t, std::string>> origin;
			for (size_t i = 0; i < _parameterNames.size() && !origin; ++i) {
				const std::string& parameter = _parameterNames[i];
				if (parameter.empty() || name.compare(0, parameter.size(), parameter) != 0) {
					continue;
				}
				const std::string tail = name.substr(parameter.size());
				if (tail.empty() || (_current->parameters[i] && (tail[0] == '.' || tail[0] == '[')
						&& tail.find('#') == std::string::npos)) {
					origin = std::make_pair(i, tail);
				}
			}
			if (!origin) {
				// A copy of a parameter's leaf, made by assigning it to a local.
				const auto found = _origins.find(name);
				if (found != _origins.end()) {
					origin = found->second;
				}
			}
			if (!origin) {
				throw CompileError("\"" + _current->function->name + "\" returns \"" + path + "\" as something other "
					"than one of its parameters, which mslc resolves while compiling");
			}
			origins.push_back(*origin);
		}
		if (_current->returned && *_current->returned != origins) {
			throw CompileError("\"" + _current->function->name + "\" returns different textures, samplers or "
				"pointers from different return statements, which would be chosen at run time");
		}
		_current->returned = origins;
		node.expression = std::move(value.rest);
	}

	// What a declared leaf name copies, when that is a parameter or a leaf of one.
	std::map<std::string, std::pair<size_t, std::string>> _origins;
	void noteOrigins(const std::vector<StatementPtr>& statements) {
		for (const StatementPtr& statement: statements) {
			if (statement->kind != StatementKind::DeclarationStatement || !statement->declaration
				|| !statement->declaration->initializer
				|| statement->declaration->initializer->kind != ExpressionKind::Identifier) {
				continue;
			}
			const std::string& name = statement->declaration->initializer->name;
			if (const auto found = _origins.find(name); found != _origins.end()) {
				_origins[statement->declaration->name] = found->second;
				continue;
			}
			for (size_t i = 0; i < _parameterNames.size(); ++i) {
				const std::string& parameter = _parameterNames[i];
				if (parameter.empty() || name.compare(0, parameter.size(), parameter) != 0) {
					continue;
				}
				const std::string tail = name.substr(parameter.size());
				if (tail.empty() || tail[0] == '.' || tail[0] == '[') {
					_origins[statement->declaration->name] = { i, tail };
				}
			}
		}
	}

	// The statements of one block: a split declaration or assignment becomes several of them.
	void block(std::vector<StatementPtr>& statements) {
		std::vector<StatementPtr> out;
		for (StatementPtr& child: statements) {
			const size_t before = out.size();
			if (declaration(*child, out) || assignment(*child, out)) {
				std::vector<StatementPtr> made;
				std::move(out.begin() + before, out.end(), std::back_inserter(made));
				out.resize(before);
				noteOrigins(made);
				std::move(made.begin(), made.end(), std::back_inserter(out));
				continue;
			}
			if (child->declaration) {
				// Another variable of the name hides the split one for the rest of the block.
				expression(child->declaration->initializer);
				flush(out);
				_variables.erase(child->declaration->name);
				_used.insert(child->declaration->name);
				out.push_back(std::move(child));
				continue;
			}
			if (child->kind == StatementKind::Return && _current && _current->result && child->expression) {
				returned(*child, out);
			} else {
				statement(*child);
			}
			flush(out);
			out.push_back(std::move(child));
		}
		statements = std::move(out);
	}

	void nested(StatementPtr& node) {
		if (!node) {
			return;
		}
		const std::map<std::string, VariablePtr> outer = _variables;
		++_depth;
		if (node->kind != StatementKind::Compound) {
			// One statement that is its own block ("if (c) s.t = a;").
			auto wrapper = std::make_unique<Statement>();
			wrapper->kind = StatementKind::Compound;
			wrapper->line = node->line;
			wrapper->children.push_back(std::move(node));
			node = std::move(wrapper);
		}
		block(node->children);
		--_depth;
		_variables = outer;
	}

	void statement(Statement& node) {
		if (node.kind == StatementKind::Compound) {
			const std::map<std::string, VariablePtr> outer = _variables;
			block(node.children);
			_variables = outer;
			return;
		}
		if (node.kind == StatementKind::Return && _current && _current->result && node.expression) {
			std::vector<StatementPtr> out;
			returned(node, out);
			if (!out.empty()) {
				throw CompileError("return a variable or a braced list of parameters from a block");
			}
			return;
		}
		// A call whose value is dropped.
		if (node.expression && node.expression->kind == ExpressionKind::Call && node.expression->left
			&& node.expression->left->kind == ExpressionKind::Identifier) {
			call(*node.expression);
		} else {
			expression(node.expression);
		}
		expression(node.assertCondition);
		if (node.forInitializer) {
			expression(node.forInitializer->initializer);
		}
		expression(node.forCondition);
		expression(node.forIncrement);
		expression(node.whileCondition);
		nested(node.thenBranch);
		nested(node.elseBranch);
		nested(node.forBody);
		nested(node.whileBody);
		for (SwitchCase& kase: node.switchCases) {
			const std::map<std::string, VariablePtr> outer = _variables;
			++_depth;
			block(kase.body);
			--_depth;
			_variables = outer;
		}
		block(node.switchPreamble);
	}
};

}

void splitOpaqueMembers(TranslationUnit& unit) {
	const bool any = std::any_of(unit.structs.begin(), unit.structs.end(), [&](const StructDecl& decl) {
		return std::any_of(decl.fields.begin(), decl.fields.end(), [](const StructField& field) {
			const Type& type = field.type;
			return type.resource != ResourceKind::None || (type.isPointer
				&& type.addressSpace != AddressSpace::Device && type.addressSpace != AddressSpace::Constant);
		});
	});
	if (any) {
		Splitter(unit).run();
	}
}

}
