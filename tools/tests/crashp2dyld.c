/* Test binary for the dyld-stderr gate.  Linked against a dylib whose
 * install name does not exist in the guest root, so dyld must fail at load
 * time with "Library not loaded" before main() runs. */
extern int p2_missing_dylib_symbol(void);

int main(void)
{
	return p2_missing_dylib_symbol();
}
