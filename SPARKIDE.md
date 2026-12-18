# SparkIDE with SPC

On x86-64 Arch Linux install dependencies with `sudo pacman -S --needed python tk gcc make binutils libgccjit libx11`.

From the repository root run `make -C spark-libraries/ide -j4 install`. Open SparkIDE from the app menu or run `~/.local/bin/sparkide`. Press F5 to compile the current buffer in RAM through SPC's native mode. Ctrl+Space opens manual completion. F6 checks the program.

Run `make -C spark-libraries/ide test` for classic SPC, native compilation, headless graphics and IDE integration checks. The original compiler stays in place.

See the [IDE guide](spark-libraries/ide/README.md), [dual driver instructions](spark-libraries/native/README.md) and [standalone SGCC repository](https://github.com/goredudz-byte/sgcc).
