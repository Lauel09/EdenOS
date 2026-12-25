# Choosing the language of a test

This document states when a test is written in a compiled language and when it is a shell script. The binding rules for tests, evidence and gates are in [AGENTS.md](../AGENTS.md); where the two differ, `AGENTS.md` applies.

## Rule

- **Behavior is tested in C or Objective-C.** The test calls the interface that an application or a kernel component uses. Swift is used where the interface is a Swift interface.
- **Shell scripts build, boot, run and report.** A script does not decide whether an interface behaves correctly when a compiled test can decide it.

## Which form to use

| Subject | Form | Runs on |
|---|---|---|
| Public API: return values, error codes, structure layouts, memory, threads, timing | C or Objective-C program in `tools/tests/apitests/` | macOS first, then EdenOS; results compared check by check |
| EdenOS internals and intended differences from macOS | C or Objective-C program in `tools/tests/unittests/` | EdenOS |
| Driver or kernel logic that does not need the hardware: parsing, limits, retries, state changes | C or C++ program linked with the real source file | Build host, with ASan and UBSan |
| Build output, exported symbols, image layout | Shell script | Build host |
| Boot to `login:`, kernel panics, screen output | Shell script that starts QEMU | Build host |
| Behavior on physical hardware | Manual test, recorded in the ticket with a photograph or log | Reference machine |

## Reasons

- A compiled test checks exact values at the interface under test. A script usually checks the text output of another program and can pass on an unrelated line.
- The same compiled test runs on macOS and on EdenOS, so macOS supplies the expected result.
- A test inside the system cannot report a failure that occurs before `login:`. Such failures need a script outside the system.
- A host test of driver logic runs in seconds, needs no boot, and can supply input that QEMU devices do not produce.

## Requirements

1. The test fails on the code before the fix and passes after it. Both results are recorded in the ticket.
2. A script reports the exit status of the compiled test and does not replace it with a search of the log.
3. A script that reads a log matches a specific line and also checks for panics and crashes.
4. A host test of driver logic uses the source file that ships. A copy of the logic is not a valid test subject. Logic that is tied to hardware access is separated first, in the smallest change that allows the test.
5. A host test with simulated device input supplements the test of the real program or device. It is not sufficient evidence to close a ticket.

## Example

Ticket `P1-HW-11`: on the reference laptop, the xHCI driver repeats the enumeration of a USB device without limit after it receives an empty device descriptor. The suitable tests are:

- a host test in C++ that supplies an empty descriptor, a short descriptor and slot number 64, and checks the number of attempts and the array limits;
- a QEMU script that checks that the boot disk, a keyboard and reconnection still work;
- a manual test on the laptop with the device that failed.
