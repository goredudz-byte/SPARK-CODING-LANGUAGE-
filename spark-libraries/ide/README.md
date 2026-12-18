# SparkIDE 0.2

A desktop editor for native Sparks on x86-64 Linux. The editor uses Python 3.10+ and Tk. The bundled SPC driver and SGCC 0.12.1 build locally with GCC JIT and link X11 for graphics. No pip, browser or global install.

## Start on Arch

If you need dependencies, run `sudo pacman -S --needed python tk gcc make binutils libgccjit libx11 unzip`.

From this directory run `make -j4 install`. Launch with `sparkide`, `sparkide path/to/file.sp` or the SparkIDE menu entry. Add ~/.local/bin to PATH if needed. For later launches use `python3 studio.py` or `python3 studio.py ../native/drive.sp`. Use Compiler to select a different trusted SGCC driver, or set SGCC to its absolute path before launch. Keep the bundled directory for examples.

## Try it

- Press F5 to TestCompile the unsaved buffer. Watch the output dock for byte count, compiler messages, program output and exit status. Tiny uses SGCC --tiny for console programs with compatible GNU ld. Turn it off for graphics.
- Choose Window + controls under Syntax Blocks and click New from template. Press F5 and use the left and right arrows. Escape exits the demo. Shift+F5 stops a job. Graphical programs require X11 or XWayland.
- Type pri and press Ctrl+Space. Use arrows and Enter or double-click. Escape dismisses. Suggestions use prefixes and local declarations without scope or type inference. Nothing is inserted until you choose.
- Select a block to preview it. Double-click to insert it with the current line's leading spaces. Functions and structs go at top level. Drawing commands go inside a graphics loop before show. The first two entries open new buffers.
- Try replacing the hello string with an undeclared name. Press F6. The first source error is highlighted when the buffer still matches the build. Double-click a location in output to revisit it.
- Ctrl+N, Ctrl+O, Ctrl+S, Ctrl+F and Ctrl+Z create, open, save, find and undo. Tab inserts four spaces. Drag the divider to resize output.

## Sparks commands

Ctrl+L focuses the diagnostics prompt. Enter a single command.

| Command | Action |
|---|---|
| check | Compile without linking or executing |
| why | Suggest a cause from the last output using simple pattern matching |
| goto 12 | Jump to line 12 |
| ir / asm | Display optimized GCC IR or assembly |
| audit | Compile and execute with SGCC mapping audit |
| clear / stop / help | Clear display, interrupt job or show commands |

There is no shell or interactive stdin in the dock. Graphical keyboard and mouse input goes directly to the program window. The prompt is for diagnostics, without breakpoints or stepping. Runtime failures may lack a source location. Output is capped per stage.

## Storage and trust

TestCompile writes a snapshot, compiler intermediates and executable to a private temporary folder on /dev/shm (tmpfs required), executes through a Linux memory file descriptor and removes temporary files when the job ends. If memfd execution is denied it tries the same tmpfs executable directly. Linux may swap tmpfs pages. An abrupt IDE kill can leave temporary files until reboot. The editor does not save source unless requested. Programs run with your account permissions and can create files. Use trusted code and compilers only. The working directory is the open file's folder or the launch directory for an untitled buffer.

Run `make test` for non-GUI integration tests. See ../native/README.md for language and compiler notes.
