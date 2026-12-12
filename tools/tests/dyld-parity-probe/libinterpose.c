extern int target_value(void);

int interposed_target(void) { return 99; }

static const void *interposers[] __attribute__((used, section("__DATA,__interpose"))) = {
    (const void *)interposed_target,
    (const void *)target_value,
};
