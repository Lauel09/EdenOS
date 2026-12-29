#include "parser/internal.h"

namespace mslc {

std::string Parser::parseOperatorName(const std::string& quoted, bool member) {
	static const std::set<std::string_view> binary { "+", "-", "*", "/", "%", "&", "|", "^", "<<", ">>",
		"<", "<=", ">", ">=", "==", "!=", "&&", "||", "=", "+=", "-=", "*=", "/=", "%=", "&=", "|=", "^=", "<<=", ">>=" };
	static const std::set<std::string_view> unary { "+", "-", "!", "~", "++", "--" };
	advance();
	if (member && at(TokenKind::LParen) && lookahead().kind == TokenKind::RParen && lookahead(2).kind == TokenKind::LParen) {
		advance();
		advance();
		return "operator()";
	}
	if (kind() == TokenKind::Identifier || !(binary.count(current().text) || unary.count(current().text))) {
		throw CompileError("an operator overload is not lowered (in " + quoted + ")");
	}
	const std::string symbol(advance().text);
	if (symbol == "=" && !member) {
		throw CompileError("operator= has to be a member function (in " + quoted + ")");
	}
	// A member takes its object as the first operand, so it is unary with no parameter; a free function with one.
	size_t parameters = 0;
	if (at(TokenKind::LParen) && lookahead().kind != TokenKind::RParen) {
		parameters = 1;
		// Angle brackets are counted outside parentheses only: inside them ">>" is a shift.
		for (size_t i = 1, parentheses = 0, angles = 0; lookahead(i).kind != TokenKind::EndOfFile; ++i) {
			const TokenKind token = lookahead(i).kind;
			if (token == TokenKind::RParen && parentheses == 0) {
				break;
			}
			if (token == TokenKind::LParen || token == TokenKind::RParen) {
				parentheses += token == TokenKind::LParen ? 1 : -1;
			} else if (parentheses == 0) {
				angles += token == TokenKind::Less;
				if (token == TokenKind::Greater && angles > 0) {
					--angles;
				} else if (token == TokenKind::ShiftRight && angles > 1) {
					angles -= 2;
				}
				parameters += angles == 0 && token == TokenKind::Comma;
			}
		}
	}
	const bool isUnary = symbol != "=" && parameters == (member ? 0 : 1);
	// A postfix step is the binary form of ++ or --, with an int that only tells it from the prefix one.
	if (!isUnary && (symbol == "++" || symbol == "--")) {
		return "operator postfix" + symbol;
	}
	if (isUnary ? !unary.count(symbol) : !binary.count(symbol)) {
		throw CompileError("an operator overload is not lowered (in " + quoted + ")");
	}
	// The unary and binary forms of a symbol are different functions, as overloads of one name are not lowered
	// among members.
	return std::string("operator") + (isUnary ? " unary" : "") + symbol;
}

// A member's "this" counts as its first parameter. A free operator needs a struct operand: C++ also allows an enum,
// but sema dispatches on structs only, so an enum-only operator would silently run the builtin.
void Parser::requireOperatorSignature(const FunctionDecl& decl, const std::string& quoted, bool member) {
	const std::string unqualified = unqualifiedName(decl.name);
	const bool isUnary = unqualified.compare(0, 14, "operator unary") == 0;
	if (decl.parameters.size() != (isUnary ? 1u : 2u)) {
		throw CompileError(quoted + " is a " + (isUnary ? "unary" : "binary") + " operator and must take "
			+ (member ? (isUnary ? "no parameter" : "one parameter") : (isUnary ? "one parameter" : "two parameters")));
	}
	if (unqualified == "operator=" && std::any_of(decl.parameters.begin(), decl.parameters.end(),
		[](const Parameter& parameter) { return parameter.hasDefault; })) {
		throw CompileError("parameter of overloaded 'operator=' cannot have a default argument (in " + quoted + ")");
	}
	if (!member && std::none_of(decl.parameters.begin(), decl.parameters.end(), [](const Parameter& parameter) {
		return !parameter.type.isPointer && !parameter.type.namedType.empty();
	})) {
		throw CompileError(quoted + " takes no struct parameter; an operator overload on an enum is not lowered");
	}
	const Type& step = decl.parameters.back().type;
	if (unqualified.compare(0, 16, "operator postfix") == 0
		&& (step.scalar != ScalarKind::Int || step.vectorWidth > 1 || step.isPointer || !step.namedType.empty())) {
		throw CompileError(quoted + " is a postfix operator, whose second parameter is an int");
	}
}

Parameter Parser::parseParameter(const std::string& helperName, bool allowUnnamed) {
	Parameter param;
	const bool helper = !helperName.empty();

	skipStandardAttributes(AttributeTarget::Declaration);
	{
		const bool enclosing = _resourceArrayParameter;
		struct Restore { bool& flag; bool value; ~Restore() { flag = value; } } restore { _resourceArrayParameter, enclosing };
		_resourceArrayParameter = true;
		param.type = parseType(true);
	}
	rejectBracketsBeforeName(param.type);

	if (param.type.isStatic || param.type.isConstexpr) {
		throw CompileError(std::string("a parameter cannot be ") + (param.type.isStatic ? "static" : "constexpr"));
	}

	// "device void* p" of an entry point is lowered as its bytes.
	if (!helper && param.type.isPointer && param.type.scalar == ScalarKind::Void && param.type.namedType.empty()
		&& (param.type.addressSpace == AddressSpace::Device || param.type.addressSpace == AddressSpace::Constant)) {
		param.type.scalar = ScalarKind::UChar;
		param.isVoidPointer = true;
	}

	// "constant BufferClearParams &params" and "constant BufferClearParams
	// *params" name the same buffer and lower to the same descriptor, so a
	// reference is consumed and nothing is recorded for it.
	// "thread texture2d<float>& t" names the caller's texture, as a by-value texture parameter does: both are
	// that descriptor, so the reference is consumed. One without an address space is not valid MSL.
	// An entry point's texture or sampler parameter is taken by value only (Apple: "type 'texture2d<float> &' is
	// not valid for attribute 'texture'").
	if (at(TokenKind::Ampersand) && param.type.resource != ResourceKind::None) {
		if (helperName.empty() || param.type.addressSpace != AddressSpace::Thread || param.type.isPointer) {
			throw CompileError("a reference to " + typeName(param.type) + " is not valid; a texture or "
				"sampler parameter is taken by value" + std::string(helperName.empty() ? "" : " or by a thread reference"));
		}
		advance();
		param.type.addressSpace = AddressSpace::None;
		param.isReference = true;
	}
	param.isReference = param.isReference || match(TokenKind::Ampersand);
	// "thread const texture2d<float> t" spells out the space a by-value parameter is in anyway.
	if (helper && !param.isReference && !param.type.isPointer && param.type.resource != ResourceKind::None
		&& param.type.addressSpace == AddressSpace::Thread) {
		param.type.addressSpace = AddressSpace::None;
	}

	// "T (&a)[N]", a reference to an array, lowers to the pointer "T *a"; the length is checked at each call and
	// sizeof reads the array's.
	if (at(TokenKind::LParen) && lookahead().kind == TokenKind::Star) {
		throw CompileError("a parameter that is a pointer to an array or to a function (\"T (*a)...\") is not lowered");
	}
	const bool arrayReference = at(TokenKind::LParen) && lookahead().kind == TokenKind::Ampersand;
	if (arrayReference) {
		advance();
		advance();
	}

	// A prototype and an unused parameter may leave the name out.
	const bool unnamed = (helper || allowUnnamed)
		&& (at(TokenKind::Comma) || at(TokenKind::RParen) || (helper && at(TokenKind::Assign))
			|| (allowUnnamed && at(TokenKind::LBracket)));
	if (!unnamed && kind() != TokenKind::Identifier) {
		throw CompileError("expected a parameter name, found " + std::string(tokenKindName(kind())));
	}

	if (!unnamed) {
		param.name = std::string(advance().text);
		rejectKeywordName(param.name);
		declareLocal(param.name);
		skipStandardAttributes(AttributeTarget::Declaration, true);
	}
	Type referenced;
	if (arrayReference) {
		// An entry point's attribute stands after the name, "T (&a [[buffer(0)]])[4]": Apple refuses it after the
		// length ("'buffer' attribute cannot be applied to types").
		if (at(TokenKind::LBracket)) {
			if (helper) {
				throw CompileError("an attribute on a helper's reference to an array is not lowered");
			}
			param.attributes = parseParameterAttributes();
		}
		expect(TokenKind::RParen, "to close the name of a reference to an array");
		referenced = parseReferencedArray(param, helper);
		if (at(TokenKind::LBracket)) {
			throw CompileError("an attribute cannot follow the length of a reference to an array; write it after "
				"the name, \"T (&" + param.name + " [[buffer(n)]])[N]\"");
		}
		if (!_blocks.empty()) {
			_blocks.back().arrayReferences.insert(param.name);
		}
	}

	if (helper) {
		const std::string what = "parameter \"" + param.name + "\" of helper function \"" + helperName + "\" ";
		// An atomic cannot be copied, so a reference to one is passed as its address.
		if (param.isReference && param.type.isAtomic && !param.type.isPointer
			&& (param.type.addressSpace == AddressSpace::Device
				|| param.type.addressSpace == AddressSpace::Threadgroup)) {
			param.isReference = false;
			param.type.isPointer = true;
			param.atomicReference = true;
		}
		if (param.type.isStdArray && (param.type.isPointer || at(TokenKind::LBracket))) {
			throw CompileError(what + "is a pointer to or an array of array<T, N>, which is not lowered");
		}
		// "float p[3]", "float p[]" and "float m[3][3]" decay to a thread pointer to the
		// first element; the first length is dropped and the lengths inside it stay. So does "V p" with
		// "typedef float V[3];".
		const bool aliasArray = param.type.arrayLength && !param.type.isStdArray && !param.type.isPointer && !param.isReference;
		if (aliasArray || (at(TokenKind::LBracket) && lookahead().kind != TokenKind::LBracket)) {
			if (param.type.isPointer || param.isReference || param.type.resource != ResourceKind::None
				|| param.type.isAtomic) {
				throw CompileError(what + "is an array of pointers, references, atomics or resources, "
					"which a helper function does not take yet");
			}
			parseArrayDimensions(param.type);
			skipStandardAttributes(AttributeTarget::None, true);
			param.type.arrayLength.reset();
			param.type.isPointer = true;
			if (param.type.addressSpace == AddressSpace::None) {
				param.type.addressSpace = AddressSpace::Thread;
			}
		}
		// A pointer to the caller's local array, thread or threadgroup; the emitter checks the argument.
		const bool threadPointer = param.type.isPointer && !param.isReference
			&& (param.type.addressSpace == AddressSpace::Threadgroup
				|| (param.type.addressSpace == AddressSpace::Thread && !param.type.isAtomic))
			&& param.type.resource == ResourceKind::None;
		// A pointer to a buffer in device or constant memory; the emitter passes the
		// whole buffer the argument names.
		const bool bufferPointer = param.type.isPointer && !param.isReference
			&& param.type.resource == ResourceKind::None
			&& (param.type.addressSpace == AddressSpace::Device
				|| (param.type.addressSpace == AddressSpace::Constant && !param.type.isAtomic));
		// A vec whose length is not known yet, or is one Metal has no vector for, is checked once it is a type.
		const bool pending = param.type.widthNotDeduced() || param.type.isUnloweredVector();
		if (!pending && param.type.isPointer && !threadPointer && !bufferPointer && !isResourcePointer(param.type)) {
			throw CompileError(what + "is a pointer outside the thread, threadgroup, device and constant "
				"address spaces, to a thread or constant atomic or to a resource, which a helper function does not "
				"take yet; it takes scalar, vector, matrix and struct values, a thread or threadgroup pointer, "
				"and a device or constant pointer to a buffer");
		}
		// In device memory the callee reads the caller's layout, which a bool, a packed vector or a matrix
		// element has no stand-alone form of.
		if (param.isMemoryArrayReference() && param.type.addressSpace == AddressSpace::Device
			&& (param.type.scalar == ScalarKind::Bool || param.type.isPacked || param.type.isMatrix())) {
			throw CompileError(what + "is a device reference to an array<T, N> of bool, packed vectors or matrices, "
				"which is not lowered");
		}
		if (param.type.arrayLength && !param.type.isStdArray) {
			throw CompileError(what + "is an array, which a helper function does not take yet");
		}
		// A reference to a thread variable may spell its space out; any other
		// parameter has none to name.
		// A reference into constant memory cannot change what it names, so it is const whether or not
		// the source says so; the emitter passes it by value and checks the argument is in that space.
		const bool constantReference = param.isReference && param.type.addressSpace == AddressSpace::Constant
			&& !param.type.isAtomic;
		if (constantReference) {
			param.type.isConst = true;
		}
		// "device T &" is passed as the address of the caller's place. A bool or packed element is stored
		// differently from its value, which is not lowered.
		const bool deviceReference = param.isDeviceReference()
			&& !param.type.arrayLength;
		const bool objectDataReference = param.isReference
			&& param.type.addressSpace == AddressSpace::ObjectData
			&& !param.type.namedType.empty() && !param.type.isPointer;
		if (!pending && param.type.addressSpace != AddressSpace::None && !constantReference && !bufferPointer
			&& !deviceReference && !objectDataReference
			&& !((param.isReference || threadPointer) && param.type.addressSpace == AddressSpace::Thread)
			&& !threadPointer && !isResourcePointer(param.type) && !param.isMemoryArrayReference()) {
			throw CompileError(what + "is in the " + addressSpaceName(param.type.addressSpace)
				+ " address space, which a helper function does not take yet");
		}
		if (at(TokenKind::LBracket)) {
			checkHelperParameterAttributes(param, what);
		}
		Type declared = param.type;
		declared.isPointer = declared.isPointer && !param.atomicReference;  // sizeof is the atomic's.
		recordObjectType(param.name, arrayReference ? referenced : declared);
		if (param.isReference && !_blocks.empty()) {
			_blocks.back().references.insert(param.name);
		}
		return param;
	}

	if (param.type.isStdArray && param.type.resource == ResourceKind::None) {
		throw CompileError("parameter \"" + param.name + "\" is an array<T, N> of an entry point, which is not "
			"lowered; put the array in a struct, which a buffer holds");
	}

	// array<T, N> of textures or samplers is the one array a parameter takes, by value.
	if (param.type.resource != ResourceKind::None
		&& (param.type.isPointer || (param.type.arrayLength && !param.type.isStdArray)
			|| (param.type.isStdArray && at(TokenKind::LBracket) && lookahead().kind != TokenKind::LBracket)
			|| (param.type.addressSpace != AddressSpace::None && param.type.addressSpace != AddressSpace::Thread))) {
		throw CompileError("parameter \"" + param.name + "\" is a pointer to or an array of "
			+ typeName(param.type) + " or has an address space other than thread, which is not lowered "
			"yet; mslc takes a texture or sampler by value");
	}

	// A named "float4[4] v", also through an alias, would be bound as one element and indexed by component.
	if (!unnamed && param.type.arrayLength && param.type.resource == ResourceKind::None) {
		throw CompileError("parameter \"" + param.name + "\" of an entry point has an array type, which is not "
			"lowered; write a pointer to the element");
	}

	// "float values[]" and "float values[4]" are "float *values" (C++17 [dcl.fct]/5). The suffix and
	// "[[buffer(0)]]" both start with a bracket, so the second one has to be told apart first.
	if (at(TokenKind::LBracket) && lookahead().kind != TokenKind::LBracket) {
		advance();
		if (param.type.resource != ResourceKind::None) {
			throw CompileError("parameter \"" + param.name + "\" is an array of textures or samplers, which is "
				"not lowered");
		}
		if (param.type.isPointer || param.isReference) {
			throw CompileError("parameter \"" + param.name + "\" is an array of pointers or references, "
				"which is not lowered");
		}
		if (param.type.addressSpace == AddressSpace::None) {
			throw CompileError("pointer type must have explicit address space qualifier");
		}
		// The size is dropped with the array.
		if (!at(TokenKind::RBracket) && parseConstantIndex("an array length") <= 0) {
			throw CompileError("zero-length arrays are not permitted in C++");
		}
		expect(TokenKind::RBracket, "to close an array parameter");
		param.type.isPointer = true;
		skipStandardAttributes(AttributeTarget::None, true);
	}

	if (at(TokenKind::LBracket)) {
		param.attributes = parseParameterAttributes();
	}

	recordObjectType(param.name, arrayReference ? referenced : param.type);
	if (param.isReference && !_blocks.empty()) {
		_blocks.back().references.insert(param.name);
	}
	return param;
}
// thread and threadgroup position, index and size builtins a uint or ushort scalar or vector, and
// [[vertex_id]], [[instance_id]], [[base_vertex]] and [[base_instance]] a uint or ushort scalar by value. In a function

// QUIRK: a parameter of a function that is not an entry point may carry the attributes an entry point's
// parameter takes ([[buffer(n)]], [[texture(n)]], [[stage_in]], [[user(...)]], a builtin, ...), and they have no
// effect: the argument is what the call passes, and indices may repeat. Some must still suit the type, else it
// is an error: [[buffer(n)]] a pointer or reference to device or constant memory, [[threadgroup(n)]] one to
// threadgroup memory, [[texture(n)]] a texture, [[sampler(n)]] a sampler, [[position]] a float4, and the
// thread and threadgroup position, index and size builtins a uint or ushort scalar or vector. In a function
// template the check is made on the instance, as a substitution failure. [[flat]] and the other interpolation
// attributes apply to struct members only. The other attributes are accepted and dropped without a check of the
// type. The MSL specification does not say. Evidence: black-box observation of Apple's compiler (tier 2; metal
// 32023.883, macOS 26), which accepts the well-typed forms and reports "type ... is not valid for attribute",
// "invalid address space qualification for buffer pointee type" or a substitution failure for the others.
// Test: probes helper_parameter_attribute_*.
void Parser::checkHelperParameterAttributes(const Parameter& param, const std::string& what) {
	const size_t start = _position;
	const Type& type = param.type;
	// A type still to be deduced is checked on the instance.
	const bool dependent = isDeductionMarker(type) || (type.isTexture() && !type.namedType.empty());
	const bool place = type.isPointer || param.isReference;
	const bool resource = type.resource != ResourceKind::None;
	const bool integerBuiltinType = !type.isPointer && !type.arrayLength && !type.isMatrix() && type.namedType.empty()
		&& (type.scalar == ScalarKind::UInt || type.scalar == ScalarKind::UShort) && type.vectorWidth <= 3;
	const bool integerScalarType = integerBuiltinType && type.vectorWidth == 0 && !place && !type.isAtomic;
	std::string wrong;
	std::set<std::string> seen;
	parseAttributeList(seen, [&](const std::string& name, std::optional<uint32_t>, const std::string&) {
		if (interpolationFromName(name)) {
			throw CompileError(what + "has the attribute [[" + name + "]], which applies to a struct member only");
		}
		if (dependent || !wrong.empty()) {
			return;
		}
		const bool fits = name == "buffer" ? place && !resource
				&& (type.addressSpace == AddressSpace::Device || type.addressSpace == AddressSpace::Constant)
			: name == "threadgroup" ? place && !resource && type.addressSpace == AddressSpace::Threadgroup
			: name == "texture" ? type.isTexture() && !type.isPointer && (!type.arrayLength || type.isStdArray)
			: name == "sampler" ? type.resource == ResourceKind::Sampler && !type.isPointer
				&& (!type.arrayLength || type.isStdArray)
			: name == "position" ? !place && !resource && type.namedType.empty() && type.scalar == ScalarKind::Float
				&& type.vectorWidth == 4 && !type.isMatrix() && !type.arrayLength
			: name == "vertex_id" || name == "instance_id" || name == "base_vertex" || name == "base_instance"
				? integerScalarType
			: builtinFromName(name) && name != "front_facing" && name != "frag_coord" ? integerBuiltinType
			: true;
		if (!fits) {
			wrong = name;
		}
	});
	skipStandardAttributes(AttributeTarget::Declaration, true);
	if (!wrong.empty()) {
		_position = start;
		const std::string message = what + "has an attribute, [[" + wrong + "]], that its type " + typeName(type)
			+ " is not valid for";
		if (_inInstance) {
			throw SubstitutionFailure(message);
		}
		throw CompileError(message);
	}
}

// The "[N]..." after "(&a)": turns the parameter into the pointer it lowers to and returns the array type it names.
Type Parser::parseReferencedArray(Parameter& param, bool helper) {
	const std::string what = "parameter \"" + param.name + "\" is a reference to an array";
	Type& type = param.type;
	if (type.isPointer || param.isReference || type.resource != ResourceKind::None || type.isStdArray || type.arrayLength) {
		throw CompileError(what + " of pointers, references, textures, samplers or array<T, N>, which is not lowered");
	}
	if (type.addressSpace == AddressSpace::None) {
		throw CompileError(what + " and names no address space");
	}
	if (!helper && type.addressSpace != AddressSpace::Device && type.addressSpace != AddressSpace::Constant) {
		throw CompileError(what + " in the " + addressSpaceName(type.addressSpace) + " address space, which is "
			"lowered for an entry point's device and constant buffers only");
	}
	if (!at(TokenKind::LBracket)) {
		throw CompileError("expected '[' after a parameter \"(&" + param.name + ")\"; a reference to a function is not lowered");
	}
	// "[K]" with K still to deduce from the argument's length: only the constant's name alone deduces ([temp.deduct.type]).
	// The marker of the constant a name stands for while that constant is still to deduce, else nothing.
	const auto unbound = [&](std::string_view name) {
		for (auto block = _blocks.rbegin(); block != _blocks.rend(); ++block) {
			const auto found = block->names.find(std::string(name));
			if (found != block->names.end()) {
				return found->second.rfind("<template ", 0) == 0 && !_enumConstants.count(found->second)
					? found->second : std::string();
			}
		}
		return std::string();
	};
	std::string deduced;
	if (_signatureOnly && lookahead().kind == TokenKind::Identifier && lookahead(2).kind == TokenKind::RBracket) {
		deduced = unbound(lookahead().text);
	}
	if (_signatureOnly && deduced.empty()) {
		int depth = 0;
		for (size_t i = 0; lookahead(i).kind != TokenKind::EndOfFile; ++i) {
			const TokenKind token = lookahead(i).kind;
			if (depth == 0 && token != TokenKind::LBracket) {
				break;
			}
			depth += token == TokenKind::LBracket ? 1 : token == TokenKind::RBracket ? -1 : 0;
			if (token == TokenKind::Identifier && !unbound(lookahead(i).text).empty()) {
				throw CompileError(what + " whose length names the template parameter \""
					+ std::string(lookahead(i).text) + "\" other than alone in its only dimension, which is not lowered");
			}
		}
	}
	Type array = type;
	if (!deduced.empty()) {
		advance();
		advance();
		advance();
		param.referencedLengthParam = deduced;
		array.arrayLength = 1;
	} else if (parseArrayDimensions(array) || !array.arrayLength) {
		throw CompileError(what + " of unknown length, which is not lowered");
	} else {
		param.referencedLength = *array.arrayLength;
	}
	if (at(TokenKind::LBracket) && lookahead().kind != TokenKind::LBracket) {
		throw CompileError(what + " with a length deduced in more than one dimension, which is not lowered");
	}
	if (!array.innerArrayLengths.empty()
		&& (type.addressSpace == AddressSpace::Device || type.addressSpace == AddressSpace::Constant)) {
		throw CompileError(what + " of arrays in device or constant memory, which is not lowered; put the rows in a struct");
	}
	type.isPointer = true;
	type.innerArrayLengths = array.innerArrayLengths;
	return array;
}

ParameterAttributes Parser::parseParameterAttributes() {
	ParameterAttributes attributes;
	std::set<std::string> seen;

	std::optional<FunctionConstantIndex> constantIndex;
	const auto resourceIndex = [&](const std::string& name, std::optional<uint32_t> argument) -> ResourceIndex {
		if (constantIndex) {
			return *constantIndex;
		}
		if (!argument) {
			throw CompileError("[[" + name + "]] needs an index");
		}
		return *argument;
	};
	const auto visit = [&](const std::string& name, std::optional<uint32_t> argument, const std::string& identifier) {
		if (name == "function_constant") {
			if (identifier.empty()) {
				throw CompileError("[[function_constant]] on a parameter needs the name of a program-scope constant");
			}
			attributes.functionConstant = identifier;
			return;
		}
		if (argument && (name == "buffer" || name == "texture" || name == "sampler" || name == "threadgroup")) {
			checkAttributeIndex(name, *argument);
		}

		if (name == "buffer") {
			attributes.bufferIndex = resourceIndex(name, argument);
		} else if (name == "threadgroup") {
			if (!argument) {
				throw CompileError("[[threadgroup]] needs an index");
			}
			attributes.threadgroupIndex = argument;
		} else if (name == "texture") {
			attributes.textureIndex = resourceIndex(name, argument);
		} else if (name == "sampler") {
			attributes.samplerIndex = resourceIndex(name, argument);
		} else if (name == "depth") {
			throw CompileError("[[depth]] is not valid on an input parameter");
		} else if (name == "stencil") {
			throw CompileError("[[stencil]] is not valid on an input parameter");
		} else if (name == "sample_mask") {
			attributes.builtin = ParameterAttributes::Builtin::SampleMask;
		} else if (name == "point_coord") {
			attributes.builtin = ParameterAttributes::Builtin::PointCoord;
		} else if (name == "render_target_array_index") {
			attributes.builtin = ParameterAttributes::Builtin::RenderTargetArrayIndex;
		} else if (name == "viewport_array_index") {
			attributes.builtin = ParameterAttributes::Builtin::ViewportArrayIndex;
		} else if (name == "invariant") {
			throw CompileError("[[invariant]] is only valid on a vertex output's [[position]] field");
		} else if (name == "stage_in") {
			attributes.stageIn = true;
		} else if (name == "imageblock_data") {
			if (argument || !identifier.empty()) {
				throw CompileError("[[imageblock_data]] takes no argument");
			}
			attributes.imageblockData = true;
		} else if (name == "payload") {
			if (argument || !identifier.empty()) {
				throw CompileError("[[payload]] takes no argument");
			}
			attributes.payload = true;
		} else if (interpolationFromName(name)) {
			throw CompileError("the attribute [[" + name + "]] applies to a struct member only");
		} else if (name == "color") {
			if (!argument) {
				throw CompileError("[[color]] needs an index");
			}
			attributes.colorIndex = argument;
		} else if (name == "raster_order_group") {
			if (!argument) {
				throw CompileError("[[raster_order_group]] needs an index");
			}
			attributes.rasterOrderGroup = argument;
		} else if (name == "grid_origin" || name == "grid_size") {
			throw CompileError("[[" + name + "]] reads the region set with setStageInRegion:, which is not passed to "
				"mslc's modules yet");
		} else if (auto builtin = builtinFromName(name)) {
			attributes.builtin = builtin;
			attributes.executionWidthAlias = name == "thread_execution_width";
		} else if (isMSLBuiltinName(name)) {
			throw CompileError("builtin attribute \"" + name + "\" is recognised but not "
				"supported yet; mslc reports it rather than ignoring it");
		} else {
			throw CompileError("unsupported attribute \"" + name + "\"");
		}
	};
	do {
		parseAttributeList(seen, visit, AttributeTarget::Declaration, &constantIndex);
	} while (at(TokenKind::LBracket) && lookahead().kind == TokenKind::LBracket);

	if (!attributes.functionConstant.empty() && attributes.stageIn) {
		throw CompileError("[[function_constant]] on a [[stage_in]] parameter is not lowered yet");
	}

	return attributes;
}

FieldAttributes Parser::parseFieldAttributes() {
	FieldAttributes attributes;
	std::set<std::string> seen;

	const auto visit = [&](const std::string& name, std::optional<uint32_t> argument,
		const std::string& identifier) {
		if (name == "depth") {
			if (attributes.depthMode) {
				throw CompileError("a struct field has more than one [[depth]] attribute");
			}
			if (identifier == "any") {
				attributes.depthMode = DepthMode::Any;
			} else if (identifier == "less") {
				attributes.depthMode = DepthMode::Less;
			} else if (identifier == "greater") {
				attributes.depthMode = DepthMode::Greater;
			} else {
				throw CompileError("[[depth]] needs one of any, less or greater");
			}
		} else if (name == "sample_mask") {
			if (attributes.sampleMask) {
				throw CompileError("a struct field has more than one [[sample_mask]] attribute");
			}
			attributes.sampleMask = true;
		} else if (name == "point_size") {
			if (attributes.pointSize) {
				throw CompileError("a struct field has more than one [[point_size]] attribute");
			}
			attributes.pointSize = true;
		} else if (name == "clip_distance") {
			attributes.clipDistance = true;
		} else if (name == "render_target_array_index") {
			attributes.renderTargetArrayIndex = true;
		} else if (name == "viewport_array_index") {
			attributes.viewportArrayIndex = true;
		} else if (name == "primitive_culled") {
			attributes.primitiveCulled = true;
		} else if (name == "stencil") {
			if (attributes.stencil) {
				throw CompileError("a struct field has more than one [[stencil]] attribute");
			}
			attributes.stencil = true;
		} else if (name == "user") {
			if (identifier.empty()) {
				throw CompileError("[[user]] needs a name: [[user(name)]]");
			}
			if (attributes.userName) {
				throw CompileError("a struct field has more than one [[user]] attribute");
			}
			attributes.userName = identifier;
		} else if (name == "position") {
			attributes.position = true;
		} else if (name == "invariant") {
			attributes.invariant = true;
		} else if (name == "attribute") {
			if (!argument) {
				throw CompileError("[[attribute]] needs an index");
			}
			checkAttributeIndex(name, *argument);
			attributes.attributeIndex = argument;
		} else if (name == "buffer" || name == "texture" || name == "sampler") {
			if (!argument) {
				throw CompileError("[[" + name + "]] needs an index");
			}
			checkAttributeIndex(name, *argument);
			(name == "buffer" ? attributes.bufferIndex : name == "texture" ? attributes.textureIndex
				: attributes.samplerIndex) = argument;
		} else if (name == "id") {
			if (!argument) {
				throw CompileError("[[id]] needs an index: [[id(n)]]");
			}
			attributes.id = argument;
		} else if (name == "color") {
			if (!argument) {
				throw CompileError("[[color]] needs an index");
			}
			attributes.colorIndex = argument;
		} else if (name == "raster_order_group") {
			if (!argument) {
				throw CompileError("[[raster_order_group]] needs an index");
			}
			attributes.rasterOrderGroup = argument;
		} else if (name == "imageblock_data") {
			if (argument || !identifier.empty()) throw CompileError("[[imageblock_data]] takes no argument");
			attributes.imageblockData = true;
		} else if (name == "index") {
			if (!argument) {
				throw CompileError("[[index]] needs an index");
			}
			attributes.blendIndex = argument;
		} else if (name == "function_constant") {
			if (identifier.empty()) {
				throw CompileError("[[function_constant]] on a struct field needs the name of a program-scope constant");
			}
			attributes.functionConstant = identifier;
		} else if (const auto interpolation = interpolationFromName(name)) {
			if (attributes.interpolation != Interpolation::None) {
				throw CompileError("a struct field has more than one interpolation attribute; "
					"\"" + name + "\" follows another");
			}
			attributes.interpolation = *interpolation;
		} else if (name == "front_facing" || name == "sample_id" || name == "primitive_id"
			|| name == "point_coord" || name == "barycentric_coord") {
			if (attributes.fragmentInput) {
				throw CompileError("a struct field has more than one built-in attribute; \"" + name + "\" follows another");
			}
			attributes.fragmentInput = name == "point_coord"
				? ParameterAttributes::Builtin::PointCoord : *builtinFromName(name);
		} else if (builtinFromName(name)) {
			throw CompileError("builtin attribute \"" + name + "\" is not valid on a struct "
				"field; only [[position]], [[invariant]], [[attribute(n)]], [[color(n)]], [[depth(mode)]], [[sample_mask]], [[point_size]], [[user(name)]] and the "
				"interpolation attributes are, with [[front_facing]], [[sample_id]], [[primitive_id]] and [[point_coord]] "
				"on a fragment input");
		} else {
			throw CompileError("unsupported attribute \"" + name + "\" on a struct field");
		}
	};
	do {
		parseAttributeList(seen, visit);
	} while (at(TokenKind::LBracket) && lookahead().kind == TokenKind::LBracket);
	// A gated field crossing between stages would change their interface, which is fixed when a pipeline is
	// made here. A vertex attribute stays declared and the host feeds it; sema refuses the other uses of one.
	if (!attributes.functionConstant.empty() && !attributes.colorIndex && !attributes.sampleMask
		&& !attributes.depthMode && !attributes.attributeIndex) {
		throw CompileError("[[function_constant]] on a struct field is lowered on a [[color(n)]], [[depth(mode)]], [[sample_mask]] "
			"or vertex [[attribute(n)]] field only");
	}
	// Apple checks a blend source index where the field is declared, in a struct no stage uses too.
	if (attributes.blendIndex) {
		if (!attributes.colorIndex) {
			throw CompileError("attribute 'index' requires attribute 'color'");
		}
		if (*attributes.blendIndex > 1) {
			throw CompileError("'index' attribute parameter is out of bounds: must be between 0 and 1");
		}
		if (*attributes.blendIndex != 0 && *attributes.colorIndex != 0) {
			throw CompileError("'index(1)' attribute cannot be specified with 'color("
				+ std::to_string(*attributes.colorIndex) + ")' attribute; a non-zero blend source index "
				"is allowed only for 'color(0)'");
		}
	}

	return attributes;
}

static bool isStandardAttribute(std::string_view name) {
	return name == "maybe_unused" || name == "nodiscard" || name == "deprecated";
}

void Parser::parseAttributeList(std::set<std::string>& seen, const std::function<void(const std::string&,
	std::optional<uint32_t>, const std::string&)>& visit, AttributeTarget target,
	std::optional<FunctionConstantIndex>* constantIndex) {
	expect(TokenKind::LBracket, "to open an attribute list");
	expect(TokenKind::LBracket, "to open an attribute");

	while (!at(TokenKind::EndOfFile)) {
		if (match(TokenKind::RBracket)) {
			break;
		}
		match(TokenKind::RBracket);

		if (kind() != TokenKind::Identifier) {
			throw CompileError("expected an attribute name, found " + std::string(tokenKindName(kind())));
		}

		const std::string name(advance().text);
		if (dropStandardAttribute(name, target)) {
			if (!match(TokenKind::Comma) && !at(TokenKind::RBracket)) {
				throw CompileError("expected , or ] after the attribute [[" + name + "]]");
			}
			continue;
		}

		// [[user]], [[depth]], [[sample_mask]], [[point_size]] and the interpolation
		// attributes say more than once in their own words, where the field is parsed.
		if (!seen.insert(name).second && name != "user" && name != "depth" && name != "sample_mask"
			&& name != "point_size" && name != "stencil" && !interpolationFromName(name)) {
			throw CompileError("attribute \"" + name + "\" cannot appear more than once on a declaration");
		}

		std::optional<uint32_t> argument;
		std::string identifier;
		if (constantIndex) {
			constantIndex->reset();
		}
		if (at(TokenKind::LParen)) {
			if (name == "sample_mask") {
				throw CompileError("[[sample_mask]] takes no argument");
			}
			if (name == "point_size") {
				throw CompileError("[[point_size]] takes no argument");
			}
			if (name == "clip_distance") {
				throw CompileError("[[clip_distance]] takes no argument");
			}
			if (name == "render_target_array_index" || name == "viewport_array_index") {
				throw CompileError("[[" + name + "]] takes no argument");
			}
			if (name == "invariant") {
				throw CompileError("[[invariant]] takes no argument");
			}
			if (name == "stencil") {
				throw CompileError("[[stencil]] takes no argument");
			}
			advance();
			if (name == "host_name" || name == "user_annotation") {
				identifier = parseAttributeString(name);
			} else if (name == "required_threads_per_threadgroup") {
				for (size_t i = 0; i < _threadgroupSize.size(); ++i) {
					if (i != 0) {
						expect(TokenKind::Comma, "between the three arguments of [[required_threads_per_threadgroup]]");
					}
					_threadgroupSize[i] = static_cast<uint32_t>(parseConstantIndex("attribute \"" + name + "\"", true));
				}
				argument = _threadgroupSize[0];
			} else if (name == "max_total_threads_per_threadgroup" && _deferredMaxThreads) {
				if (!_deferredMaxThreads->empty()) {
					throw CompileError("attribute 'max_total_threads_per_threadgroup' cannot appear more than once on a declaration");
				}
				const size_t first = _position;
				for (int depth = 0; !at(TokenKind::EndOfFile) && (depth > 0 || !at(TokenKind::RParen)); advance()) {
					depth += at(TokenKind::LParen) ? 1 : at(TokenKind::RParen) ? -1 : 0;
				}
				_deferredMaxThreads->assign(_tokens.begin() + first, _tokens.begin() + _position);
				_deferredMaxThreads->emplace_back();
				argument = 1;
			} else if (name == "patch") {
				if (kind() != TokenKind::Identifier) {
					throw CompileError("attribute \"patch\" needs triangle or quad as its first argument");
				}
				identifier = std::string(advance().text);
				if (match(TokenKind::Comma)) {
					argument = static_cast<uint32_t>(parseConstantIndex("attribute \"patch\"", true));
				}
			} else if (name == "user" || name == "depth") {
				if (kind() != TokenKind::Identifier) {
					throw CompileError("attribute \"" + name + "\" needs an identifier, found "
						+ std::string(tokenKindName(kind())));
				}
				identifier = std::string(advance().text);
			} else if (name == "function_constant") {
				parseFunctionConstantArgument(argument, identifier);
			} else {
				const bool resource = name == "buffer" || name == "texture" || name == "sampler";
				const bool location = name == "color";
				std::optional<FunctionConstantIndex> fromConstant;
				if ((resource && constantIndex) || location) {
					fromConstant = parseFunctionConstantIndex(name);
				}
				if (fromConstant) {
					*constantIndex = fromConstant;
				} else {
					argument = static_cast<uint32_t>(parseConstantIndex("attribute \"" + name + "\"", true));
				}
			}
			expect(TokenKind::RParen, "to close an attribute argument");
		}

		visit(name, argument, identifier);

		// Two Metal attributes without a comma are still taken (known-issues.md).
		if (!match(TokenKind::Comma) && kind() == TokenKind::Identifier && isStandardAttribute(current().text)) {
			throw CompileError("expected , or ] ahead of the attribute [[" + std::string(current().text) + "]]");
		}
	}

	expect(TokenKind::RBracket, "to close an attribute list");
}

namespace {

// What an OpEntryPoint literal and the reflection JSON can both hold (RFC 3629: no overlong form, surrogate or
// code point past U+10FFFF).
bool isUtf8WithoutNul(std::string_view text) {
	for (size_t i = 0; i < text.size();) {
		const auto lead = static_cast<unsigned char>(text[i]);
		const size_t length = lead == 0 ? 0 : lead < 0x80 ? 1 : lead >= 0xC2 && lead <= 0xDF ? 2
			: lead >= 0xE0 && lead <= 0xEF ? 3 : lead >= 0xF0 && lead <= 0xF4 ? 4 : 0;
		if (length == 0 || length > text.size() - i) {
			return false;
		}
		for (size_t k = 1; k < length; ++k) {
			if ((static_cast<unsigned char>(text[i + k]) & 0xC0) != 0x80) {
				return false;
			}
		}
		const auto second = length > 1 ? static_cast<unsigned char>(text[i + 1]) : 0;
		if ((lead == 0xE0 && second < 0xA0) || (lead == 0xED && second > 0x9F) || (lead == 0xF0 && second < 0x90)
			|| (lead == 0xF4 && second > 0x8F)) {
			return false;
		}
		i += length;
	}
	return true;
}

}

// Adjacent literals are one string ([lex.string]). The simple escapes are read as the characters they stand for;
// a numeric one is refused, since a NUL or a stray byte would cut or corrupt the name a host looks up.
std::string Parser::parseAttributeString(const std::string& attribute) {
	if (!at(TokenKind::StringLiteral)) {
		throw CompileError("[[" + attribute + "]] needs a string literal argument");
	}
	std::string value;
	while (at(TokenKind::StringLiteral)) {
		const std::string_view raw = advance().text;
		const std::string_view inner = raw.substr(1, raw.size() - 2);
		for (size_t i = 0; i < inner.size(); ++i) {
			char c = inner[i];
			if (c == '\\') {
				const char escaped = i + 1 < inner.size() ? inner[++i] : '\0';
				if (escaped == 'n') {
					c = '\n';
				} else if (escaped == 't') {
					c = '\t';
				} else if (escaped == '"' || escaped == '\'' || escaped == '\\' || escaped == '?') {
					c = escaped;
				} else {
					throw CompileError("only the escapes \\\" \\' \\\\ \\? \\n and \\t are lowered in [[" + attribute + "]]");
				}
			}
			value += c;
		}
	}
	if (value.empty()) {
		throw CompileError("[[" + attribute + "]] cannot be empty");
	}
	if (!isUtf8WithoutNul(value)) {
		throw CompileError("[[" + attribute + "]] needs a string of UTF-8 with no NUL character");
	}
	return value;
}

// The argument of [[buffer]], [[texture]] or [[sampler]] that reads a function constant: an integer one, or
// a constant initialised as such a constant plus or minus an integer literal, over any number of steps. Nothing,
// with the position unmoved, when the argument folds or reads none. [[color]] refuses one.
std::optional<FunctionConstantIndex> Parser::parseFunctionConstantIndex(const std::string& attribute) {
	const size_t start = _position;
	ExpressionPtr expression;
	try {
		expression = parseAssignment();
	} catch (const CompileError&) {
		// parseConstantIndex parses it again and reports this with the attribute's name.
	}

	// What folds is an ordinary constant, even one with a function constant in an arm it does not take.
	const auto folds = [&] {
		try {
			evaluateConstant(*expression, false, true);
			return true;
		} catch (const CompileError&) {
			return false;
		}
	};
	if (!expression || folds() || !readsFunctionConstant(*expression)) {
		_position = start;
		return std::nullopt;
	}
	if (attribute == "color") {
		throw CompileError("[[color]] with an index from a function constant is not lowered: a Location "
			"is a literal in SPIR-V, so the index has to be fixed in the module");
	}

	if (const auto index = constantIndexOf(*expression)) {
		return index;
	}
	throw CompileError("attribute \"" + attribute + "\" reads a function constant, and mslc takes such an index "
		"only as a scalar integer function constant, or as a constant initialised as one plus or minus an integer "
		"literal");
}

// Whether an expression names a function constant or a constant computed from one, among those declared so far.
// A parameter or local of that name hides it.
bool Parser::readsFunctionConstant(const Expression& expression) const {
	if (expression.kind == ExpressionKind::Identifier) {
		if (!expression.fileScope) {
			for (const auto& block: _blocks) {
				if (block.names.count(expression.name)) {
					return false;
				}
			}
		}
		return _constantIndexes.count(expression.name) > 0;
	}
	for (const ExpressionPtr& argument: expression.arguments) {
		if (readsFunctionConstant(*argument)) {
			return true;
		}
	}
	for (const InitializerElement& element: expression.elements) {
		if (readsFunctionConstant(*element.value)) {
			return true;
		}
	}
	return (expression.left && readsFunctionConstant(*expression.left))
		|| (expression.right && readsFunctionConstant(*expression.right));
}

// The index a name gives a resource, if it is one that gives any.
std::optional<FunctionConstantIndex> Parser::constantIndexOf(const Expression& expression) const {
	if (expression.kind != ExpressionKind::Identifier || !readsFunctionConstant(expression)) {
		return std::nullopt;
	}
	return _constantIndexes.at(expression.name);
}

// Notes a file-scope constant that is, or reads, a function constant, with the index it gives a resource: a
// function constant itself, or an int or uint initialised as such a constant plus or minus an integer literal.
// Kept by name, not read from the globals, since a template instance's parser has none of them.
void Parser::recordConstantIndex(const VariableDeclaration& global) {
	const Expression* value = global.initializer.get();
	if (!global.functionConstantIndex && !(value && readsFunctionConstant(*value))) {
		return;
	}
	std::optional<FunctionConstantIndex>& index = _constantIndexes[global.name];
	const Type& type = global.type;
	int64_t low = 0, high = 0;
	if (type.vectorWidth > 1 || type.isPointer || type.arrayLength || !type.enumName.empty()
		|| type.scalar == ScalarKind::Long || type.scalar == ScalarKind::ULong
		|| !integerRange(type.scalar, low, high)) {
		return;
	}
	if (global.functionConstantIndex) {
		index = FunctionConstantIndex{ global.name, 0 };
		return;
	}
	// A computed constant is an int or a uint (declareDerivedFunctionConstant).
	if ((type.scalar != ScalarKind::Int && type.scalar != ScalarKind::UInt) || value->kind != ExpressionKind::Binary) {
		return;
	}
	const auto literal = [](const Expression& node) {
		return node.kind == ExpressionKind::IntLiteral && !node.isSizeof
			&& (node.intKind == ScalarKind::Int || node.intKind == ScalarKind::UInt);
	};
	const bool add = value->binaryOperator == BinaryOperator::Add;
	const Expression* operand = nullptr;
	int64_t step = 0;
	if (add && literal(*value->left)) {
		operand = value->right.get();
		step = static_cast<int64_t>(value->left->intValue);
	} else if ((add || value->binaryOperator == BinaryOperator::Subtract) && literal(*value->right)) {
		operand = value->left.get();
		step = static_cast<int64_t>(value->right->intValue);
		step = add ? step : -step;
	} else {
		return;
	}
	if (const auto from = constantIndexOf(*operand)) {
		index = FunctionConstantIndex{ from->constant, from->offset + step };
	}
}

// C++17 [dcl.attr]: these change nothing mslc emits, so the name and the message of deprecated are read and dropped.
bool Parser::dropStandardAttribute(const std::string& name, AttributeTarget target) {
	if (!isStandardAttribute(name)) {
		return false;
	}
	if (target == AttributeTarget::None || (name == "nodiscard" && target != AttributeTarget::FunctionOrType)) {
		throw CompileError("the attribute [[" + name + "]] does not apply here");
	}
	if (match(TokenKind::LParen)) {
		if (name != "deprecated") {
			throw CompileError("[[" + name + "]] takes no argument");
		}
		if (kind() != TokenKind::StringLiteral) {
			throw CompileError("the argument of [[deprecated]] has to be a string literal");
		}
		while (kind() == TokenKind::StringLiteral) {
			advance();
		}
		expect(TokenKind::RParen, "to close the argument of [[deprecated]]");
	}
	return true;
}

size_t Parser::attributeItems(size_t open, std::vector<std::pair<size_t, size_t>>& items) const {
	size_t i = open + 2;
	size_t first = i;
	for (int depth = 0; _tokens[i].kind != TokenKind::EndOfFile; ++i) {
		const TokenKind token = _tokens[i].kind;
		if (depth == 0 && (token == TokenKind::Comma || token == TokenKind::RBracket)) {
			if (i > first) {
				items.emplace_back(first, i);
			}
			first = i + 1;
			if (token == TokenKind::RBracket) {
				return std::min(i + 2, _tokens.size());
			}
			continue;
		}
		depth += token == TokenKind::LParen || token == TokenKind::LBracket || token == TokenKind::LBrace ? 1
			: token == TokenKind::RParen || token == TokenKind::RBracket || token == TokenKind::RBrace ? -1 : 0;
	}
	return i;
}

bool Parser::isStandardItem(const std::pair<size_t, size_t>& item) const {
	size_t end = item.first + 1;
	if (_tokens[item.first].kind != TokenKind::Identifier || !isStandardAttribute(_tokens[item.first].text)
		|| (end < item.second && _tokens[end].kind == TokenKind::ColonColon)) {
		return false;
	}
	// The name, or the name and one parenthesised argument: anything more is another attribute without its comma.
	if (end < item.second && _tokens[end].kind == TokenKind::LParen) {
		for (size_t depth = 0; end < item.second;) {
			depth += _tokens[end].kind == TokenKind::LParen;
			depth -= _tokens[end].kind == TokenKind::RParen;
			++end;
			if (depth == 0) {
				break;
			}
		}
	}
	if (end != item.second) {
		throw CompileError("expected , or ] after the attribute [[" + std::string(_tokens[item.first].text) + "]]");
	}
	return true;
}

void Parser::skipStandardAttributes(AttributeTarget target, bool leaveOthers) {
	while (at(TokenKind::LBracket) && lookahead().kind == TokenKind::LBracket) {
		std::vector<std::pair<size_t, size_t>> items;
		attributeItems(_position, items);
		for (const auto& item: items) {
			if (isStandardItem(item)) {
				continue;
			}
			if (leaveOthers) {
				return;
			}
			// The name as written, with its scope. Its arguments are not read: they may name what is not known here.
			std::string name;
			for (size_t i = item.first; i < item.second && (_tokens[i].kind == TokenKind::ColonColon
				|| (_tokens[i].kind == TokenKind::Identifier
					&& (i == item.first || _tokens[i - 1].kind == TokenKind::ColonColon))); ++i) {
				name += std::string(_tokens[i].text);
			}
			throw CompileError("the attribute \"" + name
				+ "\" cannot be written here; only [[maybe_unused]], [[nodiscard]] and [[deprecated]] are dropped");
		}
		std::set<std::string> seen;
		parseAttributeList(seen, [](const std::string&, std::optional<uint32_t>, const std::string&) {}, target);
	}
}

std::string Parser::skipDeclarationAttributes() {
	std::string name;
	for (size_t open = _position; _tokens[open].kind == TokenKind::LBracket
		&& _tokens[open + 1].kind == TokenKind::LBracket;) {
		std::vector<std::pair<size_t, size_t>> items;
		open = attributeItems(open, items);
		if (name.empty() && !items.empty()) {
			name = std::string(_tokens[items.front().first].text);
		}
	}
	skipStandardAttributes(AttributeTarget::Declaration);
	return name;
}

// The argument of [[function_constant(...)]]. On a file-scope constant it is the constant's index, a constant
// integer expression; anywhere else it names the program-scope constant that gates the declaration. Which one
// is wanted is up to the caller, so both are worked out: index gets the value of an integer constant
// expression and gate the name of a file-scope constant.
void Parser::parseFunctionConstantArgument(std::optional<uint32_t>& index, std::string& gate) {
	const size_t start = _position;
	const ExpressionPtr expression = parseAssignment();
	// The file-scope names, which the parser of a template's instance is given as well (restoreNames). A
	// parameter or local of that name hides the constant, and is not a program-scope constant.
	bool hidden = false;
	for (const auto& block: _blocks) {
		hidden = hidden || block.names.count(expression->name);
	}
	if (expression->kind == ExpressionKind::Identifier && !hidden) {
		const auto declared = _declared.find(expression->name);
		if (declared != _declared.end() && declared->second == "variable") {
			gate = expression->name;
		}
	}
	const size_t end = _position;
	_position = start;
	try {
		index = static_cast<uint32_t>(parseConstantIndex("attribute \"function_constant\"", true));
	} catch (const CompileError& error) {
		if (gate.empty()) {
			throw CompileError(std::string(error.what()) + "; on a declaration other than a file-scope constant, it "
				"names a program-scope constant");
		}
		index.reset();
	}
	_position = end;
}

FunctionDecl Parser::parseFunctionDeclaration(Stage stage) {
	FunctionDecl decl;
	decl.stage = stage;
	decl.line = line();
	decl.globalsBefore = _unit.globals.size();
	decl.order = _functionOrder++;

	decl.returnType = parseType();

	if (kind() != TokenKind::Identifier) {
		throw CompileError("expected a function name, found " + std::string(tokenKindName(kind())));
	}

	decl.name = std::string(advance().text);
	skipStandardAttributes(AttributeTarget::FunctionOrType);
	if (std::find(_namespacePath.begin(), _namespacePath.end(), kAnonymousNamespace) != _namespacePath.end()) {
		throw CompileError(std::string(stage == Stage::Kernel ? "kernel" : stage == Stage::Vertex ? "vertex" : "fragment") + " function cannot be declared in anonymous namespace");
	}
	decl.name = qualify(decl.name);
	declareName(decl.name, "function");
	const LocalScope parameters(*this);

	expect(TokenKind::LParen, "to open a parameter list");

	while (!at(TokenKind::RParen) && !at(TokenKind::EndOfFile)) {
		decl.parameters.push_back(parseParameter());
		if (!match(TokenKind::Comma)) {
			break;
		}
	}

	expect(TokenKind::RParen, "to close a parameter list");
	rejectUsingConflict(decl.name, "function", &decl);
	checkUniqueResourceSlots(decl);

	// parseCompoundStatement consumes the opening brace itself, so consuming it
	// here as well would make it look for a second one.
	_bodyOrder = decl.order;
	decl.body = parseCompoundStatement(true);

	return decl;
}

void Parser::parseEntryParameterList(std::vector<Parameter>& out, const std::string& quoted, bool allowUnnamed) {
	if (atKeyword("void") && lookahead().kind == TokenKind::RParen) { advance(); }
	while (!at(TokenKind::RParen) && !at(TokenKind::EndOfFile)) {
		out.push_back(parseParameter(std::string(), allowUnnamed));
		if (at(TokenKind::Assign)) {
			throw CompileError("a default argument is not lowered yet (parameter \"" + out.back().name + "\" of " + quoted + ")");
		}
		if (!match(TokenKind::Comma)) { break; }
	}
	expect(TokenKind::RParen, "to close a parameter list");
}


bool fitsNonTypeTemplateConstant(ScalarKind kind, int64_t value) {
	if (kind == ScalarKind::Bool) { return value == 0 || value == 1; }
	int64_t low = 0, high = 0;
	return integerRange(kind, low, high) && value >= low && value <= high;
}

namespace {

bool sameFullType(Type lhs, Type rhs, bool checkTopConst) {
	if (!checkTopConst && !lhs.isPointer) { lhs.isConst = false; }
	if (!checkTopConst && !rhs.isPointer) { rhs.isConst = false; }
	return sameType(lhs, rhs) && lhs.isPointer == rhs.isPointer && lhs.addressSpace == rhs.addressSpace
		&& lhs.resource == rhs.resource && lhs.textureAccess == rhs.textureAccess
		&& lhs.isDepth == rhs.isDepth && lhs.isMultisampled == rhs.isMultisampled;
}

auto parameterAttributeKey(const ParameterAttributes& a) {
	return std::tie(a.bufferIndex, a.threadgroupIndex, a.textureIndex, a.samplerIndex, a.builtin, a.stageIn, a.colorIndex, a.functionConstant);
}

}

void checkUniqueResourceSlots(const FunctionDecl& decl) {
	// Two parameters of one kind cannot take the same slot, unless every one of them but one is gated by
	// [[function_constant]]. Apple's compiler accepts such a slot, as when a function takes its source as a
	// texture2d or a texture2d_array at texture(0) and a function constant picks one (metal 32023.883, macOS 26);
	// each such parameter has a binding of its own here.
	std::set<std::pair<std::string, ResourceIndex>> slots;
	for (const Parameter& parameter: decl.parameters) {
		if (!parameter.attributes.functionConstant.empty()) {
			continue;
		}
		const std::pair<const char*, std::optional<ResourceIndex>> taken[] = {
			{ "buffer", parameter.attributes.bufferIndex },
			{ "texture", parameter.attributes.textureIndex },
			{ "sampler", parameter.attributes.samplerIndex },
		};
		for (const auto& [kindName, index]: taken) {
			if (!index) {
				continue;
			}
			if (const auto* fixed = std::get_if<uint32_t>(&*index)) {
				// An array of textures or samplers takes one index for each element. Past 128 none is valid.
				const uint32_t length = parameter.type.resource == ResourceKind::None
					? 1u : std::min(parameter.type.arrayLength.value_or(1), 128u);
				for (uint32_t element = 0; element < length; ++element) {
					if (!slots.emplace(kindName, *fixed + element).second) {
						throw CompileError("the " + std::string(kindName) + " index " + std::to_string(*fixed + element)
							+ " is used by more than one parameter of \"" + decl.name + "\"");
					}
				}
			} else if (!slots.emplace(kindName, *index).second) {
				const auto& from = std::get<FunctionConstantIndex>(*index);
				const std::string spelled = from.constant + (from.offset > 0 ? " + " + std::to_string(from.offset)
					: from.offset < 0 ? " - " + std::to_string(-from.offset) : "");
				throw CompileError("the " + std::string(kindName) + " index " + spelled
					+ " is used by more than one parameter of \"" + decl.name + "\"");
			}
		}
	}
}

bool Parser::deduceEntryArguments(const FunctionTemplate& tmpl, const FunctionDecl& pattern,
	size_t given, const std::vector<Parameter>& gotParams, std::vector<TemplateArgument>& arguments) const {
	if (pattern.parameters.size() != gotParams.size()) { return false; }
	std::vector<bool> known(arguments.size(), false);
	std::fill_n(known.begin(), given, true);
	const auto matchType = [&](const auto& self, const Type& patType, const Type& gotType, bool ptrOrRef, bool inInst) -> bool {
		if (pattern.dependentInstances.count(patType.namedType)) {
			if ((ptrOrRef && patType.isConst != gotType.isConst) || (inInst && (gotType.isPointer || gotType.arrayLength))) { return false; }
			const DependentInstance& expected = pattern.dependentInstances.at(patType.namedType);
			const StructDecl* made = gotType.namedType.empty() ? nullptr : _unit.findStruct(gotType.namedType);
			if (!made || made->classTemplate != expected.classTemplate || made->classArguments.size() != expected.arguments.size()) { return false; }
			for (size_t k = 0; k < expected.arguments.size(); ++k) {
				const TemplateArgument& want = expected.arguments[k], &got = made->classArguments[k];
				if (want.unbound) {
					throw DependentClassInstance("an instance of the class template \"" + expected.classTemplate
						+ "\" that depends on a constant template parameter of an entry-point template is not lowered yet");
				}
				if (want.isType != got.isType || (!want.isType && want.value != got.value)
					|| (want.isType && !self(self, want.type, got.type, true, true))) { return false; }
			}
			return true;
		}
		if (patType.hasSizeParam()) {
			return false;
		}
		size_t idx = tmpl.parameters.size();
		for (size_t j = given; j < tmpl.parameters.size(); ++j) {
			if (tmpl.parameters[j].isType && !tmpl.parameters[j].name.empty() && patType.namedType == "<" + tmpl.parameters[j].name + ">") { idx = j; break; }
		}
		if (idx == tmpl.parameters.size()) { return !inInst || sameFullType(patType, gotType, true); }
		if (patType.isConst && !gotType.isConst && ptrOrRef) { return false; }
		if (gotType.resource != ResourceKind::None || !gotType.enumName.empty() || gotType.isVolatile || gotType.isAtomic) { return false; }
		Type bound = gotType;
		bound.isPointer = bound.isStdArray = bound.isPatchControlPoint = false;
		bound.addressSpace = AddressSpace::None;
		bound.arrayLength.reset();
		bound.innerArrayLengths.clear();
		if (patType.isConst || !ptrOrRef) { bound.isConst = false; }
		// "coherent device T *" takes the qualifier itself; T by value drops it.
		if (patType.coherent && !gotType.coherent) { return false; }
		if (patType.coherent || !ptrOrRef) { bound.coherent = false; }
		if (known[idx]) { return sameFullType(arguments[idx].type, bound, true); }
		known[idx] = true;
		arguments[idx] = TemplateArgument { true, bound, 0, false };
		return true;
	};
	for (size_t i = 0; i < pattern.parameters.size(); ++i) {
		const Parameter& pat = pattern.parameters[i], &got = gotParams[i];
		const bool patPtr = pat.type.isPointer || pat.type.arrayLength.has_value(), gotPtr = got.type.isPointer || got.type.arrayLength.has_value();
		if (pat.isReference != got.isReference || patPtr != gotPtr
			|| ((patPtr || pat.isReference) && pat.type.addressSpace != got.type.addressSpace)
			|| !matchType(matchType, pat.type, got.type, patPtr || pat.isReference, false)) { return false; }
	}
	for (size_t j = given; j < tmpl.parameters.size(); ++j) {
		if (tmpl.parameters[j].isType && !known[j]) {
			if (!tmpl.parameters[j].hasDefault) { return false; }
			try { arguments[j] = templateDefault(tmpl, j, arguments); } catch (const SubstitutionFailure&) { return false; }
		} else if (!tmpl.parameters[j].isType && arguments[j].unbound) { return false; }
	}
	return true;
}

// The attribute's argument with the template's parameters bound, read as a further parameter's default would be.
void Parser::checkMaxThreads(const FunctionTemplate& tmpl, const std::vector<TemplateArgument>& arguments) const {
	FunctionTemplate extended = tmpl;
	TemplateParameter size;
	size.isType = false;
	size.hasDefault = true;
	size.defaultTokens = tmpl.maxThreads;
	extended.parameters.push_back(std::move(size));
	const std::string what = "max_total_threads_per_threadgroup of the entry-point template \"" + tmpl.name + "\"";
	int64_t value = 0;
	try {
		value = templateDefault(extended, tmpl.parameters.size(), arguments).value;
	} catch (const CompileError& error) {
		throw CompileError(what + " needs a constant integer argument (" + error.what() + ")");
	}
	if (value < 1 || value > UINT32_MAX) {
		throw CompileError("invalid value for " + what + ": " + std::to_string(value));
	}
}

void Parser::resolveEntryInstantiations() {
	for (auto& [name, typedefinition]: _functionTypedefs) {
		functionTypedefSignature(typedefinition);
	}
	for (PendingEntryInstantiation& pending: _pendingEntryInstantiations) {
		if (!pending.functionTypedef.empty()) {
			const FunctionDecl& signature = functionTypedefSignature(_functionTypedefs.at(pending.functionTypedef));
			pending.returnType = signature.returnType;
			pending.parameters = signature.parameters;
		}
		FunctionDecl pendingSig { pending.stage, pending.returnType, {}, pending.parameters, nullptr, pending.line };
		const FunctionTemplate* chosen = nullptr;
		std::vector<TemplateArgument> chosenArgs;
		bool sawProtoMatch = false, sawStageMismatch = false;
		for (const FunctionTemplate& tmpl: _unit.entryTemplates) {
			if (!pending.candidateNames.count(tmpl.name)) { continue; }
			if (tmpl.stage != pending.stage) { sawStageMismatch = true; continue; }
			if (pending.explicitArgs.size() > tmpl.parameters.size()) { continue; }
			std::vector<TemplateArgument> arguments(tmpl.parameters.size());
			bool argsFit = true;
			for (size_t i = 0; i < tmpl.parameters.size() && argsFit; ++i) {
				const TemplateParameter& p = tmpl.parameters[i];
				if (i < pending.explicitArgs.size()) {
					arguments[i] = pending.explicitArgs[i];
					argsFit = arguments[i].isType == p.isType && (p.isType || fitsNonTypeTemplateConstant(p.kind, arguments[i].value));
				} else if (p.isType) { arguments[i].type.namedType = "<" + p.name + ">"; }
				else if (p.hasDefault) {
					try { arguments[i] = templateDefault(tmpl, i, arguments); argsFit = fitsNonTypeTemplateConstant(p.kind, arguments[i].value); }
					catch (const SubstitutionFailure&) { argsFit = false; }
				} else { arguments[i] = { false, {}, 0, true }; }
			}
			if (!argsFit) { continue; }
			try {
				FunctionDecl pattern = instantiateTemplate(tmpl, arguments, false, _unit);
				if (!deduceEntryArguments(tmpl, pattern, pending.explicitArgs.size(), pending.parameters, arguments)) { continue; }
				const FunctionDecl finalSig = pending.explicitArgs.size() == tmpl.parameters.size()
					? std::move(pattern) : instantiateTemplate(tmpl, arguments, false, _unit);
				if (!sameFullType(finalSig.returnType, pendingSig.returnType, false) || !sameParameterTypes(finalSig, pendingSig)) { continue; }
			} catch (const SubstitutionFailure&) { continue; }
			if (!tmpl.hasBody) { sawProtoMatch = true; continue; }
			if (chosen) { throw CompileError("explicit instantiation of \"" + pending.spelled + "\" at line " + std::to_string(pending.line) + " is ambiguous"); }
			chosen = &tmpl;
			chosenArgs = std::move(arguments);
		}
		if (!chosen) {
			const std::string at = " at line " + std::to_string(pending.line);
			throw CompileError(sawProtoMatch
				? "the entry-point template \"" + pending.spelled + "\" (instantiated" + at + ") is declared and never defined"
				: "explicit instantiation of \"" + pending.spelled + "\"" + at
					+ (sawStageMismatch ? " does not match the entry-point template's stage" : " does not match any entry-point template"));
		}
		if (!chosen->maxThreads.empty()) {
			checkMaxThreads(*chosen, chosenArgs);
		}
		FunctionDecl instantiated = instantiateTemplate(*chosen, chosenArgs, true, _unit,
			" of entry " + std::to_string(pending.slotIndex));
		if (instantiated.lambdas) {
			for (StructDecl& closure: instantiated.lambdas->structs) {
				_unit.structs.push_back(std::move(closure));
			}
			for (FunctionDecl& call: instantiated.lambdas->helpers) {
				_unit.helpers.push_back(std::move(call));
			}
			for (FunctionTemplate& call: instantiated.lambdas->templates) {
				_unit.templates.push_back(std::move(call));
			}
			instantiated.lambdas.reset();
		}
		for (size_t i = 0; i < pending.parameters.size(); ++i) {
			const auto givenKey = parameterAttributeKey(pending.parameters[i].attributes);
			if (givenKey != parameterAttributeKey(ParameterAttributes{})
				&& givenKey != parameterAttributeKey(instantiated.parameters[i].attributes)) {
				throw CompileError("parameter attributes in explicit instantiation of \"" + pending.spelled
					+ "\" at line " + std::to_string(pending.line) + " do not match the entry-point template");
			}
		}
		// MSL 5.1.11: without a host_name a specialization has the template's name, so only one can.
		instantiated.name = pending.hostName.value_or(chosen->name);
		// MSL 5.1.12: an instantiation inherits the template's annotation unless it has its own.
		instantiated.userAnnotation = pending.userAnnotation ? pending.userAnnotation : chosen->userAnnotation;
		_unit.functions[pending.slotIndex] = std::move(instantiated);
	}
}

Parser::NestingScope::NestingScope(Parser& parser): _parser(parser) {
	if (++_parser._nesting > kMaxNestingDepth) {
		throw CompileError("statements and expressions are nested more than "
			+ std::to_string(kMaxNestingDepth) + " deep");
	}
}

void Parser::measure(Expression& expression) const {
	uint32_t tallest = 0;
	const auto consider = [&tallest](const ExpressionPtr& child) {
		if (child) {
			tallest = std::max(tallest, child->height);
		}
	};
	consider(expression.left);
	consider(expression.right);
	for (const ExpressionPtr& argument: expression.arguments) {
		consider(argument);
	}
	for (const InitializerElement& element: expression.elements) {
		consider(element.value);
	}

	expression.height = tallest + 1;
	if (expression.height > kMaxExpressionHeight) {
		throw CompileError("an expression is more than " + std::to_string(kMaxExpressionHeight)
			+ " operators deep");
	}
}

} // namespace mslc
