#include "sema/emitter.h"

#include <functional>

namespace mslc {

bool isAtomicFunction(const std::string& name) {
	static const char* const names[] = {
		"atomic_fetch_add_explicit", "atomic_fetch_sub_explicit", "atomic_fetch_min_explicit",
		"atomic_fetch_max_explicit", "atomic_fetch_and_explicit", "atomic_fetch_or_explicit",
		"atomic_fetch_xor_explicit", "atomic_exchange_explicit", "atomic_load_explicit",
		"atomic_store_explicit", "atomic_compare_exchange_weak_explicit",
		"atomic_compare_exchange_strong_explicit",
	};
	return std::find(std::begin(names), std::end(names), name) != std::end(names);
}

// &s.n, &p->n, &p[i].n and &s.a[j]: an atomic_uint, atomic_int or atomic_bool member of a struct (or an element of
// an array member), reached through a buffer or a threadgroup struct. The member is a plain uint or int in the laid-out
// struct, so its address is the access chain to it.
Id Emitter::atomicMemberAddress(const Expression& element, const std::string& function, ScalarKind& held) {
	const std::optional<Type> type = placeType(element);
	if (type && type->isAtomic && type->scalar == ScalarKind::Float) {
		throw CompileError(function + " takes an atomic_float in a device buffer, not as a member of a struct; "
			"mslc does not lower that yet");
	}
	if (!type || !type->isAtomic || type->isPointer || type->arrayLength) {
		throw CompileError(function + " takes &s.member of an atomic_uint or atomic_int member of a struct, "
			"and this place is not one");
	}
	if (inConstantSpace(element)) {
		throw CompileError(function + " takes a device atomic, and this member is in the constant address space");
	}
	const Expression& root = storeRoot(element);
	// The root is a variable, or a pointer member whose pointee holds the atomic (&s.p->n).
	const Binding* binding = root.kind == ExpressionKind::Identifier ? findBinding(root)
		: isBufferPointerMember(root) ? pointerRoot(root) : nullptr;
	if (!binding) {
		throw CompileError(function + " takes the address of an atomic member of a buffer or a threadgroup struct, "
			"and this one is not");
	}
	if (binding->readOnly && function != "atomic_load_explicit") {
		throw CompileError(function + " changes the atomic, and \"" + (root.name.empty() ? root.memberName : root.name)
			+ "\" is const; only atomic_load_explicit reads it");
	}
	const bool inBuffer = binding->bufferPointeeType != InvalidId;
	if (!inBuffer && binding->storageClass != spirv::StorageClass::Workgroup
		&& binding->storageClass != spirv::StorageClass::PhysicalStorageBuffer) {
		throw CompileError(function + " takes a device or threadgroup atomic, and \"" + root.name
			+ "\" is in the function's own storage");
	}
	held = type->scalar;
	Id fieldType = InvalidId;
	return element.kind == ExpressionKind::Member ? emitMemberAddress(element, fieldType) : emitIndex(element, true);
}

// "(device atomic_uint *)&s.n": a cast of plain memory to an atomic pointer, as an atomic function's pointer
// argument. The operand's own address is the atomic's; its memory has to hold a 32-bit scalar.
Id Emitter::atomicCastAddress(const Expression& cast, const std::string& function, ScalarKind& held) {
	const Type& target = *cast.constructType;
	if (target.scalar != ScalarKind::UInt && target.scalar != ScalarKind::Int && target.scalar != ScalarKind::Float) {
		throw CompileError(function + " does not take a cast to " + typeName(target));
	}
	if (target.addressSpace == AddressSpace::Constant) {
		throw CompileError(function + " takes a device or threadgroup atomic, not one in the constant address space");
	}
	if (target.isConst && function != "atomic_load_explicit") {
		throw CompileError(function + " changes the atomic, and the cast makes it const; only "
			"atomic_load_explicit reads it");
	}
	const bool threadgroup = target.addressSpace == AddressSpace::Threadgroup;
	if (threadgroup && target.scalar == ScalarKind::Float) {
		// Threadgroup atomic_float operations run on uint bits, and Workgroup storage has no pointer reinterpretation.
		throw CompileError(function + " takes a cast of a threadgroup uint or int place to an atomic pointer, not "
			+ typeName(target));
	}
	const Expression& operand = *cast.arguments[0];

	Id address = InvalidId;
	if (operand.kind == ExpressionKind::Unary && operand.unaryOperator == UnaryOperator::AddressOf) {
		const Expression& place = *operand.left;
		if (inConstantSpace(place)) {
			throw CompileError("a cast from a pointer in the constant address space to one in the "
				+ std::string(addressSpaceName(target.addressSpace)) + " one converts between mismatching address "
				"spaces, which Metal rejects");
		}
		address = emitPlaceAddress(place);
	} else if (!threadgroup && pointerForm(operand)) {
		const Binding& from = *pointerRoot(operand);
		if (from.pointeeMsl.addressSpace != AddressSpace::Device) {
			throw CompileError("a cast from a pointer in the " + std::string(addressSpaceName(from.pointeeMsl.addressSpace))
				+ " address space to one in the device one converts between mismatching address spaces, which Metal "
				"rejects");
		}
		Parameter source;
		source.type = from.pointeeMsl;
		source.type.isPointer = true;
		source.type.isConst = true;
		source.name = "cast operand";
		address = bufferPointerArgument(operand, source, "the operand of a pointer cast");
	} else {
		throw CompileError(function + " takes a cast of &place or of a pointer into a buffer to an atomic pointer; "
			"this operand is not one");
	}

	const auto storage = _types.storageClassOf(_builder.typeOf(address));
	const auto wanted = threadgroup ? spirv::StorageClass::Workgroup : spirv::StorageClass::PhysicalStorageBuffer;
	const std::optional<ScalarKind> stored = _types.scalarKindOf(valueTypeAt(address));
	if (!storage || *storage != wanted) {
		throw CompileError("the operand of a cast to " + typeName(target) + " is not in the "
			+ addressSpaceName(target.addressSpace) + " address space");
	}
	if (!stored || (*stored != ScalarKind::UInt && *stored != ScalarKind::Int && *stored != ScalarKind::Float)) {
		throw CompileError(function + " takes a cast of a uint, int or float place to an atomic pointer");
	}
	held = target.scalar;
	if (*stored == target.scalar) {
		return address;
	}
	// A variable in Workgroup storage has no reinterpretation.
	if (threadgroup) {
		throw CompileError(function + " takes a cast of a threadgroup place of the atomic's own type only");
	}
	// Through the integer address: NVIDIA's compiler crashes on an OpBitcast between these two pointer types.
	const Id integer = _builder.emitTyped(spirv::OpConvertPtrToU, _types.scalar(ScalarKind::ULong), { address });
	return _builder.emitTyped(spirv::OpConvertUToPtr,
		_types.pointer(wanted, _types.scalar(target.scalar)), { integer });
}

Id Emitter::atomicAddress(const Expression& given, const std::string& function, ScalarKind& held) {
	if (given.kind == ExpressionKind::Identifier) {
		if (const Binding* named = findBinding(given); named && named->atomicReference) {
			throw CompileError(function + " takes the address of the atomic reference \"" + given.name
				+ "\", as &" + given.name);
		}
	}
	const Expression& argument = withoutReference(given);
	const auto isAtomicCast = [](const Expression& e) {
		return e.kind == ExpressionKind::Construct && e.isPointerCast && e.constructType->isAtomic;
	};
	if (isAtomicCast(argument)) {
		return atomicCastAddress(argument, function, held);
	}
	// &((device atomic_int*)p)[i], (device atomic_int*)p + i + j and i + the cast: steps of atomics from the cast.
	std::vector<std::pair<const Expression*, bool>> steps;
	const Expression* cast = &argument;
	if (argument.kind == ExpressionKind::Unary && argument.unaryOperator == UnaryOperator::AddressOf
		&& argument.left->kind == ExpressionKind::Index && argument.left->arguments.size() == 1) {
		steps.emplace_back(argument.left->arguments[0].get(), false);
		cast = argument.left->left.get();
	}
	while (cast->kind == ExpressionKind::Binary && (cast->binaryOperator == BinaryOperator::Add
			|| cast->binaryOperator == BinaryOperator::Subtract)) {
		const bool subtract = cast->binaryOperator == BinaryOperator::Subtract;
		const std::function<bool(const Expression&)> holds = [&](const Expression& e) {
			return isAtomicCast(e) || (e.kind == ExpressionKind::Binary && (e.binaryOperator == BinaryOperator::Add
					|| e.binaryOperator == BinaryOperator::Subtract) && (holds(*e.left) || holds(*e.right)));
		};
		if (holds(*cast->left)) {
			steps.emplace_back(cast->right.get(), subtract);
			cast = cast->left.get();
		} else if (!subtract && holds(*cast->right)) {
			steps.emplace_back(cast->left.get(), false);
			cast = cast->right.get();
		} else {
			break;
		}
	}
	if (cast != &argument && isAtomicCast(*cast)) {
		if (cast->constructType->addressSpace == AddressSpace::Threadgroup) {
			throw CompileError(function + " takes a step from a cast to a device atomic pointer only");
		}
		const Id address = atomicCastAddress(*cast, function, held);
		const Id longType = _types.scalar(ScalarKind::Long);
		const Id ulongType = _types.scalar(ScalarKind::ULong);
		Id integer = _builder.emitTyped(spirv::OpConvertPtrToU, ulongType, { address });
		// The innermost step is written first.
		for (auto it = steps.rbegin(); it != steps.rend(); ++it) {
			const Id value = emitExpression(*it->first);
			const auto kind = _types.scalarKindOf(_builder.typeOf(value));
			if (!kind || *kind == ScalarKind::Float || *kind == ScalarKind::Half || *kind == ScalarKind::Bool) {
				throw CompileError(function + " takes an integer step from an atomic pointer");
			}
			const Id bytes = _builder.emitTyped(spirv::OpIMul, longType, { convertImplicit(value, longType),
				convertImplicit(constantU32(4), longType) });
			integer = _builder.emitTyped(it->second ? spirv::OpISub : spirv::OpIAdd, ulongType, { integer, bytes });
		}
		return _builder.emitTyped(spirv::OpConvertUToPtr, _builder.typeOf(address), { integer });
	}
	// A device atomic pointer that is a value: a pointer parameter or local, one element of it, or a step from a
	// buffer. It is the address itself.
	if (pointerForm(argument)) {
		const Binding* root = pointerRoot(argument);
		if (root && root->pointeeMsl.isAtomic && (root->elementPointer
				|| argument.kind == ExpressionKind::Binary || argument.kind == ExpressionKind::Conditional)) {
			if (root->pointeeMsl.addressSpace == AddressSpace::Constant) {
				throw CompileError(function + " takes a device atomic, and this pointer is in the constant "
					"address space");
			}
			if (root->readOnly && function != "atomic_load_explicit") {
				throw CompileError(function + " changes the atomic, and this pointer is to const; only "
					"atomic_load_explicit reads it");
			}
			Parameter target;
			target.type = root->pointeeMsl;
			target.type.isPointer = true;
			target.type.isConst = root->readOnly;
			target.name = function;
			held = root->pointeeMsl.scalar;
			return bufferPointerArgument(argument, target, "the pointer given to " + function);
		}
	}
	// A threadgroup pointer: to a whole atomic variable, or an array and an element offset.
	if (const Binding* pointed = arrayPointerBinding(argument); pointed && pointed->pointeeMsl.isAtomic
		&& (!pointed->pointerBase.empty() || argument.kind == ExpressionKind::Binary
			|| argument.kind == ExpressionKind::Conditional)) {
		const auto value = arrayPointerValue(argument, true);
		if (!value) {
			throw CompileError(function + " takes a threadgroup atomic pointer mslc does not lower");
		}
		const Binding& base = _bindings.at(value->base);
		if (value->readOnly && function != "atomic_load_explicit") {
			throw CompileError(function + " changes the atomic, and this pointer is to const; only "
				"atomic_load_explicit reads it");
		}
		held = base.pointeeMsl.scalar;
		if (!value->offset) {
			return base.id;
		}
		const Id offset = convertImplicit(emitExpression(*value->offset), _types.scalar(ScalarKind::Int));
		return _builder.emitTyped(spirv::OpAccessChain,
			_types.pointer(spirv::StorageClass::Workgroup, _types.arrayElement(base.pointeeType)),
			{ base.id, offset });
	}
	const Expression* pointer = &argument;
	const Expression* index = nullptr;
	bool addressOfLocal = false;
	if (argument.kind == ExpressionKind::Unary && argument.unaryOperator == UnaryOperator::AddressOf) {
		const Expression& element = *argument.left;
		if (element.kind == ExpressionKind::Identifier) {
			pointer = &element;
			addressOfLocal = true;
		} else if (element.kind == ExpressionKind::Index && !element.isDereference
			&& element.left->kind == ExpressionKind::Identifier && element.arguments.size() == 1) {
			pointer = element.left.get();
			index = element.arguments[0].get();
		} else if (element.kind == ExpressionKind::Member
			|| (element.kind == ExpressionKind::Index && !element.isDereference
				&& element.left->kind != ExpressionKind::Identifier)) {
			return atomicMemberAddress(element, function, held);
		} else {
			throw CompileError(function + " takes &local for a threadgroup atomic, &counters[i] for an atomic buffer, "
				"or &s.member for an atomic member of a struct");
		}
	}

	if (pointer->kind != ExpressionKind::Identifier) {
		throw CompileError(function + " takes &local for a scalar threadgroup atomic, an atomic buffer "
			"pointer, or the address of one of its elements");
	}
	const Binding* found = findBinding(*pointer);
	// "&x" of a "device atomic_uint &x" parameter is the address it was passed.
	if (found && addressOfLocal && found->pointeeMsl.isAtomic && found->isAddress
		&& found->storageClass == spirv::StorageClass::PhysicalStorageBuffer) {
		if (found->readOnly && function != "atomic_load_explicit") {
			throw CompileError(function + " changes the atomic, and \"" + pointer->name
				+ "\" is a const reference; only atomic_load_explicit reads it");
		}
		held = found->pointeeMsl.scalar;
		return found->id;
	}
	if (!found || !found->pointeeMsl.isAtomic
		|| (!found->isBuffer && found->storageClass != spirv::StorageClass::Workgroup)) {
		throw CompileError(function + " takes a device atomic_uint or atomic_int pointer, or &local for a "
			"scalar threadgroup atomic, and \""
			+ pointer->name + "\" is not one");
	}

	const Binding& binding = *found;
	// A kernel's threadgroup(n) argument is a Workgroup array of atomics: the pointer itself or
	// &p[i] names an element.
	const bool threadgroupArray = binding.storageClass == spirv::StorageClass::Workgroup
		&& binding.pointeeMsl.arrayLength;
	if (threadgroupArray) {
		if (addressOfLocal) {
			throw CompileError(function + " takes the threadgroup atomic pointer \"" + pointer->name
				+ "\" itself, or &" + pointer->name + "[i]");
		}
		if (binding.readOnly && function != "atomic_load_explicit") {
			throw CompileError(function + " changes the atomic, and \"" + pointer->name
				+ "\" points at a const one; Apple has no overload that takes it");
		}
		held = binding.pointeeMsl.scalar;
		return _builder.emitTyped(spirv::OpAccessChain,
			_types.pointer(spirv::StorageClass::Workgroup, _types.arrayElement(binding.pointeeType)),
			{ binding.id, index ? stepIndex(*index, "threadgroup element") : constantU32(0) });
	}
	if (binding.storageClass == spirv::StorageClass::Workgroup && (!addressOfLocal || index)) {
		throw CompileError(function + " takes the address of a scalar threadgroup atomic, as &" + pointer->name);
	}
	if (binding.isBuffer && addressOfLocal) {
		throw CompileError(function + " takes the address of an element of an atomic buffer, as &counters[i]");
	}
	if (binding.pointeeMsl.addressSpace == AddressSpace::Constant) {
		throw CompileError(function + " takes a device atomic, and \"" + pointer->name
			+ "\" points into the constant address space");
	}
	if (binding.readOnly && function != "atomic_load_explicit") {
		throw CompileError(function + " changes the atomic, and \"" + pointer->name
			+ "\" points at a constant or const one; only atomic_load_explicit reads it");
	}
	held = binding.pointeeMsl.scalar;
	if (binding.storageClass == spirv::StorageClass::Workgroup) {
		return binding.id;
	}
	const Id indexId = index ? stepIndex(*index, "buffer element") : constantU32(0);
	return _builder.emitTyped(spirv::OpAccessChain,
		_types.pointer(spirv::StorageClass::PhysicalStorageBuffer, binding.pointeeType),
		{ bufferBase(binding), constantU32(0), indexId });
}

// The function a call of metal::fast::name or metal::precise::name is: "name", when the library declares
// it in those scopes (MathBuiltin::inFastPrecise, and select), or else nothing. Black-box: a call of each
// in each scope, xcrun metal, macOS 26: dot, mix, step, smoothstep, sign, cross, reflect, refract and the
// derivatives are not members.
static std::string floatVariantFunction(const std::string& name) {
	for (const std::string_view scope : { std::string_view("metal::fast::"), std::string_view("metal::precise::") }) {
		if (name.compare(0, scope.size(), scope) == 0) {
			const std::string function = name.substr(scope.size());
			const MathBuiltin* builtin = findMathBuiltin(function);
			if (function == "select" || (builtin && builtin->inFastPrecise)) {
				return function;
			}
		}
	}
	return std::string();
}

std::string builtinCalleeName(const std::string& name) {
	constexpr std::string_view prefix = "metal::";
	if (name.compare(0, prefix.size(), prefix) == 0
		&& name.find("::", prefix.size()) == std::string::npos) {
		return name.substr(prefix.size());
	}
	// The library's fast and precise variants of a function lower as the function itself, on float
	// operands (see emitCall). Implementation limit: SPIR-V's extended instructions carry Vulkan's
	// precision, which neither variant's bound in the MSL specification is promised to match.
	if (std::string function = floatVariantFunction(name); !function.empty()) {
		return function;
	}
	return name;
}

// The bare enumerator an argument names, under any of the spellings Apple takes: bare, qualified
// by metal::, and by its enum (memory_order::memory_order_seq_cst). Empty for anything else.
static std::string enumeratorOf(const Expression& argument, const std::string& enumName) {
	if (argument.kind != ExpressionKind::Identifier) {
		return std::string();
	}
	std::string name = argument.name;
	for (const std::string& prefix: { std::string("metal::"), enumName + "::" }) {
		if (name.rfind(prefix, 0) == 0) {
			name = name.substr(prefix.size());
		}
	}
	return name;
}

// The memory order an argument names, as the SPIR-V semantics bits of its ordering. Only an enumerator of
// metal::memory_order under one of its qualified spellings is one (a file-scope constant of the same name
// shadows it, and Apple then rejects the call). A cast to memory_order, such as (memory_order)0, is not.
static constexpr uint32_t kRelaxed = 0;
static constexpr uint32_t kAcquire = 2;
static constexpr uint32_t kRelease = 4;
static constexpr uint32_t kAcquireRelease = 8;
static constexpr uint32_t kSequentiallyConsistent = 16;

static std::optional<uint32_t> memoryOrder(const Expression& order, bool shadowed) {
	if (shadowed) {
		return std::nullopt;
	}
	const std::string name = enumeratorOf(order, "memory_order");
	if (name == "memory_order_relaxed") return kRelaxed;
	if (name == "memory_order_acquire") return kAcquire;
	if (name == "memory_order_release") return kRelease;
	if (name == "memory_order_acq_rel") return kAcquireRelease;
	if (name == "memory_order_seq_cst") return kSequentiallyConsistent;
	return std::nullopt;
}

// The SPIR-V scope a thread_scope enumerator names (MSL 6.16.2).
static constexpr uint32_t kDeviceScope = 1;
static constexpr uint32_t kWorkgroupScope = 2;
static constexpr uint32_t kSubgroupScope = 3;
static constexpr uint32_t kInvocationScope = 4;

static std::optional<uint32_t> threadScope(const Expression& scope, bool shadowed) {
	if (shadowed) {
		return std::nullopt;
	}
	const std::string name = enumeratorOf(scope, "thread_scope");
	if (name == "thread_scope_thread") return kInvocationScope;
	if (name == "thread_scope_simdgroup") return kSubgroupScope;
	if (name == "thread_scope_threadgroup") return kWorkgroupScope;
	if (name == "thread_scope_device") return kDeviceScope;
	return std::nullopt;
}

// The order of an atomic function's argument, which has to be relaxed or one of allowed: acquire is an
// operation of a load and release of a store (MSL 6.16.1, Table 6.26), the fetch functions take relaxed only
// (6.16.4.5), and Vulkan has no SequentiallyConsistent.
static uint32_t atomicOrder(const Expression& order, bool shadowed, const std::string& function,
	const std::vector<uint32_t>& allowed, const std::string& role = "") {
	const std::optional<uint32_t> named = memoryOrder(order, shadowed);
	if (named && (*named == kRelaxed || std::find(allowed.begin(), allowed.end(), *named) != allowed.end())) {
		return *named;
	}
	std::string takes = "memory_order_relaxed";
	for (size_t i = 0; i < allowed.size(); ++i) {
		takes += std::string(i + 1 == allowed.size() ? " or " : ", ") + (allowed[i] == kAcquire ? "memory_order_acquire"
			: allowed[i] == kRelease ? "memory_order_release" : "memory_order_acq_rel");
	}
	throw CompileError(function + " takes " + takes + role + (named == kSequentiallyConsistent
		? "; memory_order_seq_cst is refused because Vulkan disallows SequentiallyConsistent semantics" : ""));
}

// An order over memory (MSL 6.16.4, Metal 4.1). A relaxed operation, or flags that name no memory, order nothing.
Id Emitter::atomicSemantics(uint32_t order, uint32_t memory) {
	return constantU32(order == kRelaxed || memory == 0 ? 0 : order | memory | availabilitySemantics(order));
}

// The memory an atomic function's mem_flags name. Without them the order covers all the memory the thread wrote
// (6.16.1.2): buffers, threadgroup memory and textures.
uint32_t Emitter::atomicMemory(const Expression* flags, const std::string& function) {
	if (!flags) {
		return 64 | 256 | 2048;  // UniformMemory, WorkgroupMemory, ImageMemory
	}
	uint32_t memory = 0;
	bool crossesWorkgroup = false;
	memoryFlags(*flags, function, memory, crossesWorkgroup);
	return memory;
}

Id Emitter::emitAtomicCall(const Expression& expression) {
	const std::string name = builtinCalleeName(expression.left->name);
	const bool isStore = name == "atomic_store_explicit";
	const bool isLoad = name == "atomic_load_explicit";
	if (name == "atomic_compare_exchange_strong_explicit") {
		throw CompileError(name + " is not a Metal function; Metal declares only "
			"atomic_compare_exchange_weak_explicit");
	}
	if (name == "atomic_compare_exchange_weak_explicit") {
		return emitAtomicCompareExchange(expression);
	}

	const size_t expected = isLoad ? 2 : 3;
	const size_t count = expression.arguments.size();
	if (count != expected && count != expected + 1) {
		throw CompileError(name + " takes " + std::to_string(expected) + " arguments: the pointer, "
			+ (isLoad ? "" : "the value, ") + "and the memory_order, and optionally the mem_flags");
	}
	const Expression& order = *expression.arguments[expected - 1];
	const std::vector<uint32_t> allowed = isLoad ? std::vector<uint32_t>{ kAcquire }
		: isStore ? std::vector<uint32_t>{ kRelease }
		: name == "atomic_exchange_explicit" ? std::vector<uint32_t>{ kAcquire, kRelease, kAcquireRelease }
		: std::vector<uint32_t>{};
	const uint32_t ordering = atomicOrder(order, _constants.count(order.name) > 0, name, allowed);

	ScalarKind held = ScalarKind::UInt;
	const Id address = atomicAddress(*expression.arguments[0], name, held);
	const bool isSigned = held == ScalarKind::Int;
	const bool isFloat = held == ScalarKind::Float;
	const bool isBool = held == ScalarKind::Bool;
	// The tables give atomic_bool store, load, exchange and compare_exchange_weak (MSL 6.16.4.1 to 6.16.4.4),
	// and fetch functions to atomic_int, atomic_uint and atomic_float only (MSL 6.16.4.5).
	if (isBool && !isLoad && !isStore && name != "atomic_exchange_explicit") {
		throw CompileError(name + " does not take an atomic_bool; Metal has load, store, exchange and "
			"compare_exchange_weak for it");
	}
	const Id type = isBool ? _boolType : isFloat ? _types.scalar(ScalarKind::Float) : isSigned ? _intType : _uintType;
	// A threadgroup atomic_float is a uint already (declaredTypeOf); a device one is a float.
	const bool inWorkgroup = _types.storageClassOf(_builder.typeOf(address)) == spirv::StorageClass::Workgroup;
	if (isFloat && inWorkgroup && (isLoad || isStore)) {
		throw CompileError(name + " takes an atomic_float in device memory only (MSL 6.16.4.1 and 6.16.4.2); a "
			"threadgroup one has exchange, compare_exchange_weak, fetch_add and fetch_sub");
	}
	const Id scope = constantU32(inWorkgroup ? 2 : 1);
	const Expression* flags = count > expected ? expression.arguments.back().get() : nullptr;
	const Id semantics = atomicSemantics(ordering, atomicMemory(flags, name));

	// Load, store and exchange of an atomic_float run on its bits as a uint, so they need no float
	// atomic feature; only the add does (atomicFloatOperation). An atomic_bool is already a uint.
	const bool onBits = isBool || (isFloat && (isLoad || isStore || name == "atomic_exchange_explicit"));
	const Id bitsAddress = onBits && isFloat && !inWorkgroup
		? _builder.emitTyped(spirv::OpBitcast,
			_types.pointer(*_types.storageClassOf(_builder.typeOf(address)), _uintType), { address })
		: address;
	if (isLoad) {
		const Id loaded = _builder.emitTyped(spirv::OpAtomicLoad, onBits ? _uintType : type,
			{ bitsAddress, scope, semantics });
		return onBits ? atomicFromBits(loaded, type) : loaded;
	}

	const Id value = convertImplicit(emitNonComponent(*expression.arguments[1], name), type);
	const Id bits = onBits ? atomicToBits(value) : value;
	if (isStore) {
		_builder.emit(spirv::OpAtomicStore, { bitsAddress, scope, semantics, bits });
		return InvalidId;
	}
	if (onBits) {
		const Id old = _builder.emitTyped(spirv::OpAtomicExchange, _uintType,
			{ bitsAddress, scope, semantics, bits });
		return atomicFromBits(old, type);
	}

	if (isFloat) {
		return atomicFloatOperation(name, address, scope, semantics, value);
	}
	uint16_t opcode = spirv::OpAtomicIAdd;
	if (name == "atomic_fetch_sub_explicit") opcode = spirv::OpAtomicISub;
	else if (name == "atomic_fetch_min_explicit") opcode = isSigned ? spirv::OpAtomicSMin : spirv::OpAtomicUMin;
	else if (name == "atomic_fetch_max_explicit") opcode = isSigned ? spirv::OpAtomicSMax : spirv::OpAtomicUMax;
	else if (name == "atomic_fetch_and_explicit") opcode = spirv::OpAtomicAnd;
	else if (name == "atomic_fetch_or_explicit") opcode = spirv::OpAtomicOr;
	else if (name == "atomic_fetch_xor_explicit") opcode = spirv::OpAtomicXor;
	else if (name == "atomic_exchange_explicit") opcode = spirv::OpAtomicExchange;
	return _builder.emitTyped(opcode, type, { address, scope, semantics, value });
}

// A bool or a float as the uint its atomic operation runs on, and back.
Id Emitter::atomicToBits(Id value) {
	return _builder.typeOf(value) == _boolType
		? _builder.emitTyped(spirv::OpSelect, _uintType, { value, constantU32(1), constantU32(0) })
		: _builder.emitTyped(spirv::OpBitcast, _uintType, { value });
}

// Any nonzero word of an atomic_bool is true, as on Apple's GPU (Metal 4.0).
Id Emitter::atomicFromBits(Id bits, Id type) {
	return type == _boolType
		? _builder.emitTyped(spirv::OpINotEqual, _boolType, { bits, constantU32(0) })
		: _builder.emitTyped(spirv::OpBitcast, type, { bits });
}

// The read-modify-write functions of an atomic_float: add and sub, the only ones Metal has (MSL 6.16.4.5).
// Sub is the add of the negated value. A device one is OpAtomicFAddEXT (VK_EXT_shader_atomic_float,
// shaderBufferFloat32AtomicAdd). A threadgroup one would need shaderSharedFloat32AtomicAdd, so it is a
// compare-exchange loop on the bits instead, which needs no feature.
Id Emitter::atomicFloatOperation(const std::string& name, Id address, Id scope, Id semantics, Id value) {
	const Id type = _types.scalar(ScalarKind::Float);
	if (name != "atomic_fetch_add_explicit" && name != "atomic_fetch_sub_explicit") {
		throw CompileError(name + " does not take an atomic_float; Metal 3 has load, store, exchange, "
			"compare_exchange_weak, fetch_add and fetch_sub for it");
	}
	const Id added = name == "atomic_fetch_sub_explicit"
		? _builder.emitTyped(spirv::OpFNegate, type, { value }) : value;
	if (_types.storageClassOf(_builder.typeOf(address)) == spirv::StorageClass::Workgroup) {
		return atomicFloatAddLoop(address, scope, semantics, added);
	}
	if (!_atomicFloatAddDeclared) {
		_builder.emit(spirv::OpCapability, { static_cast<uint32_t>(spirv::Capability::AtomicFloat32AddEXT) });
		std::vector<uint32_t> extension;
		spirv::Builder::appendString(extension, "SPV_EXT_shader_atomic_float_add");
		_builder.emit(spirv::OpExtension, extension);
		_atomicFloatAddDeclared = true;
	}
	return _builder.emitTyped(spirv::OpAtomicFAddEXT, type, { address, scope, semantics, added });
}

// Loads the bits, and exchanges them for those of the sum until no other thread changed them in between.
// Returns the float the atomic held.
Id Emitter::atomicFloatAddLoop(Id address, Id scope, Id semantics, Id added) {
	const Id type = _types.scalar(ScalarKind::Float);
	const Id header = _builder.nextId();
	const Id body = _builder.nextId();
	const Id next = _builder.nextId();
	const Id merge = _builder.nextId();
	terminate(spirv::OpBranch, { header });
	beginBlock(header);
	_builder.emit(spirv::OpLoopMerge, { merge, next, kLoopControlNone });
	terminate(spirv::OpBranch, { body });
	beginBlock(body);
	const Id held = _builder.emitTyped(spirv::OpAtomicLoad, _uintType, { address, scope, semantics });
	const Id old = _builder.emitTyped(spirv::OpBitcast, type, { held });
	const Id sum = _builder.emitTyped(spirv::OpBitcast, _uintType,
		{ _builder.emitTyped(spirv::OpFAdd, type, { old, added }) });
	const Id seen = _builder.emitTyped(spirv::OpAtomicCompareExchange, _uintType,
		{ address, scope, semantics, semantics, sum, held });
	terminate(spirv::OpBranchConditional,
		{ _builder.emitTyped(spirv::OpIEqual, _boolType, { seen, held }), merge, next });
	beginBlock(next);
	terminate(spirv::OpBranch, { header });
	beginBlock(merge);
	return old;
}

// bool atomic_compare_exchange_weak_explicit(pointer, &expected, desired, success, failure [, mem_flags]).
// OpAtomicCompareExchange returns what the atomic held; that equals expected exactly when
// the exchange happened, and expected takes it otherwise, so storing it back unconditionally
// is the same as Metal's write on failure.
Id Emitter::emitAtomicCompareExchange(const Expression& expression) {
	const std::string name = "atomic_compare_exchange_weak_explicit";
	if (expression.arguments.size() != 5 && expression.arguments.size() != 6) {
		throw CompileError(name + " takes 5 arguments: the pointer, &expected, the desired value, and the success "
			"and failure memory_order, and optionally the mem_flags");
	}
	const Expression& success = *expression.arguments[3];
	const Expression& failure = *expression.arguments[4];
	uint32_t onSuccess = atomicOrder(success, _constants.count(success.name) > 0, name,
		{ kAcquire, kRelease, kAcquireRelease }, " as its success order");
	// A failed exchange only loads, so it has no release (C++17, which MSL 6.16 takes its atomics from).
	const uint32_t onFailure = atomicOrder(failure, _constants.count(failure.name) > 0, name, { kAcquire },
		" as its failure order");
	// SPIR-V does not allow the failure order to be stronger than the success one; a stronger success is safe.
	if (onFailure == kAcquire && onSuccess != kAcquire) {
		onSuccess = onSuccess == kRelaxed ? kAcquire : kAcquireRelease;
	}

	ScalarKind held = ScalarKind::UInt;
	Id address = atomicAddress(*expression.arguments[0], name, held);
	const bool isFloat = held == ScalarKind::Float;
	const bool isBool = held == ScalarKind::Bool;
	const Id type = held == ScalarKind::Int ? _intType : _uintType;
	const Id valueType = isFloat ? _types.scalar(ScalarKind::Float) : isBool ? _boolType : type;
	const std::string heldName = isFloat ? "float" : isBool ? "bool" : held == ScalarKind::Int ? "int" : "uint";
	const bool inWorkgroup = _types.storageClassOf(_builder.typeOf(address)) == spirv::StorageClass::Workgroup;
	if (isFloat && !inWorkgroup) {
		// Metal compares an atomic_float with memcpy, so the exchange is on its bits.
		address = _builder.emitTyped(spirv::OpBitcast,
			_types.pointer(*_types.storageClassOf(_builder.typeOf(address)), _uintType), { address });
	}

	const Expression& expectedArgument = *expression.arguments[1];
	const Expression* expected = expectedArgument.kind == ExpressionKind::Unary
		&& expectedArgument.unaryOperator == UnaryOperator::AddressOf
		&& expectedArgument.left->kind == ExpressionKind::Identifier ? expectedArgument.left.get() : nullptr;
	if (!expected) {
		throw CompileError(name + " takes &expected, the address of a local scalar variable, as its "
			"second argument");
	}
	const Binding* found = findBinding(*expected);
	if (!found || !found->isPointer || found->isBuffer
		|| found->isAddress || found->storageClass != spirv::StorageClass::Function
		|| found->bufferPointeeType != InvalidId) {
		throw CompileError(name + " takes &expected, the address of a local scalar variable, and \""
			+ expected->name + "\" is not one");
	}
	const Type& expectedType = found->pointeeMsl;
	if (found->readOnly) {
		throw CompileError(name + " writes the old value to \"" + expected->name + "\", which is const");
	}
	if (expectedType.isAtomic || expectedType.isPointer || !expectedType.isScalar() || expectedType.isMatrix()
		|| !expectedType.namedType.empty() || !expectedType.enumName.empty() || expectedType.arrayLength
		|| expectedType.scalar != held) {
		throw CompileError(name + " takes &expected of the type the atomic holds, " + heldName
			+ ", and \"" + expected->name + "\" is not one");
	}

	const auto bits = [&](Id value) {
		return isFloat || isBool ? atomicToBits(value) : value;
	};
	const Id desired = bits(convertImplicit(emitNonComponent(*expression.arguments[2], name), valueType));
	const Id comparator = bits(emitExpression(*expected));
	const Id scope = constantU32(inWorkgroup ? 2 : 1);
	const Expression* flags = expression.arguments.size() == 6 ? expression.arguments.back().get() : nullptr;
	const uint32_t memory = atomicMemory(flags, name);
	const Id equal = atomicSemantics(onSuccess, memory);
	const Id unequal = atomicSemantics(onFailure, memory);
	const Id old = _builder.emitTyped(spirv::OpAtomicCompareExchange, type,
		{ address, scope, equal, unequal, desired, comparator });
	_builder.emit(spirv::OpStore, { found->id,
		isFloat || isBool ? atomicFromBits(old, valueType) : old });
	return _builder.emitTyped(spirv::OpIEqual, _boolType, { old, comparator });
}

// A cast makes a mem_flags only from a mem_flags, and nothing else from one: their integer values are not Apple's.
void Emitter::requireMemFlagsCast(const Expression& cast) {
	if (cast.arguments.size() == 1
		&& (cast.constructType->enumName == kMemFlagsType) != (scopedEnumOf(*cast.arguments.front()) == kMemFlagsType)) {
		throw CompileError("a cast between mem_flags and another type is not lowered: the specification gives "
			"mem_flags no integer values");
	}
}

// The SPIR-V memory semantics a mem_flags argument selects, and whether they reach past the threadgroup. A constant
// is read. Vulkan takes constant semantics only, so for a value held at run time the barrier orders every memory
// mem_flags can name: it then orders at least what the flags ask for (MSL 6.10.1, Table 6.13).
// mem_object_data names memory that only mesh stages have.
void Emitter::memoryFlags(const Expression& flags, const std::string& function,
	uint32_t& semantics, bool& crossesWorkgroup) {
	if (scopedEnumOf(flags) != kMemFlagsType) {
		throw CompileError(function + " takes mem_flags::mem_none, mem_device, mem_threadgroup or mem_texture; "
			"mem_threadgroup_imageblock is also accepted, joined with |, or in a variable of type mem_flags");
	}
	uint32_t bits = kMemDevice | kMemThreadgroup | kMemThreadgroupImageblock | kMemTexture;
	if (canFoldExpression(flags, std::string())) {
		bits = static_cast<uint32_t>(foldExpression(flags).integer);
	} else {
		emitExpression(flags);  // for its side effects
	}
	if (bits & kMemDevice) {
		semantics |= 64;  // UniformMemory, which includes buffers
	}
	if (bits & (kMemThreadgroup | kMemThreadgroupImageblock)) {
		semantics |= 256;  // WorkgroupMemory
	}
	if (bits & kMemTexture) {
		semantics |= 2048;  // ImageMemory
	}
	crossesWorkgroup = (bits & (kMemDevice | kMemTexture)) != 0;
}

void Emitter::emitBarrierCall(const Expression& expression) {
	const std::string name = builtinCalleeName(expression.left->name);
	const bool isMatrix = name == kSimdgroupMatrixBarrier;
	// (flags) and, from Metal 4.1, (flags, order = memory_order_seq_cst, scope) (MSL 6.10.1).
	const size_t count = expression.arguments.size();
	if (count < 1 || count > 3) {
		throw CompileError(name + " takes the mem_flags, and optionally a memory_order and then a thread_scope");
	}
	// SPIR-V has a control barrier in compute only, so a matrix load or store in a vertex or fragment function
	// is not ordered against the other invocations; Apple compiles it there.
	if (isMatrix && (_entryPoint->stage == Stage::Vertex || _entryPoint->stage == Stage::Fragment)) {
		return;
	}
	const bool isSimd = name == "simdgroup_barrier";
	// MSL 6.10 names kernel and fragment functions. A fragment shader has a subgroup but no workgroup, so Vulkan
	// takes a control barrier of Subgroup execution scope there and no other.
	const bool fragment = _entryPoint->stage == Stage::Fragment;
	if (_entryPoint->stage != Stage::Kernel && _entryPoint->stage != Stage::Object
		&& _entryPoint->stage != Stage::Mesh && !(isSimd && fragment)) {
		throw StageError((isMatrix ? std::string("a simdgroup_matrix load or store") : name) + " is only supported in "
			+ (isSimd ? "a kernel or fragment function" : "a kernel function; Vulkan has no Workgroup execution scope "
				"outside compute shaders"));
	}

	uint32_t semantics = 0;
	bool crossesWorkgroup = false;
	memoryFlags(*expression.arguments.front(), name, semantics, crossesWorkgroup);
	uint32_t order = kSequentiallyConsistent;
	if (count >= 2) {
		const Expression& named = *expression.arguments[1];
		const std::optional<uint32_t> given = memoryOrder(named, _constants.count(named.name) > 0);
		if (!given) {
			throw CompileError(name + " takes a memory_order enumerator as its order");
		}
		order = *given;
	}
	std::optional<uint32_t> scope;
	if (count == 3) {
		const Expression& named = *expression.arguments[2];
		scope = threadScope(named, _constants.count(named.name) > 0);
		if (!scope) {
			throw CompileError(name + " takes a thread_scope enumerator as its scope");
		}
	}
	if (fragment) {
		if (scope == kWorkgroupScope) {
			throw CompileError(name + " takes no thread_scope_threadgroup in a fragment function, which has no "
				"threadgroup");
		}
		semantics &= ~256u;  // there is no threadgroup memory to order
	}
	// SPIR-V takes an ordering and a storage class together or neither: a relaxed barrier, one over no memory and
	// one seen by its own thread only (Invocation scope) are execution barriers alone. Vulkan has no
	// SequentiallyConsistent, so seq_cst is AcquireRelease, as for a fence.
	if (order == kRelaxed || semantics == 0 || scope == kInvocationScope) {
		semantics = 0;
	} else {
		const uint32_t ordering = order == kSequentiallyConsistent ? kAcquireRelease : order;
		semantics |= ordering | availabilitySemantics(ordering);
	}
	if (isMatrix) {
		// Apple orders the 32 threads of a simdgroup. A subgroup that wide is ordered by its own barrier, whatever
		// the other subgroups do; a narrower one holds part of a simdgroup, so the whole threadgroup has to wait.
		const Id size = _builder.emitTyped(spirv::OpLoad, _uintType, { subgroupBuiltin(spirv::BuiltIn::SubgroupSize) });
		const Id wide = _builder.emitTyped(spirv::OpUGreaterThanEqual, _boolType, { size, constantU32(32) });
		const Id subgroupLabel = _builder.nextId();
		const Id workgroupLabel = _builder.nextId();
		const Id mergeLabel = _builder.nextId();
		_builder.emit(spirv::OpSelectionMerge, { mergeLabel, kSelectionControlNone });
		terminate(spirv::OpBranchConditional, { wide, subgroupLabel, workgroupLabel });
		beginBlock(subgroupLabel);
		_builder.emit(spirv::OpControlBarrier, { constantU32(3), constantU32(3), constantU32(semantics) });
		branchUnlessTerminated(mergeLabel);
		beginBlock(workgroupLabel);
		_builder.emit(spirv::OpControlBarrier, { constantU32(2), constantU32(crossesWorkgroup ? 1 : 2),
			constantU32(semantics) });
		branchUnlessTerminated(mergeLabel);
		beginBlock(mergeLabel);
		return;
	}

	const uint32_t executionScope = isSimd ? kSubgroupScope : kWorkgroupScope;
	// Without a scope argument the specification's default is the function's own group; a threadgroup_barrier
	// over device or texture memory has always been given Device here, which is wider and so also correct.
	const uint32_t memoryScope = scope ? *scope
		: isSimd ? kSubgroupScope : crossesWorkgroup ? kDeviceScope : kWorkgroupScope;
	_builder.emit(spirv::OpControlBarrier, { constantU32(executionScope), constantU32(memoryScope),
		constantU32(semantics) });
}

// atomic_thread_fence(flags, order, scope = thread_scope_device), MSL 6.16.3; acquire, release and acq_rel are
// Metal 4.1. A relaxed fence orders nothing, so it emits nothing, as does thread_scope_thread. The others are an
// OpMemoryBarrier over the memory the flags name; seq_cst is AcquireRelease, since Vulkan disallows
// SequentiallyConsistent.
void Emitter::emitFenceCall(const Expression& expression) {
	const size_t count = expression.arguments.size();
	if (count < 2 || count > 3) {
		throw CompileError("atomic_thread_fence takes the mem_flags, a memory_order and optionally a "
			"thread_scope");
	}
	const Expression& named = *expression.arguments[1];
	const std::optional<uint32_t> order = memoryOrder(named, _constants.count(named.name) > 0);
	if (!order) {
		throw CompileError("atomic_thread_fence takes a memory_order enumerator as its order");
	}
	uint32_t scope = kDeviceScope;
	if (count == 3) {
		const Expression& given = *expression.arguments[2];
		const std::optional<uint32_t> given_scope = threadScope(given, _constants.count(given.name) > 0);
		if (!given_scope) {
			throw CompileError("atomic_thread_fence takes a thread_scope enumerator as its scope");
		}
		scope = *given_scope;
	}
	uint32_t semantics = 0;
	bool crossesWorkgroup = false;
	memoryFlags(*expression.arguments.front(), "atomic_thread_fence", semantics, crossesWorkgroup);
	// A fence over one thread orders nothing, and Vulkan allows only Relaxed at Invocation scope.
	if (semantics != 0 && *order != kRelaxed && scope != kInvocationScope) {
		const uint32_t ordering = *order == kSequentiallyConsistent ? kAcquireRelease : *order;
		_builder.emit(spirv::OpMemoryBarrier, { constantU32(scope),
			constantU32(semantics | ordering | availabilitySemantics(ordering)) });
	}
}

// as_type<T>(x), which the parser reads as a call of kAsTypeCallee.
bool isAsTypeCall(const Expression& call) {
	return call.left && call.left->kind == ExpressionKind::Identifier && call.left->name == kAsTypeCallee;
}

Id Emitter::emitCall(const Expression& expression) {
	expression.calledType.reset();
	if (expression.left->kind == ExpressionKind::Identifier
		&& expression.left->name == kImageblockOffsetCallee) {
		if (expression.arguments.size() != 1) throw CompileError("malformed imageblock data coordinate");
		return emitImageblockOffset(*expression.arguments.front());
	}
	if (isImageblockCall(expression)) {
		return emitImageblockCall(expression);
	}
	if (const Expression* call = operatorCall(expression)) {
		return emitCall(*call);
	}
	if (isAsTypeCall(expression)) {
		return emitAsType(expression);
	}
	if (const StructDecl* interpolant = interpolantReceiver(expression)) {
		return emitInterpolation(expression, *interpolant);
	}
	if (const Expression* source = impliedCopy(expression)) {
		rejectAtomicStructCopy(*expression.constructType, "a copy of \"" + expression.constructType->namedType + "\"");
		return convertImplicit(emitExpression(*source), declaredTypeOf(*expression.constructType));
	}
	const Expression* receiver = nullptr;
	std::vector<Id> prepared;
	HelperFunction* helper = findHelper(expression, receiver, prepared);
	if (!helper && expression.left->kind == ExpressionKind::Member) {
		const std::string& method = expression.left->memberName;
		if (!expression.left->isArrow && (method == "all" || method == "any")) {
			if (const auto tag = enumOf(*expression.left->left); tag && (*tag == "metal::simd_vote" || *tag == "metal::quad_vote")) {
				return emitVoteMember(expression);
			}
		}
		return emitTextureCall(expression);
	}

	if (!helper && expression.left->kind != ExpressionKind::Identifier) {
		throw CompileError("only a direct function call is supported");
	}

	if (helper) {
		if (returnsVoid(*helper->definition)) {
			throw CompileError("a call to \"" + helper->definition->name + "\" returns void and has "
				"no value");
		}

		return emitHelperCall(expression, *helper, receiver, prepared);
	}

	const std::string name = builtinCalleeName(expression.left->name);
	if (name == "threadgroup_barrier" || name == "simdgroup_barrier" || name == "atomic_thread_fence") {
		throw CompileError(name + " returns void and has no value");
	}

	if (name == "__metal_is_function_constant_defined") {
		return emitIsFunctionConstantDefined(expression);
	}
	if (name == "is_null_texture") {
		return emitIsNullTexture(expression);
	}
	if (name == "get_num_samples") {
		return emitNumSamples(expression);
	}


	if (isAtomicFunction(name)) {
		if (name == "atomic_store_explicit") {
			throw CompileError("atomic_store_explicit returns void and has no value");
		}
		return emitAtomicCall(expression);
	}
	if (isSimdFunction(name)) {
		return emitSimdCall(expression, name);
	}
	// The fast and precise scopes declare float overloads only: a scalar of another type converts to float
	// (Apple types metal::fast::clamp(5, 0, 3) as float), and a vector of another type matches nothing.
	const bool floatOnly = !floatVariantFunction(expression.left->name).empty();

	if (name == "select") {
		const Id selected = emitSelectCall(expression);
		if (!floatOnly) {
			return selected;
		}
		// Converting the chosen operand is converting both and then choosing.
		return floatVariantResult(selected, expression.left->name);
	}

	if (name == "all" || name == "any") {
		return emitAllAnyCall(expression, name);
	}

	if (name == "determinant" || name == "transpose") {
		return emitMatrixCall(expression, name);
	}

	if (name == "interleave" || name == "deinterleave") {
		return emitInterleaveBuiltin(name, expression.arguments);
	}
	if (const FieldPackBuiltin* pack = findFieldPackBuiltin(name)) {
		return emitFieldPackBuiltin(*pack, expression.arguments);
	}
	if (const PackBuiltin* pack = findPackBuiltin(name)) {
		return emitPackBuiltin(*pack, expression.arguments);
	}
	const MathBuiltin* builtin = findMathBuiltin(name);
	if (!builtin) {
		throw CompileError("function \"" + expression.left->name + "\" is not a builtin mslc "
			"recognises, and it is not a function declared in this file");
	}
	return emitMathBuiltin(*builtin, expression.arguments, floatOnly ? &expression.left->name : nullptr);
}

Id Emitter::floatVariantResult(Id value, const std::string& function) {
	const Id type = _builder.typeOf(value);
	if (_types.isFloat(type) && _types.bitWidth(type) == 32) {
		return value;
	}
	if (_types.vectorWidth(type) > 1 || _types.matrixInfo(type) || (!_types.isFloat(type) && _types.bitWidth(type) < 8)) {
		throw CompileError("no overload of \"" + function + "\" takes this argument: the fast and precise "
			"variants take float scalars and vectors, and a vector of another type does not convert");
	}
	return convert(value, type, _types.scalar(ScalarKind::Float));
}

// select(a, b, c): b where c holds, else a. Apple's library declares it only for a
// bool or boolN condition, never an integer vector, and a scalar condition beside
// vector operands applies to every lane (a numeric scalar converts as in an if).
// The operands are one type, or a scalar beside a vector, which is broadcast;
// two scalars of different types are ambiguous there, and so are they here.
Id Emitter::emitSelectCall(const Expression& expression) {
	if (expression.arguments.size() != 3) {
		throw CompileError("select takes 3 arguments, and this call passes "
			+ std::to_string(expression.arguments.size()));
	}

	Id values[3];
	for (size_t i = 0; i < 3; ++i) {
		values[i] = emitNonComponent(*expression.arguments[i], "select");
	}

	for (size_t i = 0; i < 2; ++i) {
		const Id type = _builder.typeOf(values[i]);
		if (_types.matrixInfo(type) || (_types.bitWidth(type) == 0 && !_types.holdsBFloat(type))) {
			throw CompileError("select takes bool, numeric or vector operands");
		}
	}

	Id aType = _builder.typeOf(values[0]);
	Id bType = _builder.typeOf(values[1]);
	const uint32_t aWidth = _types.vectorWidth(aType);
	const uint32_t bWidth = _types.vectorWidth(bType);
	const Id conditionType = _builder.typeOf(values[2]);
	const uint32_t conditionWidth = _types.vectorWidth(conditionType);

	// A bfloat is replicated beside a bfloatN (MSL 2.24), and meets no other type here.
	if ((_types.holdsBFloat(aType) || _types.holdsBFloat(bType))
		&& (aWidth > 1 ? _types.componentOf(aType) : aType) != (bWidth > 1 ? _types.componentOf(bType) : bType)) {
		throw CompileError("the values of select have to be the same bfloat type, or a bfloat beside a bfloat vector");
	}

	if (aWidth == 1 && bWidth == 1) {
		if (aType != bType) {
			throw CompileError("the operands of select have to be one type: Apple reports a call "
				"with two scalars of different types as ambiguous");
		}
		if (conditionWidth > 1) {
			throw CompileError("select with a vector condition takes vector operands");
		}
	} else if (aWidth > 1 && bWidth > 1) {
		if (aType != bType) {
			throw CompileError("the operands of select have to be one type, or a scalar beside a vector");
		}
	} else if (aWidth == 1) {
		values[0] = broadcast(values[0], bType);
		aType = bType;
	} else {
		values[1] = broadcast(values[1], aType);
		bType = aType;
	}

	const uint32_t width = _types.vectorWidth(aType);
	Id condition;
	if (conditionWidth > 1) {
		if (_types.componentOf(conditionType) != _boolType || conditionWidth != width) {
			throw CompileError("the condition of select beside " + std::to_string(width)
				+ "-component operands has to be a bool or a bool" + std::to_string(width));
		}
		condition = values[2];
	} else {
		condition = asCondition(values[2]);
	}

	// OpSelect with a vector condition takes vectors only, so a bfloat vector is chosen lane by lane.
	if (conditionWidth > 1 && _types.isBFloatVector(aType)) {
		const Id component = _types.componentOf(aType);
		std::vector<uint32_t> lanes;
		for (uint32_t lane = 0; lane < width; ++lane) {
			const auto extract = [&](Id vector, Id type) {
				return _builder.emitTyped(spirv::OpCompositeExtract, type, { vector, lane });
			};
			lanes.push_back(_builder.emitTyped(spirv::OpSelect, component,
				{ extract(condition, _boolType), extract(values[1], component), extract(values[0], component) }));
		}
		return _builder.emitTyped(spirv::OpCompositeConstruct, aType, lanes);
	}

	return _builder.emitTyped(spirv::OpSelect, aType, { condition, values[1], values[0] });
}

// all(x) and any(x) of <metal_relational>: whether every, or some, component of a bool or boolN holds. Apple's
// library declares them for those types only, so a numeric scalar converts to bool as in an if, and a numeric
// vector, which does not convert to a bool vector, finds no function.
Id Emitter::emitAllAnyCall(const Expression& expression, const std::string& name) {
	if (expression.arguments.size() != 1) {
		throw CompileError(name + " takes 1 argument, and this call passes "
			+ std::to_string(expression.arguments.size()));
	}
	const Id value = emitNonComponent(*expression.arguments[0], name);
	const Id type = _builder.typeOf(value);
	if (_types.matrixInfo(type) || _types.bitWidth(type) == 0) {
		throw CompileError(name + " takes a bool or a bool vector");
	}
	if (_types.vectorWidth(type) == 1) {
		return asCondition(value);
	}
	if (_types.componentOf(type) != _boolType) {
		throw CompileError(name + " takes a bool vector, and a numeric vector does not convert to one");
	}
	return _builder.emitTyped(name == "all" ? spirv::OpAll : spirv::OpAny, _boolType, { value });
}

// determinant and transpose, the standard library's two matrix functions. They live in metal::, not in
// metal::fast or metal::precise (Apple: "no member named 'determinant' in namespace 'metal::precise'").
Id Emitter::emitMatrixCall(const Expression& expression, const std::string& name) {
	constexpr uint32_t kDeterminant = 33;
	if (expression.arguments.size() != 1) {
		throw CompileError(name + " takes 1 argument, and this call passes "
			+ std::to_string(expression.arguments.size()));
	}
	const Id value = emitNonComponent(*expression.arguments[0], name);
	const Id type = _builder.typeOf(value);
	const TypeTable::MatrixInfo* info = _types.matrixInfo(type);
	if (!info) {
		throw CompileError(name + " takes a float or half matrix");
	}
	if (name == "transpose") {
		return _builder.emitTyped(spirv::OpTranspose, _types.matrix(info->scalar, info->rows, info->columns), { value });
	}
	if (info->columns != info->rows) {
		throw CompileError("determinant takes a square matrix, and this one has "
			+ std::to_string(info->columns) + " columns of " + std::to_string(info->rows));
	}
	return glslInstruction(kDeterminant, _types.componentOf(info->column), { value });
}

// The helper a call names. A call through "." is a member function when the
// receiver is a struct value, and then receiver is the expression to be passed
// first.
Emitter::HelperFunction* Emitter::findHelper(const Expression& call, const Expression*& receiver,
	std::vector<Id>& prepared) {
	receiver = nullptr;
	if (call.left->kind == ExpressionKind::Member) {
		const Expression& member = *call.left;
		const std::string suffix = "::" + member.memberName;
		const auto isMember = [&](const auto& entry) {
			const std::string& name = entry.second.definition->name;
			return name.size() > suffix.size()
				&& name.compare(name.size() - suffix.size(), suffix.size(), suffix) == 0;
		};
		const Binding* texture = findBinding(*member.left);
		// A name only a member template has is looked up through the receiver's struct, which structOf
		// reads without emitting anything, so a call such as a texture's own method is left alone.
		const bool templateNamed = _memberTemplateNames.count(member.memberName)
			&& std::none_of(_helpers.begin(), _helpers.end(), isMember)
			&& [&] {
				const StructDecl* owner = structOf(*member.left);
				return owner && !memberTemplatesOf(owner->name, member.memberName).empty();
			}();
		if ((texture && texture->pointeeMsl.isTexture())
			|| (std::none_of(_helpers.begin(), _helpers.end(), isMember) && !templateNamed)) {
			return nullptr;
		}

		// A local names its struct, so the receiver is evaluated as the first
		// argument is; any other receiver is evaluated to learn what it is.
		// Assignment operators sequence the RHS before the LHS, so the receiver is not emitted here.
		std::string ownerName;
		const Expression* calledOn = member.left.get();
		if (texture && !texture->pointeeMsl.namedType.empty()) {
			ownerName = texture->pointeeMsl.namedType;
		} else if (isAssignmentOperatorCall(call)) {
			if (const StructDecl* owner = structValueOf(*member.left)) {
				ownerName = owner->name;
			}
		} else {
			// o[0].add(x): the object is what the overloaded operator[] refers to, not a copy of it.
			if (const Expression* place = bindIndexOperatorPlace(*calledOn, IndexPlace::Lowerable)) {
				calledOn = place;
			}
			_pendingObject = emitNamed(*calledOn);
			if (const auto place = _readPlaces.find(_pendingObject); place != _readPlaces.end()) {
				_pendingAddress = place->second.address;
			}
			if (const std::string* owner = _types.structNameOf(_builder.typeOf(_pendingObject), nullptr)) {
				ownerName = *owner;
			}
		}
		const std::vector<const FunctionTemplate*> templates = memberTemplatesOf(ownerName, member.memberName);
		const std::vector<HelperFunction*> plain = ownerName.empty()
			? std::vector<HelperFunction*>() : helpersNamed(ownerName + suffix);
		const auto found = ownerName.empty() ? _helpers.end() : _helpers.find(ownerName + suffix);
		if (!templates.empty()) {
			requireInferableMix(ownerName + suffix, plain, templates, member.templateArguments);
			if (std::any_of(templates.begin(), templates.end(), [](const FunctionTemplate* declaration) {
					return declaration->staticMember;
				})) {
				throw CompileError("the static member function template \"" + ownerName + suffix + "\" is called "
					"through an object, which is not lowered; call it as " + ownerName + suffix + "<...>(...)");
			}
			// Apple takes a member function on a device or constant object only when it is qualified so.
			if (const OverloadArgument object = classifyArgument(*calledOn);
				object.kind == OverloadArgument::Kind::Variable && !object.inThread) {
				throw CompileError("the member function template \"" + ownerName + suffix + "\" is called on an object "
					"in device, constant or threadgroup memory, which Apple rejects (a member function is for a "
					"thread object); copy the object to a local first");
			}
		}
		if (!templates.empty() || (!ownerName.empty() && _overloads.count(ownerName + suffix))) {
			receiver = calledOn;
			return resolveOverload(call, plain, templates, {}, prepared, receiver);
		}
		if (found != _helpers.end() && member.hasTemplateArguments) {
			throw CompileError("\"" + found->first + "\" is not a template, and the call gives it explicit template "
				"arguments, which Apple rejects (another struct declares a member template of that name)");
		}
		if (found != _helpers.end() && member.templateKeyword) {
			throw CompileError("\"" + found->first + "\" follows the 'template' keyword and is not a template, "
				"which Apple rejects (another struct declares a member template of that name)");
		}
		if (found == _helpers.end()) {
			throw CompileError("the receiver of \"." + member.memberName + "\" is not a struct with a "
				"member function of that name");
		}
		if (found->second.definition == _helper) {
			throw CompileError("recursive call: \"" + found->first + "\" calls itself; SPIR-V for Vulkan "
				"forbids recursion (Apple's compiler accepts it)");
		}
		const std::vector<Parameter>& parameters = found->second.definition->parameters;
		if (parameters.empty() || parameters[0].name != "this") {
			throw CompileError("\"" + found->first + "\" is a static member function; call it as "
				+ found->first + "(...)");
		}
		if (!acceptsArgumentCount(parameters, call.arguments.size() + 1)) {
			throw CompileError("call to \"" + found->first + "\" passes " + std::to_string(call.arguments.size())
				+ " arguments, and it takes " + std::to_string(parameters.size() - 1));
		}

		receiver = calledOn;
		return &found->second;
	}

	if (call.left->kind != ExpressionKind::Identifier) {
		return nullptr;
	}

	std::set<std::string> adl;
	const std::vector<std::string> names = namesOfCall(call, &adl);
	std::vector<HelperFunction*> set;
	for (const std::string& name: names) {
		const std::vector<HelperFunction*> named = helpersNamed(name);
		set.insert(set.end(), named.begin(), named.end());
	}
	// A template is an overload of a helper of its name, so the arguments choose between them.
	const std::vector<const FunctionTemplate*> templates = visibleTemplates(names, adl, call);
	// Apple binds a call that does not depend on the template's parameters where the template is declared,
	// so a function declared below it, found only by the end-of-file lookup, must not take such a call.
	if (!_callerOrderOverride && isInstance(_helper) && !adl.empty() && !dependsOnTemplate(call)) {
		const auto below = std::any_of(set.begin(), set.end(), [&](const HelperFunction* entry) {
			return entry->firstOrder > callerOrder() && adl.count(entry->definition->name);
		}) || std::any_of(templates.begin(), templates.end(), [&](const FunctionTemplate* declaration) {
			return declaration->order > callerOrder() && adl.count(declaration->name);
		});
		if (below) {
			throw CompileError("a call inside a template whose arguments do not depend on its parameters finds a "
				"function declared below the template through argument-dependent lookup; Apple binds such a call "
				"where the template is declared, which is not lowered yet");
		}
	}
	if (call.constructorCall) {
		if (set.empty() && templates.empty()) {
			throw CompileError("no constructor of \"" + call.constructType->namedType + "\" takes "
				+ std::to_string(call.arguments.size()) + " arguments");
		}
		HelperFunction* chosen = resolveOverload(call, set, templates, adl, prepared);
		const FunctionDecl& definition = *chosen->definition;
		if (definition.isDeleted) {
			throw CompileError("call to the deleted constructor \"" + definition.name + "("
				+ parameterSignature(definition) + ")\"");
		}
		if (call.copyListInit && definition.isExplicit) {
			throw CompileError("\"= {...}\" chooses the explicit constructor \"" + definition.name + "("
				+ parameterSignature(definition) + ")\", which C++ does not allow");
		}
		return chosen;
	}
	// validateHelpers checked the calls of a plain helper by name (arity, declared above, defined);
	// an instance's calls, default-argument calls, and non-operator calls skipped because of using-alternatives
	// or ADL, are checked by resolving them.
	if (!templates.empty() || call.left->hasTemplateArguments || set.size() > 1
		|| (!set.empty() && (_callerOrderOverride || isInstance(_helper)
			|| (!_operatorCallNodes.count(&call) && names.size() > 1)))) {
		return resolveOverload(call, set, templates, adl, prepared);
	}
	return set.empty() ? nullptr : names.size() > 1 ? definedHelper(set.front()) : set.front();
}

bool Emitter::typedOnlyByEmission(const Expression& expression) {
	if (const Expression* op = operatorCall(expression)) {
		return typedOnlyByEmission(*op);
	}
	switch (expression.kind) {
		case ExpressionKind::Comma: return typedOnlyByEmission(*expression.right);
		case ExpressionKind::Conditional:
			return typedOnlyByEmission(*expression.arguments.at(0)) || typedOnlyByEmission(*expression.arguments.at(1));
		// A call of a function template or of an overloaded function; a member call may be either.
		case ExpressionKind::Call:
			return !expression.constructorCall && (expression.left->kind != ExpressionKind::Identifier
				|| !templatesCalled(expression).empty() || helpersCalled(expression).size() > 1);
		default: return false;
	}
}

// The class of an expression, evaluating it on trial where only that tells.
const StructDecl* Emitter::classOf(const Expression& expression) {
	const StructDecl* found = nullptr;
	try {
		found = adlStructOf(expression);
	} catch (const CompileError&) {
		// The overloads of a call in it differ in what they return.
	}
	if (!found && typedOnlyByEmission(expression)) {
		Id value = InvalidId;
		discardLifted([&] { value = emitExpression(expression); });
		const std::string* source = value == InvalidId ? nullptr : _types.structNameOf(_builder.typeOf(value), nullptr);
		found = source ? _unit.findStruct(*source) : nullptr;
	}
	return found;
}

const Expression* Emitter::impliedCopy(const Expression& call) {
	if (!call.constructorCall || call.arguments.size() != 1) {
		return nullptr;
	}
	const Expression& argument = *call.arguments.front();
	// An array, a pointer, a texture or a bare list is no object of the class, and has no value to look at.
	if (argument.kind == ExpressionKind::InitList && !argument.constructType) {
		return nullptr;
	}
	const OverloadArgument form = classifyArgument(argument);
	if (form.kind == OverloadArgument::Kind::Array || form.kind == OverloadArgument::Kind::Resource
		|| form.pointerLike || form.resourceStruct) {
		return nullptr;
	}
	const std::string& type = call.constructType->namedType;
	const StructDecl* found = classOf(argument);
	if (!found || found->name != type) {
		return nullptr;
	}
	const auto isDeclaredCopy = [](const HelperFunction* entry) { return isCopyConstructor(*entry->definition); };
	const std::vector<HelperFunction*> declared = helpersCalled(call);
	const bool declaredCopy = std::any_of(declared.begin(), declared.end(), isDeclaredCopy);
	// The implicit copy wins against a template that takes U or const U&, and loses to one that takes U&.
	bool templateWins = false;
	for (const FunctionTemplate* declaration: templatesCalled(call)) {
		std::vector<TemplateArgument> given;
		const FunctionDecl* pattern = templatePattern(*declaration, {}, given);
		templateWins = templateWins || (pattern && !pattern->parameters.empty()
			&& pattern->parameters.front().isMutableReference());
	}
	const bool memberCopy = !declaredCopy && declaresCopy(type);
	// With no constructor to run, a copy and the object itself hold the same value.
	if (!declaredCopy && !templateWins && !memberCopy) {
		return &argument;
	}
	// A prvalue of the class is the object itself: C++17 runs no copy constructor for it.
	const std::optional<bool> prvalue = isPrvalue(argument);
	if (!prvalue) {
		throw CompileError("a copy of \"" + type + "\" from an expression that may or may not be a temporary "
			"is not lowered yet");
	}
	if (*prvalue) {
		return &argument;
	}
	if (declaredCopy || templateWins) {
		return nullptr;
	}
	throw CompileError("a copy of \"" + type + "\", a member of which declares a copy constructor, is not "
		"lowered yet");
}

// Whether a copy of a struct runs a declared copy constructor, its own or a member's.
bool Emitter::declaresCopy(const std::string& type) {
	const StructDecl* decl = _unit.findStruct(type);
	if (!decl) {
		return false;
	}
	const size_t tail = type.rfind("::");
	const std::vector<HelperFunction*> own = helpersNamed(type + "::"
		+ (tail == std::string::npos ? type : type.substr(tail + 2)));
	return std::any_of(own.begin(), own.end(),
			[](const HelperFunction* entry) { return isCopyConstructor(*entry->definition); })
		|| std::any_of(decl->fields.begin(), decl->fields.end(), [this](const StructField& field) {
			return !field.type.namedType.empty() && !field.type.isPointer && declaresCopy(field.type.namedType);
		});
}

// Whether an expression of class type is a prvalue; nothing where that is not known.
std::optional<bool> Emitter::isPrvalue(const Expression& expression) {
	switch (expression.kind) {
		case ExpressionKind::InitList: return true;
		// A member of a temporary is an xvalue, which is copied like an lvalue.
		case ExpressionKind::Identifier:
		case ExpressionKind::Member: return false;
		case ExpressionKind::Comma: return isPrvalue(*expression.right);
		case ExpressionKind::Conditional: {
			const std::optional<bool> first = isPrvalue(*expression.arguments[0]);
			const std::optional<bool> second = isPrvalue(*expression.arguments[1]);
			return first == second ? first : std::nullopt;
		}
		case ExpressionKind::Index: {
			const StructDecl* owner = indexOperatorOwner(expression);
			if (!owner) {
				return false;
			}
			const HelperFunction* chosen = nullptr;
			discardLifted([&] {
				std::vector<Id> prepared;
				chosen = resolveIndexOverload(expression, *owner, prepared, true);
			});
			return chosen ? std::optional<bool>(!chosen->definition->returnsReference) : std::nullopt;
		}
		case ExpressionKind::Call:
		case ExpressionKind::Binary:
		case ExpressionKind::Unary:
		case ExpressionKind::Assign: {
			if (expression.constructorCall) {
				return true;
			}
			const Expression* overload = operatorCall(expression);
			// A built-in operator that yields a class names an object: "*p", "a = b".
			if (!overload && expression.kind != ExpressionKind::Call) {
				return false;
			}
			const Id savedObject = std::exchange(_pendingObject, InvalidId);
			const Id savedAddress = std::exchange(_pendingAddress, InvalidId);
			discardLifted([&] { emitExpression(expression); });
			_pendingObject = savedObject;
			_pendingAddress = savedAddress;
			return !_referenceCalls.count(&expression) && !(overload && _referenceCalls.count(overload));
		}
		default: return std::nullopt;
	}
}

// A function a call selects has to have a body here, or be one the unit imports.
Emitter::HelperFunction* Emitter::definedHelper(HelperFunction* entry) {
	if (!entry->definition->body && !_options.linkageObject) {
		throw CompileError("\"" + entry->definition->name + "(" + parameterSignature(*entry->definition)
			+ ")\" is declared but never defined");
	}
	// The scan for imports does not know the functions argument-dependent lookup adds.
	if (!entry->definition->body && entry->ids.empty()) {
		throw CompileError("\"" + entry->definition->name + "\" is declared but defined elsewhere, and "
			"this call finds it by argument-dependent lookup, which importing does not follow yet");
	}
	return entry;
}

} // namespace mslc
