#include "sema/emitter.h"

namespace mslc {

namespace {

ExpressionPtr makeNode(ExpressionKind kind, size_t line) {
	auto node = std::make_unique<Expression>();
	node->kind = kind;
	node->line = line;
	return node;
}

ExpressionPtr makeIdentifier(const std::string& name, size_t line) {
	auto node = makeNode(ExpressionKind::Identifier, line);
	node->name = name;
	return node;
}

ExpressionPtr makeLiteral(uint64_t value, size_t line) {
	auto node = makeNode(ExpressionKind::IntLiteral, line);
	node->intValue = value;
	return node;
}

void setHeight(Expression& node) {
	uint32_t tallest = 0;
	if (node.left) tallest = std::max(tallest, node.left->height);
	if (node.right) tallest = std::max(tallest, node.right->height);
	for (const ExpressionPtr& argument: node.arguments) tallest = std::max(tallest, argument->height);
	for (const InitializerElement& element: node.elements) tallest = std::max(tallest, element.value->height);
	node.height = tallest + 1;
}

ExpressionPtr makeBinary(BinaryOperator op, ExpressionPtr left, ExpressionPtr right, size_t line) {
	auto node = makeNode(ExpressionKind::Binary, line);
	node->binaryOperator = op;
	node->left = std::move(left);
	node->right = std::move(right);
	setHeight(*node);
	return node;
}

// base[offset]: the element a pointer local points at, written as the array access the array paths lower.
ExpressionPtr makeElement(const std::string& base, ExpressionPtr offset, size_t line) {
	auto node = makeNode(ExpressionKind::Index, line);
	node->left = makeIdentifier(base, line);
	node->arguments.push_back(std::move(offset));
	setHeight(*node);
	return node;
}

ExpressionPtr makeLong(ExpressionPtr expr, size_t line) {
	auto cast = makeNode(ExpressionKind::Construct, line);
	Type longType;
	longType.scalar = ScalarKind::Long;
	cast->constructType = longType;
	cast->convertsOnly = true;
	cast->arguments.push_back(std::move(expr));
	setHeight(*cast);
	return cast;
}

bool isComparison(BinaryOperator op) {
	switch (op) {
		case BinaryOperator::Less: case BinaryOperator::LessEqual: case BinaryOperator::Greater:
		case BinaryOperator::GreaterEqual: case BinaryOperator::Equal: case BinaryOperator::NotEqual:
			return true;
		default: return false;
	}
}

} // namespace

// A one-dimensional array in the function's own storage (a thread local, a threadgroup variable or a
// threadgroup argument) or at file scope in the constant address space, which a pointer of that space can
// point into.
bool Emitter::isPointerBaseArray(const Binding& binding) const {
	return binding.pointerBase.empty() && binding.isPointer && !binding.isBuffer
		&& binding.bufferPointeeType == InvalidId
		&& (binding.storageClass == spirv::StorageClass::Function
			|| binding.storageClass == spirv::StorageClass::Workgroup
			|| binding.storageClass == spirv::StorageClass::Private)
		&& binding.pointeeMsl.arrayRank() == 1 && !binding.pointeeMsl.isStdArray;
}

// A whole variable of the function's own or threadgroup storage that is not an array: "&x" points at it.
bool Emitter::isSingleVariable(const Binding& binding) const {
	return binding.pointerBase.empty() && binding.isPointer && !binding.isBuffer && !binding.isAddress
		&& !binding.elementPointer && binding.bufferPointeeType == InvalidId && binding.leadingLanes == 0
		&& (binding.storageClass == spirv::StorageClass::Function
			|| binding.storageClass == spirv::StorageClass::Workgroup)
		&& !binding.pointeeMsl.arrayLength && !binding.pointeeMsl.isPointer && !binding.resourceStruct
		&& binding.pointeeMsl.addressSpace != AddressSpace::Constant
		&& binding.pointeeMsl.resource == ResourceKind::None;
}

const Binding* Emitter::arrayPointerBinding(const Expression& expression) const {
	switch (expression.kind) {
		case ExpressionKind::Call: {
			std::string method;
			if (!isImageblockCall(expression, &method) || method != "data") return nullptr;
			return &_bindings.at(expression.left->left->name);
		}
		case ExpressionKind::Identifier: {
			if (expression.fileScope) return nullptr;
			const auto found = _bindings.find(expression.name);
			if (found == _bindings.end()) return nullptr;
			if (!found->second.pointerBase.empty() || isPointerBaseArray(found->second)) {
				return &found->second;
			}
			return nullptr;
		}
		case ExpressionKind::Unary:
			if (expression.unaryOperator == UnaryOperator::AddressOf && expression.left
				&& expression.left->kind == ExpressionKind::Index && expression.left->left) {
				return arrayPointerBinding(*expression.left->left);
			}
			if (expression.unaryOperator == UnaryOperator::AddressOf && expression.left
				&& expression.left->kind == ExpressionKind::Identifier && !expression.left->fileScope) {
				const auto found = _bindings.find(expression.left->name);
				return found != _bindings.end() && (found->second.atomicReference || isSingleVariable(found->second))
					? &found->second : nullptr;
			}
			return isStep(expression.unaryOperator) && expression.left
				? arrayPointerBinding(*expression.left) : nullptr;
		case ExpressionKind::Binary:
			if (expression.binaryOperator != BinaryOperator::Add
				&& expression.binaryOperator != BinaryOperator::Subtract) {
				return nullptr;
			}
			if (const Binding* left = expression.left ? arrayPointerBinding(*expression.left) : nullptr) {
				return left;
			}
			return expression.binaryOperator == BinaryOperator::Add && expression.right
				? arrayPointerBinding(*expression.right) : nullptr;
		case ExpressionKind::Conditional:
			return expression.arguments.size() == 2
				? arrayPointerBinding(*expression.arguments[0]) : nullptr;
		default:
			return nullptr;
	}
}

// A pointer argument of a helper or atomic call stays as written: the callee reads its array and offset
// itself. The rewrite and the scan that starts it have to agree, or emitExpression re-enters forever.
bool Emitter::keepsPointerArgument(const Expression& call, const Expression& argument) {
	return call.kind == ExpressionKind::Call && call.left->kind == ExpressionKind::Identifier
		&& (isAtomicFunction(builtinCalleeName(call.left->name)) || !helpersCalled(call).empty())
		&& arrayPointerValue(argument, true).has_value();
}

bool Emitter::mentionsArrayPointer(const Expression& expression) {
	std::string imageblockMethod;
	if (isImageblockCall(expression, &imageblockMethod) && imageblockMethod == "data") return true;
	if (expression.kind == ExpressionKind::Identifier && !expression.fileScope) {
		const auto found = _bindings.find(expression.name);
		return found != _bindings.end() && !found->second.pointerBase.empty();
	}
	if (expression.left && mentionsArrayPointer(*expression.left)) return true;
	if (expression.right && mentionsArrayPointer(*expression.right)) return true;
	for (const ExpressionPtr& arg: expression.arguments) {
		if (mentionsArrayPointer(*arg) && !keepsPointerArgument(expression, *arg)) return true;
	}
	for (const InitializerElement& el: expression.elements) if (mentionsArrayPointer(*el.value)) return true;
	return false;
}

// The pointer an expression is, as the array it points into and the element offset: a pointer local, &a[i],
// an array (when allowArray: it decays), p + n, n + p, p - n, p++ and the like, and a conditional of two
// of them. Not a pointer: nullopt.
std::optional<Emitter::ArrayPointerValue> Emitter::arrayPointerValue(const Expression& expression,
	bool allowArray) {
	const size_t line = expression.line;
	switch (expression.kind) {
		case ExpressionKind::Call: {
			std::string method;
			if (!isImageblockCall(expression, &method) || method != "data" || expression.arguments.size() != 1) {
				return std::nullopt;
			}
			auto offset = makeNode(ExpressionKind::Call, line);
			offset->left = makeIdentifier(kImageblockOffsetCallee, line);
			offset->arguments.push_back(cloneExpression(*expression.arguments.front()));
			setHeight(*offset);
			return ArrayPointerValue { expression.left->left->name, std::move(offset), false };
		}
		case ExpressionKind::Identifier: {
			if (expression.fileScope) return std::nullopt;
			const auto found = _bindings.find(expression.name);
			if (found == _bindings.end()) return std::nullopt;
			const Binding& binding = found->second;
			if (!binding.pointerBase.empty()) {
				return ArrayPointerValue { binding.pointerBase,
					binding.pointerOffset.empty() ? nullptr : makeIdentifier(binding.pointerOffset, line),
					binding.readOnly };
			}
			if (allowArray && isPointerBaseArray(binding)) {
				return ArrayPointerValue { expression.name, makeLiteral(0, line), binding.readOnly };
			}
			return std::nullopt;
		}
		case ExpressionKind::Unary: {
			if (expression.unaryOperator == UnaryOperator::AddressOf) {
				const Expression& element = *expression.left;
				if (element.kind == ExpressionKind::Identifier && !element.fileScope) {
					const auto found = _bindings.find(element.name);
					if (found == _bindings.end()) return std::nullopt;
					if (found->second.atomicReference && !found->second.pointerBase.empty()) {
						return arrayPointerValue(element, false);
					}
					if (!isSingleVariable(found->second)) return std::nullopt;
					return ArrayPointerValue { element.name, nullptr, found->second.readOnly };
				}
				if (element.kind != ExpressionKind::Index || element.isDereference
					|| element.arguments.size() != 1) {
					return std::nullopt;
				}
				auto inner = arrayPointerValue(*element.left, true);
				if (!inner || !inner->offset) return std::nullopt;
				inner->offset = makeBinary(BinaryOperator::Add, std::move(inner->offset),
					integerStep(*element.arguments[0]), line);
				return inner;
			}
			if (isStep(expression.unaryOperator) && expression.left->kind == ExpressionKind::Identifier
				&& !expression.left->fileScope) {
				const auto found = _bindings.find(expression.left->name);
				if (found == _bindings.end() || found->second.pointerBase.empty()) return std::nullopt;
				if (found->second.pointerOffset.empty()) {
					rejectSinglePointerStep(expression.left->name);
				}
				if (found->second.pointerConst) {
					throw CompileError("cannot step the pointer \"" + expression.left->name + "\", which is const");
				}
				auto step = makeNode(ExpressionKind::Unary, line);
				step->unaryOperator = expression.unaryOperator;
				step->left = makeIdentifier(found->second.pointerOffset, line);
				setHeight(*step);
				return ArrayPointerValue { found->second.pointerBase, std::move(step), found->second.readOnly };
			}
			return std::nullopt;
		}
		case ExpressionKind::Binary: {
			if (expression.binaryOperator != BinaryOperator::Add
				&& expression.binaryOperator != BinaryOperator::Subtract) {
				return std::nullopt;
			}
			auto left = arrayPointerValue(*expression.left, true);
			auto right = arrayPointerValue(*expression.right, true);
			if ((left && !left->offset) || (right && !right->offset)) {
				return std::nullopt;
			}
			if (left && !right) {
				left->offset = makeBinary(expression.binaryOperator, std::move(left->offset),
					integerStep(*expression.right), line);
				return left;
			}
			if (right && !left && expression.binaryOperator == BinaryOperator::Add) {
				right->offset = makeBinary(BinaryOperator::Add, integerStep(*expression.left),
					std::move(right->offset), line);
				return right;
			}
			return std::nullopt;
		}
		case ExpressionKind::Conditional: {
			auto yes = arrayPointerValue(*expression.arguments[0], true);
			auto no = arrayPointerValue(*expression.arguments[1], true);
			if (!yes || !no || !yes->offset || !no->offset) return std::nullopt;
			requireSamePointerBase(*yes, *no, "the two arms of a conditional");
			auto chosen = makeNode(ExpressionKind::Conditional, line);
			chosen->left = rewriteCondition(*expression.left);
			chosen->arguments.push_back(std::move(yes->offset));
			chosen->arguments.push_back(std::move(no->offset));
			setHeight(*chosen);
			yes->offset = std::move(chosen);
			if (!yes->readOnly && no->readOnly) {
				yes->base = no->base;
				yes->readOnly = true;
			}
			return yes;
		}
		default:
			return std::nullopt;
	}
}

const Expression& Emitter::withoutReference(const Expression& expression) const {
	if (expression.kind == ExpressionKind::Unary && expression.unaryOperator == UnaryOperator::AddressOf) {
		if (const Binding* named = findBinding(*expression.left); named && named->atomicReference) {
			return *expression.left;
		}
	}
	return expression;
}

const Expression& Emitter::atomicPointerTo(const Expression& place) {
	if (const Binding* named = findBinding(place); named && named->atomicReference) {
		return place;
	}
	if (place.kind == ExpressionKind::Index && place.isDereference) {
		return *place.left;
	}
	auto address = makeNode(ExpressionKind::Unary, place.line);
	address->unaryOperator = UnaryOperator::AddressOf;
	address->left = cloneExpression(place);
	setHeight(*address);
	_loweredPointerExpressions.push_back(std::move(address));
	return *_loweredPointerExpressions.back();
}

void Emitter::requireSamePointerBase(const ArrayPointerValue& first, const ArrayPointerValue& second,
	const std::string& what) {
	const auto a = _bindings.find(first.base);
	const auto b = _bindings.find(second.base);
	if (a == _bindings.end() || b == _bindings.end() || a->second.id != b->second.id) {
		throw CompileError(what + " point into different arrays, which is not lowered: a pointer local names "
			"one array, fixed where it is declared, and Vulkan cannot hold a pointer in a variable");
	}
}

// A store through a pointer to const is refused where the pointer is.
void Emitter::requireStorableThroughPointer(const Expression& target) {
	for (const Expression* cur = &target;
		cur->kind == ExpressionKind::Index || cur->kind == ExpressionKind::Member;
		cur = cur->left.get()) {
		if (cur->kind == ExpressionKind::Index || cur->isArrow) {
			if (const auto pointer = arrayPointerValue(*cur->left, false)) {
				if (pointer->readOnly) throw CompileError("cannot assign through a pointer to const");
				return;
			}
		}
	}
}

ExpressionPtr Emitter::arrayPointerTruth(const Expression& expression) {
	// A reference to an atomic is held as a pointer and is not one in the source.
	if (expression.kind == ExpressionKind::Identifier) {
		if (const Binding* named = findBinding(expression); named && named->atomicReference) {
			return nullptr;
		}
	}
	auto value = arrayPointerValue(expression, true);
	if (!value) {
		return nullptr;
	}
	auto truth = makeNode(ExpressionKind::BoolLiteral, expression.line);
	truth->boolValue = true;
	if (!value->offset || !hasSideEffects(expression)) {
		return truth;
	}
	auto comma = makeNode(ExpressionKind::Comma, expression.line);
	comma->left = std::move(value->offset);
	comma->right = std::move(truth);
	setHeight(*comma);
	return comma;
}

// An operand that converts to bool: a pointer is its truth, anything else is rewritten as usual.
ExpressionPtr Emitter::rewriteCondition(const Expression& expression) {
	ExpressionPtr truth = arrayPointerTruth(expression);
	return truth ? std::move(truth) : rewriteArrayPointers(expression, false);
}

// A copy of the expression with each use of an array pointer local replaced by the array access it stands
// for: p[i] and *p are base[off + i] and base[off], p->m is base[off].m, p = q and p += n are the same on
// the offsets, and p == q compares them. discarded: the value is not used, which is all p++ is allowed in.
ExpressionPtr Emitter::rewriteArrayPointers(const Expression& expression, bool discarded) {
	const size_t line = expression.line;
	switch (expression.kind) {
		case ExpressionKind::Identifier:
			if (!expression.fileScope) {
				const auto found = _bindings.find(expression.name);
				if (found != _bindings.end() && !found->second.pointerBase.empty()) {
					throw CompileError("the pointer \"" + expression.name + "\" is used as a value, which is not "
						"lowered: a thread or threadgroup pointer local can be indexed, dereferenced, stepped, "
						"compared, passed to a helper and assigned a pointer into its own array, but not returned "
						"or stored");
				}
			}
			break;
		case ExpressionKind::Index:
			if (auto pointer = arrayPointerValue(*expression.left, false)) {
				if (!pointer->offset) {
					// *p and p[0] of a pointer to a single variable are that variable.
					if (expression.arguments.size() != 1 || literalIndex(*expression.arguments[0]) != 0) {
						rejectSinglePointerStep(expression.left->kind == ExpressionKind::Identifier
							? expression.left->name : pointer->base);
					}
					return makeIdentifier(pointer->base, line);
				}
				if (expression.arguments.size() != 1) {
					throw CompileError("expected exactly one index, found "
						+ std::to_string(expression.arguments.size()));
				}
				const Expression& at = *expression.arguments[0];
				ExpressionPtr offset = expression.isDereference && at.kind == ExpressionKind::IntLiteral
					&& at.intValue == 0 ? std::move(pointer->offset)
					: makeBinary(BinaryOperator::Add, std::move(pointer->offset), rewriteArrayPointers(at, false), line);
				return makeElement(pointer->base, std::move(offset), line);
			}
			break;
		case ExpressionKind::Member:
			if (expression.isArrow) {
				if (auto pointer = arrayPointerValue(*expression.left, false)) {
					auto member = makeNode(ExpressionKind::Member, line);
					member->memberName = expression.memberName;
					member->left = pointer->offset ? makeElement(pointer->base, std::move(pointer->offset), line)
						: makeIdentifier(pointer->base, line);
					setHeight(*member);
					return member;
				}
			}
			break;
		case ExpressionKind::Binary: {
			if (expression.binaryOperator == BinaryOperator::LogicalAnd
				|| expression.binaryOperator == BinaryOperator::LogicalOr) {
				return makeBinary(expression.binaryOperator, rewriteCondition(*expression.left),
					rewriteCondition(*expression.right), line);
			}
			if (expression.binaryOperator == BinaryOperator::Equal
				|| expression.binaryOperator == BinaryOperator::NotEqual) {
				const bool rightNull = isNullPointerConstant(*expression.right);
				if (rightNull || isNullPointerConstant(*expression.left)) {
					if (ExpressionPtr truth = arrayPointerTruth(rightNull ? *expression.left : *expression.right)) {
						if (expression.binaryOperator == BinaryOperator::NotEqual) {
							return truth;
						}
						auto negated = makeNode(ExpressionKind::Unary, line);
						negated->unaryOperator = UnaryOperator::Not;
						negated->left = std::move(truth);
						setHeight(*negated);
						return negated;
					}
				}
			}
			const bool compare = isComparison(expression.binaryOperator);
			if (!compare && expression.binaryOperator != BinaryOperator::Subtract) break;
			auto left = arrayPointerValue(*expression.left, true);
			auto right = arrayPointerValue(*expression.right, true);
			if (!left && !right) break;
			if ((left && !left->offset) || (right && !right->offset)) {
				throw CompileError("comparing or subtracting a pointer to a single variable is not lowered");
			}
			if (left && right) {
				requireSamePointerBase(*left, *right, compare ? "the two sides of a pointer comparison"
					: "the two sides of a pointer difference");
				if (compare) {
					return makeBinary(expression.binaryOperator, std::move(left->offset), std::move(right->offset),
						line);
				}
				return makeBinary(BinaryOperator::Subtract,
					makeLong(std::move(left->offset), line),
					makeLong(std::move(right->offset), line), line);
			}
			if (compare) {
				throw CompileError("a pointer into an array is compared with another pointer into it, and with "
					"nullptr or a literal 0 by == and != only");
			}
			break;
		}
		case ExpressionKind::Assign:
			if (expression.left->kind == ExpressionKind::Identifier && !expression.left->fileScope) {
				const auto found = _bindings.find(expression.left->name);
				if (found != _bindings.end() && !found->second.pointerBase.empty()) {
					const Binding& pointer = found->second;
					// Its value is the pointer, and the int assignment below would give the offset.
					if (!discarded) {
						throw CompileError("the pointer \"" + expression.left->name + "\" is used as a value, which is "
							"not lowered for an assignment to it; assign it in a statement of its own");
					}
					if (pointer.pointerOffset.empty()) {
						rejectSinglePointerStep(expression.left->name);
					}
					// Its value is the pointer, and the int assignment below would give the offset.
					if (!discarded) {
						throw CompileError("the pointer \"" + expression.left->name + "\" is used as a value, which is "
							"not lowered for an assignment to it; assign it in a statement of its own");
					}
					if (pointer.pointerConst) {
						throw CompileError("cannot assign to the pointer \"" + expression.left->name
							+ "\", which is const");
					}
					auto assign = makeNode(ExpressionKind::Assign, line);
					assign->left = makeIdentifier(pointer.pointerOffset, line);
					assign->compoundOperator = expression.compoundOperator;
					if (!expression.compoundOperator) {
						auto value = arrayPointerValue(*expression.right, true);
						if (isNullPointerConstant(*expression.right)) {
							throw CompileError("a null thread or threadgroup pointer is not lowered: the pointer \""
								+ expression.left->name + "\" cannot be assigned nullptr or 0");
						}
						if (!value) {
							throw CompileError("the pointer \"" + expression.left->name + "\" is assigned something "
								"that is not a pointer into an array (&a[i], a, p + n, or a pointer local); that is "
								"not lowered");
						}
						const ArrayPointerValue own { pointer.pointerBase, nullptr, pointer.readOnly };
						requireSamePointerBase(own, *value, "the pointer \"" + expression.left->name
							+ "\" and the value assigned to it");
						if (value->readOnly && !pointer.readOnly) {
							throw CompileError("cannot assign a pointer to const to the pointer \""
								+ expression.left->name + "\", which is to non-const");
						}
						assign->right = std::move(value->offset);
					} else if (*expression.compoundOperator == BinaryOperator::Add
						|| *expression.compoundOperator == BinaryOperator::Subtract) {
						assign->right = integerStep(*expression.right);
					} else {
						throw CompileError("only = += and -= apply to the pointer \"" + expression.left->name + "\"");
					}
					setHeight(*assign);
					return assign;
				}
			}
			requireStorableThroughPointer(*expression.left);
			break;
		case ExpressionKind::Conditional: {
			// The arms of a conditional whose value is dropped are dropped with it.
			ExpressionPtr chosen = cloneExpression(expression);
			chosen->left = rewriteCondition(*expression.left);
			for (size_t i = 0; i < expression.arguments.size(); ++i) {
				chosen->arguments[i] = rewriteArrayPointers(*expression.arguments[i], discarded);
			}
			setHeight(*chosen);
			return chosen;
		}
		case ExpressionKind::Construct:
			if (isBoolConversion(expression) || isVoidCast(expression)) {
				ExpressionPtr converted = cloneExpression(expression);
				converted->arguments[0] = isVoidCast(expression)
					? rewriteArrayPointers(*expression.arguments[0], true) : rewriteCondition(*expression.arguments[0]);
				setHeight(*converted);
				return converted;
			}
			break;
		case ExpressionKind::Unary:
			if (expression.unaryOperator == UnaryOperator::Not) {
				ExpressionPtr negated = cloneExpression(expression);
				negated->left = rewriteCondition(*expression.left);
				setHeight(*negated);
				return negated;
			}
			if (isStep(expression.unaryOperator)) {
				if (expression.left->kind == ExpressionKind::Identifier && !expression.left->fileScope) {
					const auto found = _bindings.find(expression.left->name);
					if (found != _bindings.end() && !found->second.pointerBase.empty()) {
						if (!discarded) {
							throw CompileError("the value of \"" + expression.left->name + "\" stepped is a pointer "
								"used outside a dereference, index or comparison, which is not lowered");
						}
						return std::move(arrayPointerValue(expression, false)->offset);
					}
				}
				requireStorableThroughPointer(*expression.left);
			}
			break;
		case ExpressionKind::Comma: {
			auto comma = makeNode(ExpressionKind::Comma, line);
			comma->left = rewriteArrayPointers(*expression.left, true);
			comma->right = rewriteArrayPointers(*expression.right, discarded);
			setHeight(*comma);
			return comma;
		}
		default:
			break;
	}
	ExpressionPtr copy = cloneExpression(expression);
	if (expression.left) copy->left = rewriteArrayPointers(*expression.left, false);
	if (expression.right) copy->right = rewriteArrayPointers(*expression.right, false);
	for (size_t i = 0; i < expression.arguments.size(); ++i) {
		if (keepsPointerArgument(expression, *expression.arguments[i])) continue;
		copy->arguments[i] = rewriteArrayPointers(*expression.arguments[i], false);
	}
	for (size_t i = 0; i < expression.elements.size(); ++i)
		copy->elements[i].value = rewriteArrayPointers(*expression.elements[i].value, false);
	setHeight(*copy);
	return copy;
}

// &a[2] - a, or two pointers into one array held in no local: the difference of their element offsets.
const Expression* Emitter::arrayPointerDifference(const Expression& expression) {
	auto left = arrayPointerValue(*expression.left, true);
	auto right = left ? arrayPointerValue(*expression.right, true) : std::nullopt;
	if (!left || !right || !left->offset || !right->offset) {
		return nullptr;
	}
	requireSamePointerBase(*left, *right, "the two sides of a pointer difference");
	_loweredPointerExpressions.push_back(makeBinary(BinaryOperator::Subtract,
		makeLong(std::move(left->offset), expression.line),
		makeLong(std::move(right->offset), expression.line), expression.line));
	return _loweredPointerExpressions.back().get();
}

void Emitter::rejectSinglePointerStep(const std::string& name) {
	throw CompileError("a pointer to a single variable (\"" + name + "\") reaches that variable as *p, p[0] or "
		"p->m; indexing, stepping or reassigning it is not lowered");
}

ExpressionPtr Emitter::integerStep(const Expression& operand) {
	ExpressionPtr step = rewriteArrayPointers(operand, false);
	step->requireInteger = true;
	return step;
}

const Expression* Emitter::lowerArrayPointers(const Expression& expression, bool discarded) {
	if (_arrayPointerLocals == 0 || !mentionsArrayPointer(expression)) return nullptr;
	_loweredPointerExpressions.push_back(rewriteArrayPointers(expression, discarded));
	return _loweredPointerExpressions.back().get();
}

// A thread or threadgroup pointer local. Vulkan cannot keep a Function or Workgroup pointer in a variable, so
// the pointer is two compile-time facts: the array it points into, fixed here, and an int offset variable that
// moves. rewriteArrayPointers turns each use into an access on the array.
void Emitter::declareArrayPointerLocal(const VariableDeclaration& declaration, const Type& declared) {
	const std::string quoted = "\"" + declaration.name + "\"";
	if (declared.arrayLength || !declared.innerArrayLengths.empty()) {
		throw CompileError("an array of pointers (" + quoted + ") is not lowered yet");
	}
	if (!declaration.initializer) {
		throw CompileError("the pointer " + quoted + " has no initialiser: a thread or threadgroup pointer "
			"local names its array where it is declared, so it is lowered with one (&a[i], a, a + n)");
	}
	if (isNullPointerConstant(*declaration.initializer)) {
		throw CompileError("a null thread or threadgroup pointer is not lowered: the pointer " + quoted
			+ " cannot be initialised with nullptr or 0");
	}
	auto value = arrayPointerValue(*declaration.initializer, true);
	if (!value) {
		throw CompileError("the initialiser of the pointer " + quoted + " is not a pointer into an array in the "
			"function's own storage (&a[i], a, a + n), to a whole variable (&x) or another such pointer local; "
			"that is not lowered");
	}
	const Binding array = _bindings.at(value->base);
	const bool threadgroup = array.storageClass == spirv::StorageClass::Workgroup;
	const bool constant = array.storageClass == spirv::StorageClass::Private;
	const AddressSpace space = threadgroup ? AddressSpace::Threadgroup
		: constant ? AddressSpace::Constant : AddressSpace::Thread;
	if ((declared.addressSpace != AddressSpace::None || (constant && !declared.isAuto))
		&& declared.addressSpace != space) {
		throw CompileError("the pointer " + quoted + " is in the " + addressSpaceName(declared.addressSpace)
			+ " address space, but points into " + addressSpaceName(space)
			+ " memory, and Metal does not convert between address spaces");
	}
	Type element = array.pointeeMsl;
	element.dropOuterDimension();
	if (!declared.isAuto) {
		const auto plain = [](Type t) {
			t.isConst = t.isPointer = t.isPointerConst = false;
			t.addressSpace = AddressSpace::None;
			if (!t.enumName.empty()) {
				t.namedType = t.enumName;
			}
			return typeName(t);
		};
		if (plain(declared) != plain(element)) {
			throw CompileError("the pointer " + quoted + " points at " + plain(declared) + ", and the array it is "
				"given holds " + plain(element));
		}
		if (value->readOnly && !declared.isConst && !constant) {
			throw CompileError(array.readOnly
				? "the pointer " + quoted + " is to non-const, but is given a const array"
				: "cannot initialize a pointer to non-const (" + quoted + ") from a pointer to const");
		}
	}
	const bool readOnly = declared.isAuto || constant ? value->readOnly : declared.isConst;
	if (value->base.front() != '<' || (readOnly && !array.readOnly)) {
		const std::string alias = std::string(readOnly ? "<const array " : "<array ")
			+ std::to_string(_arrayPointerLocals) + " of " + value->base + ">";
		Binding aliasBinding = array;
		aliasBinding.readOnly = readOnly;
		aliasBinding.pointeeMsl.isConst = aliasBinding.pointeeMsl.isConst || readOnly;
		_bindings[alias] = aliasBinding;
		value->base = alias;
	}
	const Id offset = value->offset
		? convertImplicit(emitExpression(*value->offset), _types.scalar(ScalarKind::Int)) : InvalidId;
	bindPointer(declaration.name, value->base, element, offset, readOnly, declared.isPointerConst);
}

// A thread or threadgroup pointer: the array binding it points into and an int variable holding its element
// offset, or, with no offset, the single variable it points at.
void Emitter::bindPointer(const std::string& name, const std::string& base, const Type& element, Id offset,
	bool readOnly, bool pointerConst) {
	Binding bound;
	bound.pointerBase = base;
	if (offset != InvalidId) {
		Type intType;
		intType.scalar = ScalarKind::Int;
		const Id intId = _types.scalar(ScalarKind::Int);
		const Id variable = _builder.emitDeclTyped(spirv::OpVariable,
			_types.pointer(spirv::StorageClass::Function, intId),
			{ static_cast<uint32_t>(spirv::StorageClass::Function) });
		bound.pointerOffset = "<offset " + std::to_string(_arrayPointerLocals) + " of " + name + ">";
		bindLocal(bound.pointerOffset, variable, intId, intType);
		_builder.emit(spirv::OpStore, { variable, offset });
	}
	bound.readOnly = readOnly;
	bound.pointerConst = pointerConst;
	bound.pointeeMsl = element;
	bound.pointeeMsl.isPointer = true;
	bound.pointeeMsl.isConst = readOnly;
	_bindings[name] = bound;
	++_arrayPointerLocals;
}

} // namespace mslc
