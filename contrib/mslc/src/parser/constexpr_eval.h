#pragma once

// Constant evaluation of calls of constexpr functions (C++17 [expr.const], [dcl.constexpr]): an interpreter of the
// parsed bodies, whose arithmetic is that of constant folding (sema/fold_scalar.cpp). It evaluates scalars and
// enums only; a vector, array, struct, pointer or reference in a body is refused.
// The members are defined in constexpr_expr.cpp, constexpr_calls.cpp and constexpr_stmts.cpp, and the parser's
// uses of the evaluator in constexpr_fold.cpp.

#include "sema/internal.h"
#include "translation_budget.h"

namespace mslc {

// A failure to evaluate. "unsupported" marks a form mslc does not evaluate, as against one that C++ says is no
// constant expression.
class EvalError: public CompileError {
public:
	EvalError(const std::string& what, bool unsupported, bool named = false)
		: CompileError(what), unsupported(unsupported), named(named) {}
	bool unsupported;
	bool named; // the message already says which function
};

inline EvalError notConstant(const std::string& what) { return EvalError(what, false); }
inline EvalError unsupported(const std::string& what) { return EvalError(what, true); }

// Limits that stop a loop or a recursion with no end: statements and expressions evaluated in the file, calls
// active, and
// levels of the evaluator's own recursion, which keeps its stack within what the emitter already uses.
constexpr uint32_t kMaxSteps = 1u << 22;
constexpr uint32_t kMaxCallDepth = 512;
constexpr uint32_t kMaxNesting = 4000;

inline bool isScalarValueType(const Type& type) {
	return !type.isPointer && !type.arrayLength && type.vectorWidth == 0 && type.vectorWidthParam.empty()
		&& !type.isMatrix() && type.namedType.empty() && type.resource == ResourceKind::None && !type.isAtomic
		&& type.scalar != ScalarKind::Void;
}

inline bool isVectorType(const Type& type) {
	return !type.isPointer && !type.arrayLength && (type.vectorWidth > 1 || type.isMatrix());
}

class Parser::ConstexprEvaluator {
public:
	explicit ConstexprEvaluator(const Parser& parser): parser(parser) {}

	// The value of an expression where it is written, or an EvalError.
	ScalarValue run(const Expression& expression);

	// The value an initialiser gives an object of a scalar type.
	ScalarValue initial(const Expression& initializer, ScalarKind kind, const std::string& enumName);

	// The type an expression has, as a value with none, or nothing when this does not work it out.
	std::optional<ScalarValue> kindOf(const Expression& expression);

private:
	struct Local {
		ScalarKind kind = ScalarKind::Void;
		std::string enumName;
		std::optional<ScalarValue> value;
		// For the initialiser of a named constant: the constant of a block that this name is, or none when the
		// block's name is no constant.
		std::shared_ptr<NamedConstant> constant;
		bool outside = false;
		bool isConst = false;
	};
	// One active call or initialiser of a named constant: its scopes, innermost last, the declaration order its
	// body can call up to, and the type it returns.
	struct Frame {
		std::vector<std::map<std::string, Local>> scopes;
		size_t order = SIZE_MAX;
		const Type* result = nullptr;
	};
	struct Resolved {
		const FunctionDecl* definition = nullptr;
		bool isConstexpr = false;
	};
	enum class Flow { Normal, Break, Continue, Return };

	class Guard {
		ConstexprEvaluator& evaluator;
		TranslationBudget::Nesting budgetNesting { "constant evaluation" };
	public:
		explicit Guard(ConstexprEvaluator& owner): evaluator(owner) {
			if (evaluator.nesting >= kMaxNesting) {
				throw notConstant("constant evaluation is nested too deeply (a recursion without end?)");
			}
			if (++*evaluator.parser._constantSteps > kMaxSteps) {
				throw notConstant("constant evaluation takes too many steps (a loop or a recursion without end?)");
			}
			++evaluator.nesting;
		}
		~Guard() { --evaluator.nesting; }
		Guard(const Guard&) = delete;
		Guard& operator=(const Guard&) = delete;
	};

	const Parser& parser;
	std::vector<Frame> frames;
	ScalarValue returned;
	uint32_t nesting = 0;

	static FoldedConstant folded(const ScalarValue& value) {
		if (value.kind == ScalarKind::Void) {
			throw notConstant("a void value is used");
		}
		FoldedConstant constant;
		constant.scalar = value.kind;
		constant.integer = value.integer;
		constant.number = value.number;
		constant.boolean = value.integer != 0;
		return constant;
	}

	static ScalarValue scalar(const FoldedConstant& constant) {
		const bool isBool = constant.scalar == ScalarKind::Bool;
		return {constant.scalar, isBool ? uint64_t{constant.boolean} : constant.integer, constant.number, {}};
	}

	// Runs one operation of the folder, turning what it refuses into an EvalError.
	template <typename Operation> static ScalarValue fold(const char* domain, Operation operation) {
		bool domainError = false;
		FoldedConstant result;
		try {
			result = operation(domainError);
		} catch (const CompileError& error) {
			throw EvalError(error.what(), !domainError && std::string_view(error.what()).find("divides by zero")
				== std::string_view::npos);
		}
		if (domainError) {
			throw notConstant(domain);
		}
		return scalar(result);
	}

	static ScalarValue convert(const ScalarValue& value, ScalarKind to) {
		const FoldedConstant constant = folded(value);
		return fold("a conversion out of range", [&](bool& error) { return foldScalarConversion(constant, to, error); });
	}

	static bool truth(const ScalarValue& value) {
		if (value.kind == ScalarKind::Void) {
			throw notConstant("a void value is used");
		}
		return isFloatKind(value.kind) ? value.number != 0.0 : value.integer != 0;
	}

	bool scopedEnum(const std::string& name) const { return !name.empty() && parser._unit.scopedEnums.count(name) != 0; }

	// An implicit conversion, which takes no scoped enum out of its type and nothing into an enum.
	ScalarValue implicit(const ScalarValue& value, ScalarKind to, const std::string& enumName) const;

	// The value of a named constant, evaluated the first time it is read.
	ScalarValue named(NamedConstant& constant);

	ScalarValue binary(BinaryOperator op, const ScalarValue& left, const ScalarValue& right) const;

	Local* findLocal(const Expression& identifier);

	// A name that is not a local of the function being evaluated: at the place the expression is written, the
	// parser's blocks, and in any case the file's constants.
	ScalarValue global(const Expression& identifier);

	const ConstantIntArray* findArray(const Expression& element);

	ScalarValue eval(const Expression& expression);

	ScalarValue construct(const Expression& expression);

	Local& assigned(const Expression& target);

	ScalarValue initialOfTarget(const Expression& assignment);

	ScalarValue store(Local& target, const ScalarValue& value);

	ScalarValue unary(const Expression& expression);

	// The names a call's callee can stand for.
	static std::vector<std::string> calleeNames(const Expression& callee);

	// The instance of a function template that explicit arguments name, or null when they do not fit it.
	const FunctionDecl* instance(size_t index, const std::vector<TemplateArgument>& given) const;

	// How an argument converts to a parameter, lower being better: exact, promotion, conversion, splat.
	std::optional<int> rank(const ScalarValue& argument, const Type& parameter) const;

	// The library's overloads compete with a function where its names are visible beside it, as lowering checks.
	static void requireNoLibraryRival(const Expression& callee, const FunctionDecl& chosen,
		const std::vector<ScalarValue>& arguments);

	// Overload resolution of a call over the functions declared where it is made.
	Resolved resolve(const Expression& expression, const std::vector<ScalarValue>& arguments) const;

	ScalarValue call(const Expression& expression);

	ScalarValue invoke(const Resolved& resolved, std::vector<ScalarValue> arguments);

	void declare(const VariableDeclaration& declaration);

	Flow scoped(const Statement& statement);

	Flow exec(const Statement& statement);

	Flow execSwitch(const Statement& statement);
};

} // namespace mslc
