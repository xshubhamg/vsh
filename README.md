# vsh - a small Unix shell in C

`vsh` is a Unix shell written in C to make process creation, file descriptors and
pipes visible. It is intentionally small: no scripting language, no history, no
line editing.

## Build

```sh
make          # strict C11 build, warnings are errors
make debug    # -O0 -g3
make release  # -O2 -DNDEBUG
make test     # shell-based integration suite
make clean
```

The only requirements are a C11 compiler and POSIX process APIs (`fork`,
`execvp`, `waitpid`, `pipe`, `dup2`).

## Syntax

- **Words** are separated by spaces and tabs.
- **Quotes**: `'single'` is literal; `"double"` is literal except `\"`, `\\`.
  Empty quoted arguments are preserved.
- **Escapes**: `\ ` joins a space into a word; `\\`, `\"` work as expected.
- **Comments**: `#` starts a comment at the beginning of a word.
- **Pipelines**: `a | b | c`.
- **Redirection**: `< in`, `> out`, `>> out`.
- **Lists**: `a; b`, `a && b`, `a || b`.
- **Background jobs** are rejected with a syntax error, not silently ignored.

```sh
$ printf 'one\ntwo\n' | wc -l
2
$ echo hello > /tmp/hello && cat < /tmp/hello
hello
$ false || echo recovered
recovered
```

## Built-ins

`cd [dir]`, `pwd`, `exit [status]`, `help`, `type name...`, `true`, `false`,
`echo [args]`.

`cd` updates `PWD`/`OLDPWD`; `exit` accepts a numeric status. External programs
are searched through `PATH` with `execvp`.

## Execution model

1. `getline` reads a growable line.
2. The lexer produces words and operator tokens, honouring quotes and escapes.
3. The parser builds a list of pipelines, each with one or more simple commands.
4. A pipeline forks one child per stage, connects them with `pipe`/`dup2`, and
   applies redirections in the child.
5. The parent waits for every stage and returns the last exit status. A built-in
   that changes shell state (`cd`, `exit`) runs in the parent with its
   redirections temporarily saved and restored.

`SIGINT` and `SIGQUIT` are ignored by the shell and restored to default in
children, so Ctrl-C interrupts the foreground command without killing the shell.

## Layout

```text
vsh.c          lexer, parser, executor and built-ins
tests/test.sh  integration tests (quotes, pipes, redirections, status)
LEARNING.md    milestone-by-milestone notes
TODO.md        local roadmap (ignored by git)
```

## Known limits

- No command substitution, variable expansion, globbing or arithmetic.
- One redirection of each kind per command; no `2>` or file descriptor numbers.
- No `&` background jobs, `jobs`, `fg`, `bg` or job control.
- No history, tab completion or line editing.
- A syntax error discards the rest of that line.
