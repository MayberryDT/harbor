# Harbor Mobile Slice 1A

Issue [#2](https://github.com/MayberryDT/harbor/issues/2) tracks acceptance.
The feature branch starts at Harbor main `8c26d529` (merged Slice 0).
See [Slice 0](SLICE-0-FEASIBILITY.md) and [Slice 0B](SLICE-0B-VERIFICATION.md)
for target evidence and unresolved shared helper issues.

## Progress

1. The standalone CMake project and Qt Core framer build on aarch64 with Qt
   6.12.1 and CMake 4.5.1. The line cap follows the CLI protocol constant.
   Unlike the CLI, this adapter rejects malformed batches and clears partial
   frames on reset. CTest covers fragmentation, multiple objects, invalid
   UTF-8, malformed input, reset, and oversized lines.
2. IPC and protocol validation pending.
3. Helper lifecycle pending.
4. Contact model pending.
5. Standalone UI pending.
6. Target interoperability, device checks, and final documentation pending.

Run the framing tests from the checkout with:

```sh
cmake -S mobile -B /tmp/harbor-mobile-build
cmake --build /tmp/harbor-mobile-build -j2
ctest --test-dir /tmp/harbor-mobile-build --output-on-failure
```
