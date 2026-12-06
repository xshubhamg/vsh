# Learning log

## Step 1: Run one command with `system()`

### What changed

The first version created the project foundation: it printed a prompt, read one line into a fixed-size buffer, and passed that line to `system()`.

The execution path was:

```text
user input -> fgets -> system() -> child shell -> command
```

This was a useful prototype because it showed how a C program can read input and ask the operating system to execute a command. It also established the small input buffer and prompt that the later versions reuse.

### What `system()` does

`system()` hides several operating-system operations behind one function. On a typical Unix system it starts a command shell, passes the string to that shell, waits for the command, and returns a status value.

The shell used by `system()` is implementation-dependent; it is commonly `/bin/sh`, not necessarily the user's configured interactive shell. The exact shell should not be assumed by a program that uses this shortcut.

Because `system()` runs the input through a shell, shell features such as pipes, redirections, and command substitution may already work. However, the program does not control how the shell interprets the string.

### Limitations of this milestone

- The program handled only one command and then exited.
- It did not check whether `fgets` reached EOF.
- It ignored the status returned by `system()`.
- It did not tokenize the command or pass an argument vector directly to a program.
- The prompt had no explicit output flush, so it could appear late when standard output was buffered.
- The implementation depended on a shell interpreter, making the process model harder to see.

### Why this was replaced

`system()` is convenient, but it hides the fork-and-exec model that a shell needs to understand. Step 2 replaces that abstraction with `fork()` in the parent process, `execvp()` in the child, and `waitpid()` in the parent. This makes the relationship between the shell, its child process, the program, and the argument vector visible.

### Verification

This milestone had no automated test suite. It was verified manually by compiling the initial C program and entering a command at the prompt. The next step introduced repeatable behavior checks for argument passing, missing commands, and exit statuses.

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

## Step 4: Make the foundation reproducible and testable

### What changed

The project now has a `Makefile` with a strict C11 default build, separate debug and release binaries, and a shell-based regression suite. The suite covers successful commands, argument limits, literal quotes, missing programs, invalid executable paths, signal-terminated children, blank input, overlong input, and end-of-file. The README records the syntax and limitations currently implemented.

### What this teaches

- A build target makes compiler flags and validation repeatable instead of relying on a command typed by hand.
- Debug and release builds can use the same source while exposing different optimization and diagnostic choices.
- Tests should verify both the output of a successful command and recovery after errors.
- A shell suite can test the behavior of a process-oriented program without first introducing a test framework.
- A test should reflect the current contract; it should not imply support for a later milestone.

### Verification

`make test` builds the strict binary and runs the shell suite. The strict, debug, and release targets all compile cleanly with `-std=c11 -Wall -Wextra -Wpedantic -Werror`.

## Step 5: Add a real lexer, parser and process pipeline

### What changed

The fixed `strtok_r` split was replaced by a lexer that emits word and operator
tokens. It handles single quotes, double quotes, backslash escapes, empty quoted
words, comments, and the operators `|`, `;`, `&&`, `||`, `<`, `>`, `>>`.

The parser builds a list of pipelines, each containing one or more simple
commands. Commands are executed by:

- running stateful built-ins (`cd`, `exit`) in the parent with saved and restored
  file descriptors;
- forking one child per pipeline stage and connecting stages with `pipe` and
  `dup2`;
- applying input/output redirections in the child before `execvp`;
- returning the last stage's exit status.

`SIGINT` and `SIGQUIT` are ignored by the shell and restored in children so
Ctrl-C interrupts the foreground command without killing the shell.

### What this teaches

- Lexing and parsing are separate concerns from execution; keeping them separate
  makes quoting and operator rules testable.
- A pipeline is not a chain of `system()` calls: every stage is a real process
  with connected file descriptors.
- Redirections are just `dup2` calls on descriptors inherited across `fork`.
- Built-ins that change shell state cannot run in a child.
- Exit status is data that drives `&&`, `||` and the shell's own exit code.

### Verification

`make test` now covers quotes, empty arguments, escapes, comments, built-ins,
`&&`/`||`, pipelines, all three redirections, syntax errors, redirection errors,
long input lines, and shell recovery after failures.

### Current boundary

Background jobs, variable expansion, command substitution, globbing, job control,
and multiple redirections of the same kind are intentionally out of scope.
