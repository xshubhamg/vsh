# Learning log

## Step 2: Tokenize commands and execute programs directly

### What changed

`vsh.c` now splits the input line on spaces, tabs, carriage returns, and newlines. The resulting words become the `argv` array passed to `execvp`, and the array is explicitly terminated with `NULL`.

The program still runs one command per process. It does not yet provide a prompt loop, built-in commands, quoting, pipes, redirections, or environment-variable expansion.

### Why `execvp` instead of `execlp`

`execvp` receives the whole argument vector, so a command such as `echo hello world` runs as:

```text
program = echo
argv[0] = echo
argv[1] = hello
argv[2] = world
argv[3] = NULL
```

It also searches the directories in `PATH` for the program. This is still direct program execution: the input is not interpreted as a shell script.

### What this teaches

- A process starts with one program and an argument vector.
- `fork` duplicates the current process; the child replaces itself with the requested program using `execvp`.
- The parent waits for the child; the later loop keeps running after the child exits.
- `strtok_r` keeps tokenization state separate, which makes it clearer how the input is transformed into arguments.
- Fixed-size arrays require an explicit boundary check; this version accepts at most 19 arguments because the twentieth slot is reserved for `NULL`.

### Verification

The build was checked with `-Wall -Wextra -Wpedantic`. Representative commands were run with `echo` and a nonexistent program to verify both successful argument passing and error reporting.

## Step 3: Run commands in a loop

### What changed

`main` now follows a read–evaluate–execute loop. It prints the prompt, flushes standard output, reads one line, tokenizes it, runs the child process, and then returns to the prompt. End-of-file terminates the shell, while blank lines are ignored.

The program now rejects an input line that is too long for its fixed-size buffer. It discards the rest of that line before reading again, preventing the remainder from being executed accidentally as a separate command.

### What this teaches

- An interactive shell needs a loop, not just one command execution.
- `fflush(stdout)` matters when a prompt has no newline because standard output may otherwise be buffered.
- EOF is different from an empty line: EOF ends the shell, while an empty line starts another iteration.
- Input boundaries must be handled deliberately before parsing more commands.
- A failed fork or child lookup should not prevent the shell from processing later input.

### Verification

The build was checked with `-Wall -Wextra -Wpedantic`. The shell was tested with multiple commands, a failed command between successful commands, blank input, EOF, and a line longer than the input buffer.

### Current boundary

The shell still treats whitespace-separated words literally. It does not understand quotes, escapes, shell operators, built-ins, or shell state. Those features should be added only after the loop and process lifecycle are comfortable.
