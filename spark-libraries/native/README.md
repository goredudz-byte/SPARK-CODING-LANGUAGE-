# SPC with optional native compilation

Build from this directory on Linux x86-64 with GCC, GNU Make, binutils, libgccjit, X11 headers, OpenMP and the dependencies of the repository's classic SPC. Tests also use Bash and Python 3.

    make -j4 test-spc
    ./spc hello.sp -o classic
    ./spc --native run hello.sp
    ./spc --native --headless rows.sp -o rows
    OMP_NUM_THREADS=4 ./rows
    make test

The new executable lives in spark-libraries/native. It links the existing ../compiler/spc.c as the default frontend. Only a leading --native selects SGCC. The native frontend consumes Sparks directly and emits native objects through libgccjit. Keep the executable beside sgcc and its runtime files. The existing top-level build, installed spc and compiler sources are untouched. Make install installs SGCC only.

Classic features depend on the checkout. Keep using classic mode for floats, BIOS images and firmware when supported by your version. The native mode has no automatic fallback. Use ./spc --version for the dual driver version or ./spc --native --version for the SGCC driver.

If classic SPC uses extra sources or libraries, set CLASSIC_EXTRA or CLASSIC_LIBS when building. The default includes compiler/lis.c if present and links libm. Run make clean before changing build settings.

# SGCC 0.12.1 | Sparks native object builds

Linux x86-64. On Arch install gcc, make, binutils, libgccjit, libx11, python, bash, grep and coreutils. On NixOS use nix-shell in this directory. No system compiler is replaced.

    make -j2
    make test
    make run SRC=demo.sp
    make object SRC=memory.sp
    make ir SRC=demo.sp OPT=-O2
    make asm SRC=hello.sp
    make build SRC=drive.sp OUT=night
    make headless
    make drive

Set SRC to your .sp file. OUT is the output name, or the stem for object, asm and ir. Use make core to skip the X11 headers and build console and headless support only. make clean removes the compiled frontend and fixed runtime objects. It preserves the GCC fork, its build directory, and programs you built.

## Tiny console binaries

    ./spc --native --tiny hello.sp -o hello-tiny
    ./hello-tiny
    stat -c '%n %s bytes' hello-tiny
    readelf -l hello-tiny
    make test-tiny

The opt-in --tiny switch asks GNU ld to omit the ELF section table and section names at link time. Program headers and segment permissions remain in place. File size varies with the toolchain. Use the default build for tools that inspect sections, including size. Tiny mode requires GNU ld with -z nosectionheader and supports static native console executables only. Classic SPC and normal SGCC builds are unchanged.

## Drivers

The default build uses the installed GCC driver and sparks.specs if there is no local sgcc-gcc. Running bash upgrade.sh copies an existing driver from ../SGCC11, ../SGCC10, ../SGCC09, ../SGCC08 or ../SGCC07 if available, then runs make test. It does not modify the previous installation. Both drivers load the same updated .sp rules, so you can reuse the old driver without rebuilding GCC. The launcher uses the local driver first. Check ./sgcc --version.

make fork builds the modified GCC 14.2 driver from the included patch and a checksum-verified Debian source package, using .work and two build jobs by default. This optional target requires internet, curl, dpkg-deb, xz, tar, patch, gmp, mpfr, libmpc, flex, bison, texinfo, perl and a C++ toolchain. Allow several GB. It builds xgcc only. It uses the host libgccjit optimizer and backend.

## No C transpilation

0.8 already parsed Sparks directly. 0.9 requests GCC_JIT_OUTPUT_KIND_OBJECT_FILE for -c and executable builds. The lexer and parser construct a syntax tree. sparks1 lowers it into typed GCC IR. GCC produces a relocatable ELF object ahead of time and may internally use temporary assembly and an assembler. -S explicitly requests assembly. Some libgccjit builds label their assembly with .file "fake.c", a placeholder. No C source is generated from Sparks.

The compiler and fixed runtime are written in C and compiled once with make. Console builds use ld and a small static Linux runtime. Graphics uses the GCC driver to link prebuilt objects against libc, libm and optionally libX11. make verify blocks cc1 and cc1plus using COMPILER_PATH after building the tools, checks the trap with a C control, then builds and runs six Sparks programs and checks their object headers. make test also runs memory and rendering checks. Tests depend on Python 3. --audit reports outstanding array mappings on normal exit. Manual raw_alloc remains unchecked.

## Install and use

    make install
    export PATH="$HOME/.local/bin:$PATH"
    sgcc run hello.sp
    sgcc --audit run memory.sp
    sgcc -v -c drive.sp
    sgcc --headless run drive.sp -o snapshot

The default PREFIX is ~/.local. The executable symlink points to ../lib/sgcc/sgcc. An unrelated bin/sgcc is preserved. To install separately use make install PREFIX="$HOME/sgcc11". The host still needs GCC, binutils and libgccjit.

Graphics uses X11 or XWayland. Arrow keys move the car in drive.sp and Esc closes it. The headless version saves sparks_frame.ppm. Set SP_FRAMES to control frame count. Desktop icons and syntax highlighting are independent.

This supports the 0.8 subset including functions, loops, integers, booleans, strings, owned arrays and SGR graphics. Unsupported features such as full SPC compatibility, floats, BIOS images and full SPASM firmware support remain unsupported. There is no fallback to the SPC transpiler.

## 0.10 systems preview

After building, try
./sgcc --audit run systems.sp and ./sgcc -S systems.sp -o systems.s.
The new features live in sparks1 and runtime.c. The optional GCC driver
patch is unchanged. Use a recent libgccjit with extended asm support.

### Allocation

alloc(n) creates an owned, zeroed array of n signed 32-bit elements.
A mutable owner can be resized with resize(a, n). The common prefix
survives, new entries are zero and shrinking discards the suffix.
Bind clone(a) or resized(a, n) to an array variable to create independent
owned copies. Borrowed array arguments may be copied. The new calls are
reserved names. Resizing uses a fresh mmap and a copy, so peak memory
can include both mappings. Negative lengths exit 4 and mapping failures
exit 5. Array bounds errors exit 3.

Owned arrays release on scope exit, replacement and rs!(a). No GC.
raw_alloc(n) remains manual and unchecked. Release it once with rs!(p).
Aliases can dangle. --audit counts unmatched mappings at normal exit.
It cannot diagnose all leaks or invalid accesses.

### Native assembly

See systems.sp. Put an indented block under spasm. Each asm string uses
GNU AT&T syntax with ordinary % register names. Each hex line accepts
hex byte pairs with optional whitespace. Write one clobber "eax" line
per modified register. Memory and condition codes are implicit clobbers.
The compiler emits one volatile extended asm for the whole block.
Use straight-line code that preserves the stack, ABI and control flow.
asm_i32("roll $1, %0", value) returns an int using one GCC-selected
32-bit input/output register. Use only %0 in the template and no other
register effects. Assembly is trusted and can crash or corrupt a program.
Build an object to validate instructions with the assembler. The check
and -S modes alone cannot verify instruction legality.

This is an x86-64 Linux subset. No standalone assembler, boot image
generation, assembly labels shared between blocks or multi-output
operand syntax are provided.

## 0.11 native types preview

After building, try
./sgcc run types.sp. The optional driver is reused from previous
builds. The compiler changes are in sparks1, parser.h and types11.h.
No system installation is required.

* int and i32 are equivalent. Other widths are i8, u8, i16, u16,
  u32, i64, u64. Decimal literals up to 2147483647 infer int, larger
  literals through 9223372036854775807 infer i64. Use explicit casts
  such as u16(42) for other widths. Mixed arithmetic requires a cast.
  Narrowing keeps low bits. Signed and unsigned arithmetic wraps.
  Integer division truncates toward zero. Zero divisors exit with 2.
  Loop ranges, array indices and drawing coordinates still use int.
* Declare capitalized structs before other structs that use them.
  Each literal initializes every field once, in any order. Assignment,
  function arguments and returns copy values. Pointer fields copy the
  address only. GCC uses native alignment and padding. Structs allow
  at most 24 fields. No recursive types or array/raw fields yet.
* addr(x) takes the address of a mutable named integer, bool or struct.
  Use ptr_i32, ptr_u8 or ptr_Beam in a declaration. Access p[0] or
  p.field. A let pointer can modify its target. Pointer indexing is
  unchecked. Only use index zero with an address of a single object.
  Do not return or retain pointers past their target's scope. The
  compiler does not check lifetimes. Never pass those addresses to rs!.
  Heap arrays still hold int elements and use the existing allocation API.
* See types-test.sh for nested structs, function results, casts, and
  invalid programs. make test runs these checks and the older suites.

## 0.11.1 Linux x86-64 runtime fix

After building, try
./sgcc run types.sp. Try ./sgcc run bounds.sp to see an intentional
bounds error (status 3). Tests include a child process that deliberately
faults. Run it outside a debugger. The test shell sets the core limit to zero.
Some systems still log the signal to a crash service.

The native backend requests strong stack protection and a global guard
because freestanding programs have no libc TLS startup. The included
runtime seeds the guard with Linux getrandom before sparks_main. Console
stack failures stop with status 7. Hosted builds use libc's failure
function. Relink new objects with this runtime. Old runtime objects
lack the guard. Compiler and GCC installations stay untouched.

Owned array bounds failures, negative allocation sizes and rejected
memory mappings print a reason and the custom message to stderr.
Programs with raw indexing, pointer dereferences or spasm also request
a one-shot SIGSEGV diagnostic when no other handler is installed.
A synchronous hardware fault normally repeats with the default signal
action after logging. The handler cannot identify programmer intent.
It may also report other invalid accesses. Unchecked access to a mapped
address can silently corrupt data. Stack exhaustion and corrupted
execution state can prevent diagnostics. No guard pages or GC were added.

## 0.12.0 parallel rendering

Use parallel_rows(paint, addr(view), height) with a callback such as fn paint(view: ptr_View, row) -> void. The first argument of the callback can also be raw. Structs may hold borrowed raw handles. Keep their storage alive until all callbacks finish. Rows run from zero up to height exclusive. Zero or negative counts do nothing. The call waits for completion. GCC JIT emits a native adapter and SGR dispatches rows through GNU OpenMP in dynamic groups of four. Set OMP_NUM_THREADS to tune the team size (maximum 256).

Use a read-only context and write disjoint pixels. Color is thread local and reset for every row. Keep input, text, file operations, allocation, freeing, window management and show on the main thread. Data races are not detected. This does not parallelize arbitrary code. MouseRight is now available through key_down on X11.

## Upstream

SGCC 0.12.1 is bundled from [goredudz-byte/sgcc](https://github.com/goredudz-byte/sgcc) under GPL-3.0-only. See [LICENSE](LICENSE). This directory adds the dual SPC driver, integration targets and documentation. Run `make -C ../ide install` to install SparkIDE with this compiler.
