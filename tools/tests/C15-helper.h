#pragma once
#include <exception>
struct C15Base {
	virtual ~C15Base();
	virtual int value() const;
	int kind = 1;
};
struct C15Derived : C15Base {
	int value() const override;
	int extra = 7;
};
struct C15Error : std::exception {
	int code;
	explicit C15Error(int c) : code(c) {}
	const char *what() const noexcept override;
};
struct C15DerivedError : C15Error {
	explicit C15DerivedError(int c) : C15Error(c) {}
};
extern "C" {
int c15_helper_throw_int();
int c15_helper_throw_string();
int c15_helper_throw_derived_error();
int c15_helper_call_cb(int (*cb)());
int c15_helper_call_cb_error(int (*cb)());
void *c15_helper_new_derived();
int c15_helper_typeid_int_double_equal();
const char *c15_helper_typeid_derived_name();
int c15_helper_thread_local_count();
int c15_helper_static_count();
int c15_helper_format_len();
}
