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
- The parent waits for the child and can return the child's exit status.
- `strtok_r` keeps tokenization state separate, which makes it clearer how the input is transformed into arguments.
- Fixed-size arrays require an explicit boundary check; this version accepts at most 19 arguments because the twentieth slot is reserved for `NULL`.

### Verification

The build was checked with `-Wall -Wextra -Wpedantic`. Representative commands were run with `echo` and a nonexistent program to verify both successful argument passing and error reporting.
