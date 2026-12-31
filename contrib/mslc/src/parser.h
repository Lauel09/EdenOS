#pragma once

#include "ast.h"

#include <array>
#include <cstdint>
#include <deque>
#include <exception>
#include <functional>
#include <initializer_list>
#include <map>
#include <set>
#include <string_view>
#include <utility>

namespace mslc {

// True when a name is one of MSL's builtin attribute or builtin function names.
// Exposed because whether such a name is an error depends on scope, which only
// the emitter knows: a parameter is free to be called "position".
bool isMSLBuiltinName(std::string_view name);

// Whether the Metal Standard Library's headers have a namespace ("metal", "metal::precise") and a name in it; a
// superset (see scripts/gen_stdlib_names.py). The scope "metal!" holds the functions and classes metal declares,
// which the emitter asks for the names that compete with a user's function.
struct StdlibLookup {
	bool scopeExists = false;
	bool hasName = false;
};
StdlibLookup stdlibLookup(std::string_view scope, std::string_view name);

struct ConstantInt {
	int64_t value;
	ScalarKind kind;
};

struct ConstantIntArray {
	std::vector<int64_t> values;
	ScalarKind kind;
};

struct EnumConstant {
	int64_t value;
	ScalarKind kind; // the underlying type of the enum it belongs to
	std::string owner; // the tag of that enum, one made up for it when it has none (isUnnamedEnum)
};

// A struct's static data member, member type, member function or enumerator, for a template that reaches the
// struct through a parameter and so may have been written, and have its names, before the struct was.
struct StructMember {
	std::optional<Type> alias;
	std::optional<ConstantInt> value;
	std::optional<ConstantIntArray> array;
	std::optional<EnumConstant> enumerator;
	// A static data member's declared type, which sizeof takes where its global is not at hand.
	std::optional<Type> object;
	// Member functions of this name: static ones, ones that take an object, and whether any is a template.
	bool staticFunction = false;
	bool objectFunction = false;
	bool functionTemplate = false;
};

// Prefixes "S::name" in the struct member table to record that S declares the name, for one that is not otherwise
// there (a field, a member enum) and that no lookup of the table then finds.
inline constexpr const char* kMemberNameKey = "<member> ";

// A template argument that makes a template's declaration ill-formed (an enable_if that is not
// satisfied). During overload resolution it removes that template from the candidates, as in C++
// (SFINAE); anywhere else it is an error like any other.
class SubstitutionFailure: public CompileError {
public:
	using CompileError::CompileError;
};

// One instance of a function template as an ordinary helper: the template's tokens re-parsed
// with the arguments bound, one per template parameter and in order. With withBody false only
// the signature is read, so that a call can be ranked before an instance is committed to.
// A CompileError says what in the template the subset does not lower. unit is what the template is part of,
// whose structs an argument may name although they were made after the template was read.
FunctionDecl instantiateTemplate(const FunctionTemplate& declaration,
	const std::vector<TemplateArgument>& arguments, bool withBody, const TranslationUnit& unit,
	const std::string& lambdaTag = std::string());

// Where the function parameter pack is among the parameters of the declarator "tokens" of "name", if anywhere.
// "pack" is the template parameter pack's name, which no other parameter may name.
std::optional<size_t> functionPackPosition(const std::vector<Token>& tokens, const std::string& name,
	const std::string& pack);
// How many elements the pack of "declaration" has for a call with these many explicit template arguments
// and arguments.
size_t packSizeFor(const FunctionTemplate& declaration, size_t given, size_t arguments);
// The template with its pack written out for "count" elements: an ordinary template. "templates" are the
// unit's, whose names a "<" opens an argument list after.
std::unique_ptr<FunctionTemplate> expandParameterPack(const FunctionTemplate& declaration, size_t count,
	const std::deque<FunctionTemplate>& templates);
constexpr size_t kMaxPackSize = 256;

// The default of template parameter "index", read under the arguments bound before it.
TemplateArgument templateDefault(const FunctionTemplate& declaration, size_t index,
	const std::vector<TemplateArgument>& bound);
// Whether a non-type template argument is a value its parameter's type can hold.
bool fitsNonTypeTemplateConstant(ScalarKind kind, int64_t value);

// A function template's instance names an instance of a class template that the file has not made. The
// parser that reads the instance cannot declare it, so compile parses again with the seed made up front.
class NeedClassInstance: public std::exception {
public:
	explicit NeedClassInstance(ClassInstanceSeed seed): seed(std::move(seed)) {}
	const char* what() const noexcept override { return "a class template instance is needed"; }
	ClassInstanceSeed seed;
};

// Parses an MSL token stream into a translation unit.
//
// The subset covers what the target corpus needs: struct declarations, kernel,
// vertex and fragment entry points, and the statement and expression forms
// those use. Anything outside it is a CompileError naming the construct, never
// a silent skip, so a caller cannot end up compiling a shader that quietly
// dropped a statement.
class Parser {
	std::vector<Token> _tokens;
	size_t _position = 0;
	TranslationUnit _unit;

	// Names the program has given a type with typedef, and the enums it declared.
	// An enum's constants are folded as they are read and spelled as integer
	// literals wherever they are used, so nothing after the parser sees them. The
	// enum types themselves are only remembered by name, so that using one as a
	// type is reported as what it is.
	std::map<std::string, Type> _typedefs;
	std::map<std::string, std::string> _enumTypes; // name or typedef name -> tag
	std::set<std::string> _forwardStructs; // struct tags declared without a definition
	// What the declarations of one tag, struct or class template, asked for: Apple requires an alignas on one
	// declaration to be on the definition too, and every alignas of a tag to agree.
	struct TagAlignment {
		// given, effective and attribute are of the declarations since the last dependent one (noteTagDeclaration).
		bool given = false; // some declaration had an alignas
		bool defined = false;
		bool definitionAligned = false; // the definition has an alignas or an aligned, its own or inherited
		uint32_t effective = 0; // the alignas value, 0 when ignored or none
		uint32_t attribute = 0; // the greatest __attribute__((aligned)) of its declarations
	};
	std::map<std::string, TagAlignment> _tagAlignments;
	// Whether each tag was declared with "union": a later declaration of it has to use the same keyword.
	std::map<std::string, bool> _tagIsUnion;
	void noteTagKind(const std::string& tag, bool isUnion);
	// "typedef struct Tag Name;" before Tag is defined: the name, by the tag it waits for.
	std::map<std::string, std::string> _pendingTypedefs;
	std::map<std::string, EnumConstant> _enumConstants;

	// A scalar value in constant evaluation; an integer or a bool in "integer", a float or a half in "number".
	struct ScalarValue {
		ScalarKind kind = ScalarKind::Void;
		uint64_t integer = 0;
		double number = 0.0;
		std::string enumName;
	};

	// A scalar constexpr, const integer or program-scope constant, which constant evaluation evaluates when it
	// first reads it.
	struct NamedConstant {
		ScalarKind kind = ScalarKind::Void;
		std::string enumName;
		bool isAuto = false;
		// Whether only the constexpr evaluator folds the initialiser.
		bool calls = false;
		std::shared_ptr<const Expression> initializer;
		// The names of blocks the initialiser reads, as they were at the declaration; null for one that is no
		// constant.
		std::map<std::string, std::shared_ptr<NamedConstant>> locals;
		std::optional<ScalarValue> value;
	};

	// A const or constexpr integer whose initialiser folded, so an array length may name it.
	// File-scope ones are kept by qualified name, local ones in the block that declares them.
	std::map<std::string, ConstantInt> _constantInts;
	// The file-scope constants that are or read a function constant, with the resource index each gives.
	std::map<std::string, std::optional<FunctionConstantIndex>> _constantIndexes;
	// The alignas of each file-scope variable declared with one, by qualified name.
	std::map<std::string, uint32_t> _globalAlignments;
	// A const or constexpr one-dimensional array of integers whose elements all folded, so a
	// constant expression may index it (an attribute index written xlt_remap[0]). Kept like
	// _constantInts: file-scope ones here, local ones in the block that declares them.
	std::map<std::string, ConstantIntArray> _constantIntArrays;
	// By qualified name, shared with every function template of the file.
	std::shared_ptr<StructMembers> _structMembers = std::make_shared<StructMembers>();
	// Whether "Struct::name", a member of a type that depends on a template parameter, is a static data member or
	// function, a member type or an enumerator, declaring it here if the names this parser started from are older
	// than the struct.
	bool findDependentMember(const std::string& name);
	// The struct whose body is being parsed, so an array length can tell a member from a constant.
	const StructDecl* _structBody = nullptr;
	// The type of a parameter is being parsed, where array<T, N> may hold textures or samplers.
	bool _resourceArrayParameter = false;
	std::map<std::string, ScalarKind> _enumUnderlying; // tag or anonymous typedef name -> underlying type
	ScalarKind _lastEnumUnderlying = ScalarKind::Int;
	std::string _lastEnumOwner;
	// The __attribute__((aligned)) of each enum declared with one, by tag or typedef name, and of the last enum read.
	std::map<std::string, uint32_t> _enumAligned;
	uint32_t _lastEnumAligned = 0;

	// Every file-scope name and what it names, so a typedef or an enum constant
	// that collides with another declaration is reported, as it is in Apple's
	// compiler, instead of the later one silently winning.
	std::map<std::string, std::string> _declared;
	// The second kind of a name declared as a tag and as a function or variable.
	std::map<std::string, std::string> _declaredBesideTag;

	// The namespaces the file declares. A declaration inside one is stored under
	// its qualified name, "A::B::x", in every table above, so a name lookup is a
	// string lookup and a clash is found by declareName as it is at file scope.
	// A scope is keyed by its qualified name, "" being the file; it holds the
	// namespaces a using directive named and the names a using declaration brought in.
	struct NamespaceScope {
		std::vector<std::string> directives;
		// The inline namespaces declared directly in this one: their members are this
		// scope's own for every lookup, not only through a directive.
		std::vector<std::string> inlines;
		// A name to what using declarations brought in under it: several functions
		// overload, so a call is resolved (or found ambiguous) where it is made.
		std::map<std::string, std::set<std::string>> declarations;
		// Standard library names a using declaration brought in, as "using metal::clamp;".
		std::map<std::string, std::set<std::string>> stdlibDeclarations;
	};
	std::vector<std::string> _namespacePath;
	std::set<std::string> _namespaces;
	std::map<std::string, std::string> _namespaceAliases;
	std::map<std::string, NamespaceScope> _scopes;

	// The blocks of the function being parsed, innermost last. A name maps to "" for
	// a local, which hides a file-scope name of that spelling, or to what a using
	// declaration in the block names. A block's using directives are searched as if
	// written in the function's namespace, and only while the block is open.
	struct BlockScope {
		std::map<std::string, std::string> names;
		std::map<std::string, std::string> aliases;
		std::map<std::string, ConstantInt> constants;
		std::map<std::string, ConstantIntArray> constantArrays;
		std::map<std::string, std::shared_ptr<NamedConstant>> values;
		// The declared type of each object whose type is final and sizeof can use; a name this block
		// declares without an entry here is one whose type is not known (auto, a resource).
		std::map<std::string, Type> objectTypes;
		// The parameters written "T (&a)[N]": their object type is the array, also where the name is template-dependent.
		std::set<std::string> arrayReferences;
		// The objects above that are references.
		std::set<std::string> references;
		// The alignas of each object declared with one, for alignof of its name.
		std::map<std::string, uint32_t> objectAlignments;
		std::vector<std::string> directives;
		// The "using T = type;" aliases written in this block, which leave _typedefs with it.
		std::vector<std::string> typedefs;
		// Set on the outermost block of a function body or a for body, whose names share a C++
		// scope with the enclosing parameters or init declaration.
		bool sharesEnclosingScope = false;
		// The locals whose declared type names no template parameter, no block name and no auto, so a
		// member call on one is not dependent. A local not listed here is taken as dependent.
		std::set<std::string> independent;
		// The locals declared with the injected class name of the enclosing class template: the call on one is not
		// dependent, but its fields have the types of the class's own members, which may be parameters.
		std::set<std::string> injected;
	};
	std::vector<BlockScope> _blocks;
	// How many structs and unions blocks have declared: each gets a key no other has.
	uint32_t _localTags = 0;

	// Levels of brackets, blocks and unbraced bodies the parser is inside, one
	// per recursive call. Each structured construct the emitter writes (an if, a
	// loop, the right operand of && or ||) needs at least one of them, so the cap
	// also keeps spirv-val's limit of 1023 nested constructs out of reach.
	uint32_t _nesting = 0;

public:
	// Apple's compiler stops at 256 of each of ( [ and { nested, so this is above
	// the 767 a program it accepts can reach. It is under spirv-val's 1023 and
	// leaves the parser's own stack a wide margin.
	static constexpr uint32_t kMaxNestingDepth = 1000;
	// Taller than any tree a source Apple accepts is likely to need, and a third
	// of what the emitter and the tree's destructor can recurse through on an
	// 8 MiB stack. Reached only by operators chained one after another, since
	// nesting is capped by kMaxNestingDepth.
	static constexpr uint32_t kMaxExpressionHeight = 4000;

	explicit Parser(std::vector<Token> tokens): _tokens(std::move(tokens)) { spellAlternativeTokens(_tokens); stripUniform(_tokens); reserveSplits(_tokens); seedStdlibEnums(); }

	TranslationUnit parse();

	// Class template instances to make before the first declaration that can see their class template and
	// argument types, in order (an argument may be an earlier seed).
	void setSeeds(std::vector<ClassInstanceSeed> seeds);

	// Index of the token the parser is at, which is the one a failure is about.
	size_t position() const { return _position; }

private:
	class NestingScope {
		Parser& _parser;

	public:
		explicit NestingScope(Parser& parser);
		~NestingScope() { --_parser._nesting; }
		NestingScope(const NestingScope&) = delete;
		NestingScope& operator=(const NestingScope&) = delete;
	};

	// Sets the height of an expression whose children are all in place.
	void measure(Expression& expression) const;

	// The body of an if, else, for or while: a block counts itself, anything else
	// counts here.
	StatementPtr parseBody(bool sharesEnclosingScope = false);

	const Token& current() const { return _tokens[_position]; }
	const Token& lookahead(size_t offset = 1) const;

	TokenKind kind() const { return current().kind; }

	bool at(TokenKind expected) const { return kind() == expected; }

	// Consumes a token of the expected kind, or throws naming what was found.
	const Token& advance();
	void expect(TokenKind expected, const char* context);
	bool match(TokenKind expected);
	bool matchIdentifier(const char* text);

	// True when the current token is the given bare keyword.
	bool atKeyword(const char* text) const;
	const Token& expectKeyword(const char* text, const char* context);

	size_t line() const;

	// Top-level declarations
	void parseDeclaration();
	// "struct" or "union", which declare a tag the same way.
	bool atTagKeyword() const { return atKeyword("struct") || atKeyword("union"); }
	StructDecl parseStructDeclaration(bool isUnion);
	class LocalScope;
	void parseStructBody(StructDecl& decl, uint32_t headAligned = 0, bool headPacked = false);
	void parseStructItem(StructDecl& decl, std::optional<LocalScope>& memberScope, bool inUnion = false);
	bool atAnonymousAggregate() const;
	void parseUnionMembers(StructDecl& decl, std::optional<LocalScope>& memberScope);
	void parseAnonymousAggregate(StructDecl& decl, std::optional<LocalScope>& memberScope, bool inUnion);
	bool parseStructFunction(StructDecl& decl);
	// The member functions are declared at "order" when given, and where the struct ends otherwise.
	void finishStructFunctions(StructDecl& decl, std::optional<size_t> order = std::nullopt);
	void parseStructMember(const StructDecl& decl, size_t start);
	// A "typedef", "using" or enum member of a struct: declared as "Struct::name", and bound to its bare name
	// in the struct's own fields and member functions (bindMemberTypes).
	bool atStructMemberType() const;
	// "struct S s", "struct S *p" or "struct S &r" ahead: an elaborated struct type that starts a declaration.
	bool atElaboratedStructLocal();
	// "struct L {", "struct {" or "struct L;" ahead in a block, which declares a struct or union of the block.
	bool atLocalTagDeclaration() const;
	std::optional<Type> parseLocalTag();
	size_t attributeTokensAhead(size_t offset) const;
	void parseStructMemberType(StructDecl& decl);
	// "static constant T k = v;" in a body, from the first declarator on: the file-scope constant "Struct::k",
	// bound to "k" as a member type is.
	void parseStaticDataMembers(const StructDecl& decl, std::optional<LocalScope>& memberScope, const Type& shared,
		const Type& base);
	// Whether "Struct::member" is a static data member; "Struct" has to name a struct.
	bool isStaticMember(const std::string& name) const;
	// "s.k" and "p->k" naming a static data member, as that constant; null for any other member access.
	ExpressionPtr staticMemberAccess(Expression& member);
	void bindMemberTypes(const std::string& structName);
	std::map<std::string, std::vector<std::pair<std::string, std::string>>> _memberTypeNames;
	static std::string unqualifiedName(const std::string& name);
	void parseHelperParameters(FunctionDecl& decl, const std::string& quoted, bool checkDefaultGap = true);
	void requireDefaultsContiguous(const FunctionDecl& decl, const std::string& quoted);
	void parseDefaultArgument(std::vector<Parameter>& parameters, const std::string& quoted);
	ExpressionPtr constructWithConstructor(const Type& type, std::vector<ExpressionPtr>& arguments, size_t atLine);

	// What a struct's constructors lower to. A default constructor with nothing to do
	// is no helper at all; every other one is a helper that returns the built object,
	// and they are one overload set under one name. Read before any member body, so a
	// call sees the constructors declared below it.
	struct ConstructorInfo {
		std::string helper;
		// A default constructor with nothing to do.
		bool hasDefault = false;
		// A helper constructor that takes no arguments, by itself or by default arguments.
		bool acceptsZero = false;
		bool hasNonTemplate = false;
		bool hasTemplate = false;
	};
	void noteConstructor(const StructDecl& decl, size_t start);
	// The attributes and specifiers ahead of a member function; true if one is "explicit".
	bool skipMemberSpecifiers(bool& isStatic, bool* isConstexpr = nullptr);
	// A braced list for a struct that has constructors becomes a call of one; any other list is returned as it is.
	ExpressionPtr constructFromList(const Type& type, ExpressionPtr list, bool copyList);
	// "(value)" or "{list}" after a member's name in a constructor's initialiser list.
	ExpressionPtr parseMemberInitialiser(const std::string& field, const std::string& quoted);
	std::map<std::string, ConstructorInfo> _constructors;

	// Everything a name lookup reads, copied where a function template is declared, so that
	// each instance of it is parsed as if at that point of the file.
	struct Names {
		std::map<std::string, Type> typedefs;
		std::map<std::string, std::string> enumTypes;
		std::map<std::string, EnumConstant> enumConstants;
		std::map<std::string, ScalarKind> enumUnderlying;
		std::map<std::string, uint32_t> enumAligned;
		std::map<std::string, std::string> declared;
		std::map<std::string, std::string> declaredBesideTag;
		std::vector<std::string> namespacePath;
		std::set<std::string> namespaces;
		std::map<std::string, std::string> namespaceAliases;
		std::map<std::string, NamespaceScope> scopes;
		std::deque<StructDecl> structs;
		std::set<std::string> functionTemplates;
		std::set<std::string> entryTemplateNames;
		std::set<std::string> helperNames;
		std::map<std::string, std::shared_ptr<const ClassTemplate>> classTemplates;
		std::map<std::string, std::shared_ptr<const AliasTemplate>> aliasTemplates;
		std::map<std::string, std::shared_ptr<const ClassTemplate>> variableTemplates;
		std::map<std::string, std::vector<std::pair<std::string, std::string>>> memberTypeNames;
		std::map<std::string, ConstantInt> constantInts;
		std::map<std::string, uint32_t> globalAlignments;
		std::map<std::string, ConstantIntArray> constantIntArrays;
		std::map<std::string, ConstructorInfo> constructors;
		std::set<std::string> memberTemplateNames;
		std::map<std::string, size_t> seedKeys;
		std::map<std::string, std::optional<FunctionConstantIndex>> constantIndexes;
		bool typeNamedCoherent = false;
		std::map<std::string, std::shared_ptr<NamedConstant>> constantValues;
		std::vector<std::shared_ptr<const FunctionDecl>> helpers;
		std::shared_ptr<uint32_t> constantSteps;
	};
	std::shared_ptr<const Names> captureNames() const;
	void restoreNames(const Names& names);
	// The name state where a template's declaration ends, read from the file once and kept.
	static std::shared_ptr<const Names> namesAt(const FunctionTemplate& declaration);
	size_t _stopAt = SIZE_MAX;
	// An instance being read: the block that holds its parameters, and the parameters whose declared type
	// names a template parameter.
	size_t _parameterBlock = SIZE_MAX;
	std::set<std::string> _dependentParameters;
	// The template parameters of the function template whose tokens are being read. A class template's read from
	// there starts with none, and a member template does not count its class's: those members are not dependent.
	std::set<std::string> _ownTemplateParameters;
	// The alias template instances whose target this parser has read in a signature.
	std::set<std::string> _substitutedAliases;
	void ownSubstitutedParameters(const std::vector<TemplateParameter>& parameters, size_t count);
	// Class template instances over a template parameter that the signature being read names, by marker type.
	std::map<std::string, DependentInstance> _dependentInstances;
	bool namesDependentParameter(const std::string& name) const;
	// Whether the type spelled by the tokens from "from" to the current one names no template parameter, no
	// block-scope name and no auto; set by the local declarations, read by noteLocal.
	bool typeTokensIndependent(size_t from, size_t to = SIZE_MAX) const;
	bool _localIndependent = false;
	bool namesInjectedClass(size_t from, size_t to = SIZE_MAX) const;
	bool _localInjected = false;
	bool injectedLocal(const std::string& name) const;
	bool injectedBase(const Expression& chain) const;
	void noteLocal(const std::string& name);
	// A receiver of a member call that is a local or parameter of a template instance whose type does not depend on
	// a template parameter, and "this".
	bool receiverIndependent(const Expression& receiver) const;
	bool classContext() const;
	void noteAutoConstruction(const std::string& name, size_t from);
	// An instance of a class template, or of a member template of one, is read: its class names are not tracked.
	bool _classMemberInstance = false;
	friend FunctionDecl instantiateTemplate(const FunctionTemplate&, const std::vector<TemplateArgument>&, bool,
		const TranslationUnit&, const std::string&);
	friend TemplateArgument templateDefault(const FunctionTemplate&, size_t, const std::vector<TemplateArgument>&);
	friend std::optional<size_t> functionPackPosition(const std::vector<Token>&, const std::string&,
		const std::string&);
	friend std::unique_ptr<FunctionTemplate> expandParameterPack(const FunctionTemplate&, size_t,
		const std::deque<FunctionTemplate>&);
	FunctionDecl parseInstance(const FunctionTemplate& declaration, const std::vector<TemplateArgument>& arguments,
		bool withBody, const TranslationUnit& unit);
	// Copies in a struct an argument names that this template's own tokens could not see, with its fields' ones.
	void bringStruct(const std::string& name, const TranslationUnit& unit);
	// Those, which a use of the class template still makes (or asks for) as if they were not here.
	std::set<std::string> _broughtStructs;
	// Binds the parameters of a template in an outermost block: a type as a typedef, a constant
	// as an enumerator-like constant, each under a key no source spelling can reach.
	void bindTemplateArguments(const FunctionTemplate& declaration, const std::vector<TemplateArgument>& arguments);
	void bindParameters(const std::string& owner, const std::vector<TemplateParameter>& parameters,
		const std::vector<TemplateArgument>& arguments);

	// Class templates, by qualified name. A use that spells "Name<arguments>" is read as one name, that of the
	// instance, which declares the struct the first time it is met (see instantiateClass).
	std::map<std::string, std::shared_ptr<const ClassTemplate>> _classTemplates;
	// Instances being read, so that a member naming its own instance finds it.
	std::set<std::string> _classInProgress;
	size_t _classDepth = 0;
	// This parser reads a function template's instance (parseInstance); each instance has its own parser.
	bool _inInstance = false;
	// A function template's signature is being read to deduce its parameters: a default argument is skipped,
	// and vec<T, N> with an unbound length N keeps its parameter marker for deduction.
	bool _skipDefaults = false;
	bool _deducingSignature = false;
	// An instance's signature is being read without its body, to rank it against a call's other candidates.
	bool _signatureOnly = false;
	bool _indexedStringArgument = false;
	// Indices into _unit.helpers already stamped by a class instance, so an enclosing instance leaves them.
	std::set<size_t> _instanceHelpers;
	// A parser that reads a function template instance declares no struct: the unit it fills is not the one
	// the emitter reads, so an instance it needs has to exist already.
	bool _frozenClasses = false;
	// The seeds this parse was given, which are made once their class template and arguments exist.
	std::vector<ClassInstanceSeed> _seeds;
	std::vector<bool> _seeded;
	// The instances the seeds make, each with the point in the file it is made at.
	std::map<std::string, size_t> _seedKeys;
	// The end of the function template whose instance this parser reads, in the file; zero for a parser that is not one.
	size_t _frozenAt = 0;
	std::shared_ptr<const std::vector<ClassInstanceSeed>> _seedList;
	void makeSeeds();
	// The member function templates the seeds' instances have, by index in the unit.
	std::vector<size_t> _seedMemberTemplates;
	bool atSpecializationOf(const ClassTemplate& declaration) const;
	void parseTopLevel() {
		makeSeeds();
		parseDeclaration();
	}
	// The spelling of an instance's name, which the tokens that carry it point into.
	std::shared_ptr<std::deque<std::string>> _spellings = std::make_shared<std::deque<std::string>>();
	// The parts of the parser's position that belong to what is being read, which an instance reads over
	// (swapContext), so that a name in one never sees a local of the place that named it.
	struct Context {
		std::vector<Token> tokens;
		size_t position = 0;
		std::vector<BlockScope> blocks;
		const StructDecl* structBody = nullptr;
		std::vector<size_t> pendingMembers;
		std::vector<FunctionTemplate> pendingMemberTemplates;
		const std::map<std::string, Type>* memberFields = nullptr;
		std::map<std::string, bool> memberFunctions;
		std::string memberStruct;
		size_t parameterBlock = SIZE_MAX;
		std::set<std::string> dependentParameters;
		std::set<std::string> ownTemplateParameters;
		int switchDepth = 0;
		std::vector<StatementPtr> declaratorTail;
		bool noGreater = false;
		bool inEnableIf = false;
		bool dependentCondition = false;
		size_t stopAt = SIZE_MAX;
		std::vector<std::string> namespacePath;
	};
	void swapContext(Context& other);
	// Reads tokens as a template's definition does: in its namespace, finding only the names declared above it, with
	// its first count parameters bound to the arguments. What the binding replaced is put back when it ends.
	class TemplateRead {
		Parser& parser;
		struct Saved {
			std::string key;
			std::optional<Type> type;
			std::optional<EnumConstant> constant;
		};
		std::vector<Saved> saved;
		const std::set<std::string>* definedNames;
		Context context;

	public:
		TemplateRead(Parser& owner, std::vector<Token> tokens, const TemplateText& definition,
			const std::vector<TemplateParameter>& parameters, size_t count, const std::vector<TemplateArgument>& arguments);
		~TemplateRead();
		TemplateRead(const TemplateRead&) = delete;
		TemplateRead& operator=(const TemplateRead&) = delete;
	};
	// Room for every ">>" to become two tokens, so that splitting one while a name is peeked never moves
	// the tokens a caller holds a reference to.
	static void reserveSplits(std::vector<Token>& tokens);
	static void stripUniform(std::vector<Token>& tokens);
	static void spellAlternativeTokens(std::vector<Token>& tokens);
	// The using directives and declarations in the scopes a name in a template of this namespace path is read from.
	size_t usingCount(const std::vector<std::string>& path, const std::set<std::string>& mentioned,
		const std::vector<std::string>& aliasTargets) const;
	// A call in a class template that argument-dependent lookup could send to a function declared below it,
	// checked once the whole file is read (clang instantiates at the end of the file).
	struct AdlCheck {
		std::string templateName;
		size_t order = 0;
		std::string call;
		// The definition that reads the call: the primary or one of its specializations.
		std::shared_ptr<const ClassTemplate> definition;
	};
	size_t usingDeclarationsOf(const std::string& name) const;
	std::vector<AdlCheck> _adlChecks;
	void parseClassTemplate(ClassTemplate& declaration);
	void describeClassTemplate(ClassTemplate& declaration);
	void checkSameParameters(const ClassTemplate& earlier, ClassTemplate& later, bool take) const;
	void parseClassSpecialization(ClassTemplate& specialization, size_t first, bool packedHead);
	// "Name<arguments>" and the qualified name of the instance over these arguments.
	std::pair<std::string, std::string> instanceName(const TemplateText& declaration,
		const std::vector<TemplateArgument>& arguments) const;
	std::shared_ptr<const ClassTemplate> selectDefinition(const ClassTemplate& primary,
		const std::vector<TemplateArgument>& arguments, std::vector<TemplateArgument>* bound) const;
	bool mentionsChar(const TemplateArgument& argument) const;
	bool specializationMatches(const ClassTemplate& specialization, const std::vector<TemplateArgument>& arguments,
		std::vector<TemplateArgument>* bound) const;
	// The class template a name spelled by parts names, or null; a local of the name hides it.
	const ClassTemplate* classTemplateNamed(const std::vector<std::string>& parts, bool global) const;
	const AliasTemplate* aliasTemplateNamed(const std::vector<std::string>& parts, bool global) const;
	template <typename T> const T* templateNamed(const std::map<std::string, std::shared_ptr<const T>>& templates,
		const std::vector<std::string>& parts, bool global) const;
	// "<" arguments ">" after the name of a class or alias template, the "<" being the current token.
	std::vector<TemplateArgument> parseTemplateArguments(const std::string& owner);
	// "using Name = type;" after the header of an alias template, which is declared; and the name of the typedef
	// that one use of it declares.
	void parseAliasTemplate(std::vector<TemplateParameter> parameters);
	std::string instantiateAlias(const AliasTemplate& alias, std::vector<TemplateArgument> arguments);
	std::map<std::string, std::shared_ptr<const AliasTemplate>> _aliasTemplates;
	// Variable templates, by qualified name, kept as a class template is: the tokens after "template <...>" to the
	// ";". A use is replaced by the initialiser read with the arguments bound, converted to the declared type.
	std::map<std::string, std::shared_ptr<const ClassTemplate>> _variableTemplates;
	// Where the "=", "{" or ";" that follows the name of a variable template is, from the current token; zero for
	// a declaration that is not one.
	size_t variableTemplateDeclarator() const;
	void parseVariableTemplate(ClassTemplate& declaration);
	ExpressionPtr instantiateVariable(const ClassTemplate& declaration, std::vector<TemplateArgument> arguments);
	// Marks the names that a local where the caller is would hide, as "::name" would be, and refuses a call.
	void keepFileScopeNames(Expression& expression) const;
	// Each variable template instance's value, which its uses copy: the initialiser is read once.
	std::map<std::string, std::shared_ptr<const Expression>> _variableValues;
	ExpressionPtr readVariable(const ClassTemplate& declaration, const std::vector<TemplateArgument>& arguments,
		const std::string& spelled, const std::string& instance);
	// Appends the parameters that the arguments leave out: what was deduced for one, or else its default.
	void completeTemplateArguments(const ClassTemplate& declaration, const std::string& quoted,
		std::vector<TemplateArgument>& arguments, const std::vector<std::optional<TemplateArgument>>& deduced = {});
	// Class template argument deduction ([over.match.class.deduct]): a class template named without arguments takes
	// them from the constructor its initialiser calls, or is a copy of an instance of itself.
	bool isDeducedClass(const Type& type) const;
	// The type of an expression, where the parser is certain of it; nothing otherwise.
	std::optional<Type> argumentType(const Expression& expression) const;
	// The initialiser of an object of the instance that the arguments deduce, whose name is put in type.
	ExpressionPtr constructDeduced(const ClassTemplate& primary, std::vector<ExpressionPtr> arguments, Type& type,
		size_t atLine);
	// The elements of the braced list that starts here, as a constructor's arguments.
	std::vector<ExpressionPtr> parseBracedArguments();
	void parseDeducedInitializer(VariableDeclaration& declaration);
	// Refuses "Name(parameters) -> Name<arguments>;" for a class template.
	void rejectDeductionGuide() const;
	// The qualified name of the instance, declared if it is new.
	// member is the name that follows "::" after the arguments, when nothing follows that name.
	std::string instantiateClass(const ClassTemplate& declaration, std::vector<TemplateArgument> arguments,
		const std::string& member = {});
	// A class template also takes array<T, N> as a type argument, which is a struct in Apple's library.
	// allowUnbound permits a bare non-type template parameter marker while deducing a signature.
	TemplateArgument parseTemplateArgument(bool allowStdArray = false, bool allowUnbound = false);
	// Refuses a template parameter pack on a template that does not take one.
	static void rejectPack(const std::vector<TemplateParameter>& parameters, const char* owner);
	void parseTemplateHeader(FunctionTemplate& declaration);
	static std::set<std::string> typeParameterNames(const std::vector<TemplateParameter>& parameters);
	// Refuses a pointer without an address space among the tokens of a template, from first to the cursor.
	void refuseBarePointers(size_t first, const std::set<std::string>& typeParameters);
	std::string readTemplateFunction(FunctionTemplate& declaration, size_t headerStart, bool member,
		std::pair<size_t, size_t>* explicitArguments = nullptr);
	void parseExplicitSpecialization(size_t headerStart);
	// "template <...> R f(...) const {...}" in a struct body: kept as tokens until the struct is complete,
	// then declared as a function template whose first parameter is the object (see finishStructFunctions).
	void parseMemberTemplate(StructDecl& decl);
	void parseObjectQualifiers(Parameter& object, const std::string& quoted);
	std::vector<FunctionTemplate> _pendingMemberTemplates;
	// The names of the member function templates declared so far, so that "v.f<float>(x)" reads its arguments.
	std::set<std::string> _memberTemplateNames;
	std::vector<size_t> _pendingMembers;
	// The fields of the struct whose member function is being parsed: a bare use of
	// one means this.field.
	const std::map<std::string, Type>* _memberFields = nullptr;
	// The member functions of the struct being read, by name, and whether each is static.
	std::map<std::string, bool> _memberFunctions;
	std::string _memberStruct;
	void parseTypedef();
	void registerTypedef(const std::string& name, const Type& target);
	std::string parseTypedefDeclarator(Type& target);
	void rejectBracketsBeforeName(const Type& type) const;
	// Gives the typedefs that waited for this struct tag their type, now that the struct is defined.
	void resolvePendingTypedefs(const std::string& tag);
	void declareAlias(const std::string& spelled, const Type& target);

	// "enum Tag { A, B = 2 }" up to and including the closing brace, or just
	// "enum Tag" when there is no brace, which says so in hadBody. Returns the
	// tag, empty for an enum without one.
	// A non-empty scope is the struct whose body the enum is in: its names are "scope::name".
	std::string parseEnumDeclaration(bool& hadBody, const std::string& scope = std::string());
	void seedStdlibEnums();

	// Records a file-scope name, or throws when it is already taken by something
	// the typedef and enum support has to keep distinct from it.
	void declareForwardStruct(const std::string& tag);
	void declareName(const std::string& name, const char* what);

	// [namespace.udecl]: a declaration and a using declaration of one name in one
	// namespace conflict, unless one is a struct or enum tag beside a function or
	// variable, or both are functions with different parameters. "function" is the
	// declaration being parsed when "name" is one, and null otherwise. wideTagExemption
	// widens the tag exemption to any other kind (a typedef or an enum constant too),
	// which only holds for a using declaration checked against a name already declared,
	// not the other order (parseUsing passes true; rejectUsingConflict passes false).
	bool conflictsWithUsing(const std::string& own, const std::vector<std::string_view>& ownKinds,
		const std::string& target, const FunctionDecl* function, bool wideTagExemption = false) const;
	// What a declared name is: one kind, or a struct or enum tag and a function or variable.
	std::vector<std::string_view> kindsOf(const std::string& name) const;
	void rejectUsingConflict(const std::string& name, std::string_view what, const FunctionDecl* function) const;

	// Records a parameter or a local, and throws when it would hide a typedef or an
	// enum constant.
	void declareLocal(const std::string& name);

	// "[::] a [:: b ...]" at the current token, without consuming it.
	struct QualifiedName {
		std::vector<std::string> parts;
		bool global = false;
		size_t tokens = 0;
		// The class template instance the last part with arguments names, in full: the part drops its namespaces.
		std::string instance;
	};

	// A name as it is declared in the namespace the parser is in.
	std::string qualify(const std::string& name) const;
	static void refuseMain(const std::string& qualified);
	std::string namespacePrefix(size_t depth) const;
	enum class NamespaceLookup { Qualifier, NamespaceOnly };
	struct NamespaceTier {
		std::set<std::string> found;
		bool aliases = false;
	};
	std::vector<NamespaceTier> namespaceTiers(const QualifiedName& name, NamespaceLookup mode) const;
	std::string aliasQualifier(const QualifiedName& name, NamespaceLookup mode) const;
	std::string blockQualifier(const std::string& part, NamespaceLookup mode) const;
	std::string namespaceOf(const QualifiedName& name, size_t count, NamespaceLookup mode = NamespaceLookup::Qualifier) const;
	// The namespace a path names, or "" if it names none.
	std::string canonicalNamespace(const std::string& path) const;
	// The namespaces "part" names from "scope", by the walk namespaceOf's later parts use.
	std::set<std::string> namespacesNamed(const std::string& scope, const std::string& part, bool qualified,
		std::set<std::string>& seen, NamespaceLookup mode, bool* aliases = nullptr) const;
	// The one namespace "part" names inside "scope" ("" if none); several is ambiguous.
	std::string childNamespace(const std::string& scope, const std::string& part, bool qualified, NamespaceLookup mode) const;

	void parseNamespace(bool isInline = false);
	void parseNamespaceAlias();
	std::vector<std::string> inlineClosure(const std::string& scope) const;
	// Whether "path" is a namespace: one the file declares, or the library's metal.
	bool isNamespacePath(const std::string& path) const;
	// How many leading parts of the name ahead spell the library's namespace metal by an
	// alias (or by a leading "::"), and the tokens they take with the "::" after them; the
	// plain, nearest "metal::" is the literal branches' and counts as none.
	size_t libraryPrefixParts(const QualifiedName& name) const;
	size_t libraryPrefixTokens() const;
	// Whether the cursor is at metal::array<, spelled with or without the namespace unless the file
	// declares its own array; nameTokens is how many tokens the name takes.
	bool atStdArray(size_t& nameTokens) const;
	// array<T, N> after its qualifiers, folded into type as the array T[N] with isStdArray set.
	void parseStdArray(Type& type, size_t nameTokens);
	bool atPatchControlPoint(size_t& nameTokens) const;
	void parsePatchControlPoint(Type& type, size_t nameTokens);
	// Whether the cursor is at metal::atomic<, spelled with or without the namespace unless the file
	// declares its own atomic; nameTokens is how many tokens the name takes.
	bool atLibraryAtomic(size_t& nameTokens) const;
	bool atInterpolant(size_t& nameTokens) const;
	void parseInterpolant(Type& type, size_t nameTokens);
	// atomic<T> after its qualifiers, folded into type as the atomic_int, atomic_uint or atomic_float it spells.
	void parseLibraryAtomic(Type& type, size_t nameTokens);
	// Whether the cursor is at metal::as_type<, spelled with or without the namespace unless the file
	// declares its own as_type or a local hides it; nameTokens is how many tokens the name takes.
	bool atAsType(size_t& nameTokens) const;
	// as_type<T>(x), read as a call of the builtin kAsTypeCallee with T as its template argument.
	ExpressionPtr parseAsType(size_t nameTokens);
	// Whether the cursor is at metal::vec<, packed_vec< or matrix<, spelled with or without the namespace
	// unless a declaration of the name hides it; nameTokens is how many tokens the name takes.
	bool atLibraryVec(size_t& nameTokens) const;
	// make_scalar, make_signed or make_unsigned (or the _t alias) and "<", read as a type where a
	// type can begin an expression or a statement.
	bool atTraitType(size_t& nameTokens) const;
	// vec<T, N>, packed_vec<T, N> or matrix<T, C, R> after its qualifiers, folded into type.
	void parseLibraryVec(Type& type, size_t nameTokens);
	void parseImageblockType(Type& type, size_t nameTokens);
	void parsePixelType(Type& type, const PixelFormat& format, size_t nameTokens);
	// Whether a using directive in scope, directly or through the namespaces it nominates, reaches metal.
	bool libraryNominatedFromHere() const;
	// The library's resource type name that a library prefix qualifies, or 0.
	size_t libraryResourcePrefixTokens() const;
	void parseUsing();
	Type parseAliasTarget();
	std::string parseStaticAssert(bool inStatement, Statement* waiting = nullptr);

	bool peekQualifiedName(QualifiedName& out) const;
	bool isDiscardFragment(QualifiedName& name) const;

	// The file-scope name a spelling refers to from here: its qualified name, or the
	// spelling itself when it names no declaration (a builtin). A qualified spelling
	// that names nothing is a CompileError.
	// With "alternatives", a name that finds several functions is their overload set, not an
	// ambiguity: they are returned there and the first is the result.
	std::string resolveName(const QualifiedName& name, std::vector<std::string>* alternatives = nullptr) const;
	std::string resolveNameUnchecked(const QualifiedName& name, std::vector<std::string>* alternatives,
		bool& dependentMember) const;
	std::string dependentMemberOf(const QualifiedName& name, const std::string& key, const Type& type) const;
	// While an instance of a class template is read: the names its template was declared above.
	const std::set<std::string>* _definedNames = nullptr;
	// The declarations an unqualified name finds at the innermost namespace level that has
	// any, without reporting several as ambiguous (a declaration site is not a use). With
	// "besideStdlib", also whether the standard library's names are visible there or nearer:
	// the level is namespace metal, or a using directive or declaration brings them to it.
	std::set<std::string> unqualifiedFound(const std::string& last, std::set<std::string>* stdlibBeside = nullptr,
		std::set<std::string>* stdlibTargets = nullptr) const;
	// The name at the current token, resolved, and how many tokens spell it.
	std::string peekResolved(size_t& tokens, std::vector<std::string>* alternatives = nullptr) const;
	void collectOwn(const std::string& scope, const std::string& name, std::set<std::string>& found) const;
	bool collectStdlibOwn(const std::string& scope, const std::string& name, std::set<std::string>* targets,
		std::set<std::string>* beside) const;
	// With "stdlibBeside", also collects standard library names visible on the walk.
	void collectMembers(const std::string& scope, const std::string& name, std::set<std::string>& seen,
		std::set<std::string>& found, bool qualified, std::set<std::string>* stdlibBeside = nullptr,
		std::set<std::string>* stdlibTargets = nullptr, bool* reachedMetal = nullptr) const;
	bool isLocal(const std::string& name) const;
	// What the innermost block that declares the name binds it to: "" for a local,
	// the declaration a using declaration names, or nullptr when no block does.
	const std::string* blockName(const std::string& name) const;

	// Opens the scope of a block, a for statement or a function's parameters.
	class LocalScope {
		Parser& _parser;

	public:
		explicit LocalScope(Parser& parser): _parser(parser) { _parser._blocks.emplace_back(); }
		~LocalScope() {
			for (const std::string& alias: _parser._blocks.back().typedefs) {
				_parser._typedefs.erase(alias);
			}
			_parser._blocks.pop_back();
		}
		LocalScope(const LocalScope&) = delete;
		LocalScope& operator=(const LocalScope&) = delete;
	};

	// Resolves a scalar, vector, matrix or typedef name to its type.
	bool resolveTypeName(std::string_view text, Type& out) const;
	bool objectHidesTag(const std::string& name) const;
	bool memberHidesName(const std::string& name) const;

	// A constant integer expression: literals, enum constants and the operators
	// on them. Anything that is not a constant is a CompileError.
	int64_t evaluateConstant(const Expression& expression, bool nested, bool attribute = false) const;
	// The value of a named integer constant in scope, or a CompileError saying why it is not one.
	int64_t namedConstantValue(const Expression& identifier, bool nested, bool attribute) const;
	const ConstantInt* findConstantInt(const Expression& identifier) const;
	bool containsUnsigned(const Expression& expression) const;
	class ConstexprEvaluator;
	// The scalar constants of the file that a constant expression can read, by qualified name.
	std::map<std::string, std::shared_ptr<NamedConstant>> _constantValues;
	// In a parser of a template's instance, the functions of the file it was declared in.
	std::vector<std::shared_ptr<const FunctionDecl>> _carriedHelpers;
	// Indexes by name of _carriedHelpers and of the first _indexedHelpers of _unit.helpers, and the copies of the
	// latter that instance parsers share.
	mutable std::map<std::string, std::vector<const FunctionDecl*>> _carriedIndex;
	mutable std::map<std::string, std::vector<size_t>> _helperIndex;
	mutable size_t _indexedHelpers = 0;
	std::shared_ptr<std::vector<std::shared_ptr<const FunctionDecl>>> _sharedHelpers =
		std::make_shared<std::vector<std::shared_ptr<const FunctionDecl>>>();
	// What constant evaluation has spent of its step limit, over the whole file.
	std::shared_ptr<uint32_t> _constantSteps = std::make_shared<uint32_t>(0);
	std::vector<const FunctionDecl*> functionsNamed(const std::string& name) const;
	// Whether a function or a function template of this unqualified name is declared under a name not listed.
	bool declaresElsewhere(const std::string& name, const std::vector<std::string>& listed) const;
	// The named constant an identifier stands for where it is written, or null.
	const NamedConstant* findNamed(const Expression& identifier) const;
	// The function template instances constant evaluation has read, by template and arguments.
	mutable std::map<std::string, std::shared_ptr<const FunctionDecl>> _evaluatorInstances;
	// Whether a constant expression calls a function the file declares, or reads a constant that does: only the
	// constexpr evaluator folds it.
	bool mentionsCall(const Expression& expression) const;
	// evaluateConstant and constantKind of such an expression.
	int64_t evaluateCall(const Expression& expression, bool attribute) const;
	ScalarKind callKind(const Expression& expression) const;
	// For an expression the language needs as a constant: sets constantValue on each part of it that calls a
	// function and evaluates to a scalar. A failure is an error, except, unless required, where mslc only cannot
	// evaluate the form, which is then left as it is.
	void annotateConstant(Expression& expression, bool required);
	// For a declaration: annotateConstant where its initialiser has to be constant, and the named constant later
	// constant evaluation reads.
	void noteConstexprValue(const VariableDeclaration& declaration, bool local);
	ScalarKind constantKind(const Expression& expression) const;
	int64_t constantArrayElement(const Expression& index, bool nested, bool attribute) const;
	void recordConstantArray(const VariableDeclaration& declaration, bool local);
	// Remembers a const or constexpr integer declaration whose initialiser folds; local is the
	// current block's, otherwise the file's.
	void recordConstant(const VariableDeclaration& declaration, bool local);
	void recordObjectType(const std::string& name, const Type& type, uint32_t alignment = 0);
	void recordLocalDeclaration(const VariableDeclaration& declaration);
	Type parseDecltypeLocal();
	std::optional<Type> declaredObjectType(const Expression& operand, bool instanced = false) const;
	// The alignas of the object a name declares, 0 when it has none; stops at the innermost declaration of the name.
	uint32_t declaredObjectAlignment(const Expression& operand) const;
	// declaredObjectType, and a member of a declared struct value that is itself typed this way.
	std::optional<Type> declaredPartType(const Expression& operand, bool instanced = false) const;
	// The expression an array<T, N> member call is: a constant of the length for size(),
	// max_size() and empty(), the element at 0 or N - 1 for front() and back(). Null when the
	// receiver is not a declared array<T, N> or the call is another one; consumes the "()" if it
	// is one.
	ExpressionPtr foldStdArrayCall(ExpressionPtr& receiver);
	// waiting: where an array length that only lacks the size of an expression is kept for lowering (then 1 is returned).
	int64_t parseConstantIndex(const std::string& context, bool isAttribute = false, ExpressionPtr* waiting = nullptr);
	std::optional<FunctionConstantIndex> parseFunctionConstantIndex(const std::string& attribute);
	bool readsFunctionConstant(const Expression& expression) const;
	std::optional<FunctionConstantIndex> constantIndexOf(const Expression& expression) const;
	void recordConstantIndex(const VariableDeclaration& global);
	void parseFunctionConstantArgument(std::optional<uint32_t>& index, std::string& gate);
	FunctionDecl parseFunctionDeclaration(Stage stage);
	void parseEntryParameterList(std::vector<Parameter>& out, const std::string& quoted, bool allowUnnamed);
	// A file-scope function that is not an entry point. False, with the position
	// restored, when the tokens ahead are not a function's return type, name and
	// opening parenthesis, so a file-scope constant still reaches its own parser.
	bool deducedReturnAhead(const std::string& quoted);
	Type deducedReturnType();
	bool tryParseHelperFunction();
	// At the keyword "operator": the name of a binary operator function, "operator+". Any other operator
	// is refused, so a form is lowered only when sema dispatches it.
	std::string parseOperatorName(const std::string& quoted, bool member);
	void requireOperatorSignature(const FunctionDecl& decl, const std::string& quoted, bool member);
	void parseTemplateDeclaration();
	void parseExplicitInstantiation();
	void parseFunctionTypeTypedef();
	// "typedef decltype(entry<args>) name;", kept as written until the templates can be instantiated.
	struct FunctionTypedef {
		std::set<std::string> candidateNames;
		std::vector<TemplateArgument> arguments;
		std::string spelled;
		size_t line = 0;
		std::optional<FunctionDecl> signature;
	};
	std::map<std::string, FunctionTypedef> _functionTypedefs;
	const FunctionDecl& functionTypedefSignature(FunctionTypedef& typedefinition);
	// Queued until end of parse() so template bodies have full tokens and class seeds.
	struct PendingEntryInstantiation {
		size_t slotIndex = 0, line = 0;
		Stage stage = Stage::None;
		std::optional<std::string> hostName;
		std::string spelled;
		std::set<std::string> candidateNames;
		Type returnType;
		std::vector<TemplateArgument> explicitArgs;
		std::vector<Parameter> parameters;
		std::string functionTypedef;
		std::optional<std::string> userAnnotation;
	};
	std::set<std::string> _entryTemplateNames, _helperNames;
	std::vector<PendingEntryInstantiation> _pendingEntryInstantiations;
	void resolveEntryInstantiations();
	void checkMaxThreads(const FunctionTemplate& tmpl, const std::vector<TemplateArgument>& arguments) const;
	bool deduceEntryArguments(const FunctionTemplate& tmpl, const FunctionDecl& pattern,
		size_t given, const std::vector<Parameter>& got, std::vector<TemplateArgument>& arguments) const;
	void skipBalanced(TokenKind open, TokenKind close);
	void skipStatement();
	void skipFunctionAttribute();
	bool skipStandardFunctionAttribute(bool forTemplateInstance = false);
	// "[[kernel]] void f(...)" and its siblings: reads the [[...]] lists ahead of an entry point and, when
	// they or the stage keyword after them name a stage, parses the whole declaration. False, with nothing
	// consumed, for lists that belong to a helper.
	bool tryParseAttributedEntryPoint();
	// The [[...]] lists between a template header and an entry point, "[[user_annotation("x"), kernel]] void f",
	// into declaration. The stage they or the keyword name; None, with nothing consumed, for a helper template.
	Stage parseEntryTemplateAttributes(FunctionTemplate& declaration);
	// The <type_traits> subset (is_same, is_floating_point, enable_if, make_scalar ...), folded
	// where the types are known.
	void closeAngle(const char* what);
	std::string libraryName(const std::string& resolved) const;
	ExpressionPtr tryParseTraitValue();
	ExpressionPtr tryParseNumericLimit();
	void parseTraitType(const std::string& name, Type& type);
	bool _noGreater = false;
	bool _inEnableIf = false;
	bool _dependentCondition = false;
	size_t _functionOrder = 0;

	// "-> T" after the parameters of a function declared auto ([dcl.fct]/2).
	void parseTrailingReturnType(FunctionDecl& decl, const std::string& quoted, bool allowStdArray, bool checkLowered = true);
	// A lambda expression, at its "[": an instance of a struct of its own, whose call operator is a helper.
	ExpressionPtr parseLambda();
	// The lambda whose body is being read, the innermost one.
	struct LambdaFrame {
		size_t base = 0; // the index of the block that names its captures
		char byDefault = 0; // '=', '&' or 0
		LambdaInfo* info = nullptr;
		std::vector<InitializerElement> values;
		LambdaFrame* outer = nullptr;
	};
	// A name read in a lambda's body: captures it where the default allows, and gives the literal for a constant
	// usable without capture, else null.
	ExpressionPtr useInLambda(const std::string& name);
	// A generic lambda's parameter list and body, after its "(": the operator() template of the closure.
	FunctionTemplate readGenericLambda(const LambdaFrame& frame, const std::string& closure);
	void addCapture(LambdaFrame& frame, const std::string& name, bool byReference, ExpressionPtr value);
	size_t _lambdaCount = 0;
	// An instance being read: what tells its lambdas from those of another, and the globals above its template.
	std::string _lambdaTag;
	size_t _instanceGlobals = 0;
	bool _inInstanceBody = false;
	// The order of the function whose body is being read, which a lambda in it takes.
	size_t _bodyOrder = 0;
	// Where a plain helper being read keeps why its body cannot be lowered (FunctionDecl::refusedBody).
	std::string* _refusedBody = nullptr;
	LambdaFrame* _lambdaFrame = nullptr;
	// Inside a lambda's body: the members of the enclosing member function.
	const std::map<std::string, Type>* _lambdaMemberFields = nullptr;
	std::map<std::string, bool> _lambdaMemberFunctions;
	void parseGlobalDeclaration(std::optional<uint32_t> leadingAlignment = std::nullopt, uint32_t leadingAligned = 0);
	// Whether the tokens at the cursor start a file-scope constant or sampler.
	bool atFileScopeConstant();
	void recordGlobalAlignment(const VariableDeclaration& declaration);
	VariableDeclaration parseGlobalDeclarator(VariableDeclaration declaration);

	// Reads a bare identifier used as a name, such as a struct field's.
	void expectFieldName(std::string& out);

	// An initialiser, which is an expression or a braced list. A list is only
	// spelled in an initialiser, so it is not a primary expression.
	ExpressionPtr parseInitializer();
	ExpressionPtr parseInitializerList();

	// Types
	// allowResource is true where a texture or sampler type may be spelled: an
	// entry point parameter, and a local declaration, which only a sampler may be.
	// allowAuto is true only for a local, the one place an auto type is lowered.
	// base, when given, receives the type before any star, for the declarators that follow the first.
	Type parseType(bool allowResource = false, bool allowAuto = false, Type* base = nullptr);
	void parseDeclaratorStars(Type& type);
	size_t parseSpecifierRun(Type& type);
	void parseResourceType(Type& type);
	bool parseQualifier(Type& type, bool afterPointer);
	bool atCoherentQualifier(size_t position) const;
	bool _typeNamedCoherent = false;
	bool _traitOperand = false;
	bool atParenthesizedDeclarator() const;
	std::string parseDeclaratorName();
	static void rejectKeywordName(const std::string& name);
	VariableDeclaration parseNextLocalDeclarator(const Type& base, std::optional<uint32_t> leadingAlignment,
		uint32_t leadingAligned);
	void parseSamplerLocal(VariableDeclaration& declaration);
	bool parensDeclareFunction();
	void rejectParameterListInitializer(const VariableDeclaration& declaration);
	void parseLocalInitializer(VariableDeclaration& declaration);
	void parseAutoInitializer(VariableDeclaration& declaration);
	void appendStatement(std::vector<StatementPtr>& out);
	SamplerState parseSamplerOptions(TokenKind closing);
	bool parseAddressSpace(AddressSpace& space);
	// "[N]", "[N][M]" or "[]" after a declarator's name, set on the type; true for "[]".
	bool parseArrayDimensions(Type& type, std::vector<ExpressionPtr>* waiting = nullptr);
	// The omitted outermost length of "T a[] = {...}", taken from the list.
	void deduceArrayLength(VariableDeclaration& declaration);

	// Parameters
	// helperName is set for a helper function's parameter, which has fewer forms
	// than an entry point's: no attribute, no resource, no pointer or reference.
	Parameter parseParameter(const std::string& helperName = std::string(), bool allowUnnamed = false);
	Type parseReferencedArray(Parameter& param, bool helper);
	ParameterAttributes parseParameterAttributes();
	// The attributes on a parameter of a function that is not an entry point: read, checked against the
	// parameter's type, and dropped.
	void checkHelperParameterAttributes(const Parameter& param, const std::string& what);

	// Struct fields
	FieldAttributes parseFieldAttributes();

	// One [[...]] attribute list, handing each attribute's name and its optional
	// constant integer argument to visit. Parameters and struct fields spell the
	// list the same way, so they share the scanner. The standard attributes are dropped here, not visited.
	// What C++17 lets stand where a list is: no standard attribute; maybe_unused and deprecated; or those
	// and nodiscard, which a function, a class and an enum take.
	enum class AttributeTarget { None, Declaration, FunctionOrType };
	void parseAttributeList(std::set<std::string>& seen, const std::function<void(const std::string&,
		std::optional<uint32_t>, const std::string&)>& visit, AttributeTarget target = AttributeTarget::Declaration,
		std::optional<FunctionConstantIndex>* constantIndex = nullptr);
	bool dropStandardAttribute(const std::string& name, AttributeTarget target);
	// Every [[...]] list at the current token where no Metal attribute can stand: anything but a standard
	// attribute the target takes is refused. With leaveOthers, a list naming anything else is left unread.
	void skipStandardAttributes(AttributeTarget target, bool leaveOthers = false);
	// The items of the list whose first "[" is token "open", as [first, end) token indices; returns where it ends.
	size_t attributeItems(size_t open, std::vector<std::pair<size_t, size_t>>& items) const;
	// True for a standard attribute; throws when more than its argument follows the name.
	bool isStandardItem(const std::pair<size_t, size_t>& item) const;
	// The lists ahead of a declaration in a body: the first attribute's name, or "" when they name none.
	std::string skipDeclarationAttributes();
	// Set while an entry-point template's lists are read: where parseAttributeList keeps the tokens of a
	// max_total_threads_per_threadgroup argument instead of evaluating it.
	std::vector<Token>* _deferredMaxThreads = nullptr;
	// The three arguments of the last [[required_threads_per_threadgroup]] parseAttributeList read.
	std::array<uint32_t, 3> _threadgroupSize {};
	// The patch count while its function body is parsed, for patch_control_point<T>::size().
	std::optional<uint32_t> _activePatchControlPoints;
	// The string argument of an attribute that takes one, decoded; the cursor is after its "(".
	std::string parseAttributeString(const std::string& attribute);
	// Refuses two entry points of one host-visible name, and a redefinition among overloaded ones.
	void checkHostNames() const;

	// Statements
	StatementPtr parseStatement();
	// Switch bodies being parsed, which is where [[fallthrough]] is allowed.
	int _switchDepth = 0;
	// The declarations after the first of "T a, b, c;", which parseStatement leaves
	// for the list it is appending to.
	std::vector<StatementPtr> _declaratorTail;
	StatementPtr parseCompoundStatement(bool sharesEnclosingScope = false);
	StatementPtr parseIfStatement();
	StatementPtr parseForStatement();
	// "auto [a, b] = e;" up to its ";" (stmt_decl.cpp). bindingAhead tells whether a declaration here is one.
	bool bindingAhead();
	VariableDeclaration parseBindingDeclaration();
	void recordBindingTypes(const VariableDeclaration& declaration, const Type& whole);
	// Declarations in the header of an if, a switch, a while or a for, and the range-based for (stmt_control.cpp).
	class StandIn;
	size_t headerEnd(TokenKind closer) const;
	bool headerDeclares(size_t end) const;
	bool headerOpensScope() const;
	void parseHeaderInit(std::vector<StatementPtr>& prefix);
	ExpressionPtr parseCondition(TokenKind closer, const char* where, std::vector<StatementPtr>& declared);
	size_t rangeForColon() const;
	StatementPtr parseRangeFor(StatementPtr statement, size_t colon);
	StatementPtr bodyThenIncrement(StatementPtr body, ExpressionPtr increment);
	size_t _rangeForCount = 0;
	StatementPtr parseWhileStatement();
	StatementPtr parseDoWhileStatement();
	StatementPtr parseSwitchStatement();
	StatementPtr parseReturnStatement();

	// Expressions, by precedence level.
	ExpressionPtr parseExpression();

	// "<float, 3>" after the name of a member function template in a call, read into member's template arguments.
	void parseMemberTemplateArguments(Expression& member, bool keyword = false);
	// The comma-separated list inside a pair of parentheses, up to and including
	// the closing one. A call and a constructor differ in what they are called,
	// not in how their arguments are separated.
	std::vector<ExpressionPtr> parseArgumentList(const char* closing);
	ExpressionPtr parseAssignment();
	ExpressionPtr parseConditional();
	ExpressionPtr parseCast();
	bool atCompoundLiteral() const;
	ExpressionPtr parseCompoundLiteral();
	ExpressionPtr parseNamedCast();
	ExpressionPtr parsePointerCast();
	ExpressionPtr parseReinterpretCast();
	void checkPointerCastTarget(const Type& target) const;

	std::optional<Type> peekCastTargetName(size_t& nameTokens);
	ExpressionPtr parseLogicalOr();
	ExpressionPtr parseLogicalAnd();
	ExpressionPtr parseBitwiseOr();
	ExpressionPtr parseBitwiseXor();
	ExpressionPtr parseBitwiseAnd();
	ExpressionPtr parseEquality();
	ExpressionPtr parseRelational();
	ExpressionPtr parseShift();
	ExpressionPtr parseAdditive();
	ExpressionPtr parseMultiplicative();
	ExpressionPtr parseUnary();
	ExpressionPtr parseSizeof();
	// "(type-id)" at the current "(", consumed through its ")"; nullopt, nothing consumed, when it is not one.
	std::optional<Type> tryParseParenthesizedTypeId();
	bool atDependentQualifiedName() const;
	// The "alignas(...)" specifiers at the current token, read; their greatest alignment, or nullopt when there is none.
	// An operand of 0 counts as given and has no effect.
	std::optional<uint32_t> parseAlignasList();
	// "(constant-expression)" after alignas or aligned, read and checked: the alignment to apply, 0 if Apple ignores it.
	uint32_t parseAlignmentOperand(const std::string& attribute);
	// The number of tokens of the "alignas(...)" and "__attribute__((...))" specifiers that start "offset" tokens
	// ahead, zero when none does.
	size_t alignasTokensAhead(size_t offset) const;
	// Rejects an alignas that asks for less than the natural alignment of what it is on.
	void checkMinimumAlignment(uint32_t requested, uint64_t natural, const std::string& what) const;
	// Rejects an aligned on a typedef or an enum that is below the alignment of the type it names.
	void checkTypeAligned(uint32_t aligned, Type target, const std::string& what) const;
	// The alignment of a variable: the alignas and aligned before its name, if any, raised by the ones after it.
	void parseVariableAlignment(VariableDeclaration& declaration, std::optional<uint32_t> leading, uint32_t leadingAligned);
	// A variable's alignas against the natural alignment of its type, which a reference has as a pointer.
	void checkVariableAlignment(const VariableDeclaration& declaration);
	// What follows "struct" ahead of its name: alignas and __attribute__((aligned)) in any order. The alignas part
	// is checked against the natural alignment; GNU aligned only raises, so it is not.
	struct StructHead {
		std::optional<uint32_t> requested;
		uint32_t aligned = 0;
		bool packed = false;
	};
	StructHead parseStructHeadAlignment(bool allowPacked = false);
	// The same specifiers where a variable declaration starts, and the standard attributes among them.
	StructHead parseAlignmentSpecifiers(AttributeTarget target = AttributeTarget::Declaration, bool allowPacked = false);
	bool atAttributedVariable() const;
	bool castExpressionAhead();
	void skipClosingAttributes(const std::vector<TemplateParameter>& parameters);
	// The "__attribute__((...))" lists at the current token: the greatest aligned(N), 16 for a bare aligned, 0 for none.
	// "packed" sets *packed, and is refused where the caller has nowhere to keep it. A few names Apple accepts with no effect
	// are dropped; any other attribute is refused.
	uint32_t parseGnuAlignedList(bool* packed = nullptr);
	// Records one declaration of a tag against the earlier ones and refuses what Apple refuses. Returns the
	// __attribute__((aligned)) alignment the tag has so far, which a definition inherits.
	uint32_t noteTagDeclaration(const std::string& tag, std::optional<uint32_t> requested, uint32_t aligned,
		bool isDefinition, bool dependent = false);
	ExpressionPtr parsePostfix();
	ExpressionPtr parsePrimary();

	// One precedence level of left-associative binary operators. A member
	// rather than a free function so it can reach the level parsers, and a
	// template so each level names only its own operators.
	template <typename NextLevel>
	ExpressionPtr parseBinaryLevel(NextLevel next, std::initializer_list<std::pair<TokenKind, BinaryOperator>> operators) {
		auto left = next(*this);

		while (true) {
			BinaryOperator chosen = BinaryOperator::Add;
			bool matched = false;

			for (const auto& candidate: operators) {
				if (kind() == candidate.first) {
					chosen = candidate.second;
					matched = true;
					break;
				}
			}

			if (!matched) {
				return left;
			}

			advance();

			auto expression = std::make_unique<Expression>();
			expression->kind = ExpressionKind::Binary;
			expression->line = left->line;
			expression->binaryOperator = chosen;
			expression->left = std::move(left);
			expression->right = next(*this);
			measure(*expression);

			left = std::move(expression);
		}
	}
};

}
