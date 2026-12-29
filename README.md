# Metal shader test inputs

Metal source that the ANGLE libraries of Firefox and VSCodium pass to `newLibraryWithSource:`: 45 files, 47 shader stages. ANGLE is BSD-3-Clause, see `LICENSE.ANGLE`.

Used to test the Metal shader compiler (#449). This branch holds only test inputs and is never merged into main.

`python3 check.py <path to mslc>` compiles every stage and checks it with `spirv-val`.
