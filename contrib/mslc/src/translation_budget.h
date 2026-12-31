// Copyright (C) 2026 Lubos Dolezel

#pragma once

#include "mslc/mslc.h"

#include <cstdint>
#include <stdexcept>
#include <string>

namespace mslc {

// Not a CompileError: template substitution and the export probe of a library catch those and go on.
class TranslationStopped: public std::runtime_error {
	using std::runtime_error::runtime_error;
};

class TranslationBudget {
	MslcTranslationLimits _limits;
	const uint32_t* _cancelFlag;
	uint64_t _steps = 0;
	uint64_t _types = 0;
	uint64_t _instructions = 0;
	uint64_t _totalBytes = 0;
	uint64_t _nesting = 0;

	[[noreturn]] static void exceeded(const char* limit, const char* where) {
		throw TranslationStopped(std::string("translation limit exceeded: ") + limit + " at " + where);
	}

	static bool addPast(uint64_t& used, uint64_t amount, uint64_t limit) {
		if (amount > limit || used > limit - amount) {
			return true;
		}
		used += amount;
		return false;
	}

public:
	TranslationBudget(const MslcTranslationLimits& limits, const uint32_t* cancelFlag):
		_limits(limits), _cancelFlag(cancelFlag) {}

	void poll(const char* where) const {
		if (_cancelFlag && __atomic_load_n(_cancelFlag, __ATOMIC_RELAXED) != 0) {
			throw TranslationStopped(std::string("translation cancelled at ") + where);
		}
	}

	// A function (entry point) gets a budget of its own, so that a large library of ordinary functions passes.
	// Nesting is not reset: it is balanced by its guards.
	void beginFunction() {
		_steps = _types = _instructions = _totalBytes = 0;
	}

	void step(const char* where, uint64_t count = 1) {
		poll(where);
		if (addPast(_steps, count, _limits.steps)) exceeded("steps", where);
	}

	void enter(const char* where) {
		step(where);
		if (_nesting >= _limits.nestingDepth) exceeded("nesting depth", where);
		++_nesting;
	}

	void leave() { --_nesting; }

	void type(const char* where) {
		step(where);
		if (addPast(_types, 1, _limits.types)) exceeded("types", where);
	}

	void instruction(const char* where, uint64_t totalBytes = 0) {
		step(where);
		if (addPast(_instructions, 1, _limits.instructions)) exceeded("instructions", where);
		count(totalBytes, where);
	}

	// A running total of the sizes of buffers and instructions made: nothing is given back when one is freed.
	void count(uint64_t bytes, const char* where) {
		poll(where);
		if (addPast(_totalBytes, bytes, _limits.totalBytes)) exceeded("total bytes", where);
	}

	void output(uint64_t bytes, const char* where) const {
		poll(where);
		if (bytes > _limits.outputBytes) exceeded("output bytes", where);
	}

	class Nesting {
		TranslationBudget* _budget;
	public:
		explicit Nesting(const char* where): _budget(current()) {
			if (_budget) _budget->enter(where);
		}
		~Nesting() { if (_budget) _budget->leave(); }
		Nesting(const Nesting&) = delete;
		Nesting& operator=(const Nesting&) = delete;
	};

	class Current {
		TranslationBudget* _previous;
	public:
		explicit Current(TranslationBudget& budget): _previous(current()) { current() = &budget; }
		~Current() { current() = _previous; }
		Current(const Current&) = delete;
		Current& operator=(const Current&) = delete;
	};

	static TranslationBudget*& current() {
		static thread_local TranslationBudget* value = nullptr;
		return value;
	}

	static void currentFunction() {
		if (current()) current()->beginFunction();
	}
	static void currentStep(const char* where, uint64_t count = 1) {
		if (current()) current()->step(where, count);
	}
	static void currentBytes(uint64_t bytes, const char* where) {
		if (current()) current()->count(bytes, where);
	}
	static void currentInstruction(const char* where, uint64_t bytes = 0) {
		if (current()) current()->instruction(where, bytes);
	}
	static void currentType(const char* where) {
		if (current()) current()->type(where);
	}
	static void currentOutput(uint64_t bytes, const char* where) {
		if (current()) current()->output(bytes, where);
	}
};

}
